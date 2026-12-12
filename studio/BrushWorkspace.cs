using System;
using System.IO;
using System.Linq;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Collections.Generic;
using System.Windows.Forms;
using System.Xml.Linq;
using System.Runtime.InteropServices;
using System.Threading.Tasks;

namespace MoleculeBrush {
public static class Presets {
    public static Dictionary<string,Settings> All(){
        var all=new Dictionary<string,Settings>(StringComparer.OrdinalIgnoreCase){
            {"硬圆笔",new Settings{hardness=1,flow=1}},{"柔边喷枪",new Settings{size=68,hardness=0,flow=.12,spacing=.08}},
            {"干刷",new Settings{shape="flat",size=28,spacing=.12,texture=.87,transfer=.3,follow=true}},
            {"颗粒散点",new Settings{size=7,scatter=1,spacing=.9,dynamics=.65,texture=.55}},
            {"双色丝带",new Settings{shape="flat",size=40,gradient=true,follow=true,hardness=.93}}
        };
        if(Directory.Exists(Folder))foreach(var file in Directory.GetFiles(Folder,"*.json")){
            try{var b=Engine.Json.Deserialize<Settings>(File.ReadAllText(file));b.Validate();all[Path.GetFileNameWithoutExtension(file)]=b;}catch(ArgumentException){}catch(InvalidOperationException){}catch(IOException){}
        }return all;
    }
    static string Folder{get{return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"MoleculeStudio","BrushPresets");}}
    public static void Save(string name,Settings brush){
        if(string.IsNullOrWhiteSpace(name)||name.Length>64||name.IndexOfAny(Path.GetInvalidFileNameChars())>=0||name.Trim(' ','.')!=name)throw new ArgumentException("预设名无效");
        brush.Validate();Directory.CreateDirectory(Folder);Store.Write(Path.Combine(Folder,name+".json"),Engine.Json.Serialize(brush));
    }
}
public static class Store {
    public static void Write(string path,string text){
        var temp=path+"."+Guid.NewGuid().ToString("N")+".tmp";
        try{File.WriteAllText(temp,text);if(File.Exists(path))File.Replace(temp,path,null);else File.Move(temp,path);}finally{if(File.Exists(temp))File.Delete(temp);}
    }
}
class Surface:Panel {
    // Win32 pen packets use screen pixels and 0..1024 pressure; normal mouse events retain unit pressure.
    [StructLayout(LayoutKind.Sequential)]struct PointerInfo {
        public uint type,id,frame,flags;public IntPtr device,target;public Point pixel,himetric,pixelRaw,himetricRaw;
        public uint time,history;public int input;public uint keys;public ulong performance;public uint button;
    }
    [StructLayout(LayoutKind.Sequential)]struct PenInfo {
        public PointerInfo pointer;public uint flags,mask,pressure,rotation;public int tiltX,tiltY;
    }
    [DllImport("user32.dll")]static extern bool GetPointerPenInfo(uint id,out PenInfo pen);
    public double Pressure=1;
    public Surface(){DoubleBuffered=true;ResizeRedraw=true;BackColor=Color.FromArgb(51,55,64);}
    protected override void WndProc(ref Message msg){
        const int update=0x245,down=0x246,up=0x247;
        if(msg.Msg==update||msg.Msg==down||msg.Msg==up){
            PenInfo pen;
            if(GetPointerPenInfo((uint)(msg.WParam.ToInt64()&65535),out pen)){
                Point at=PointToClient(pen.pointer.pixel);
                if(msg.Msg!=up)Pressure=(pen.mask&1)!=0?Math.Max(.015,pen.pressure/1024.0):1;
                var mouse=new MouseEventArgs(MouseButtons.Left,1,at.X,at.Y,0);
                if(msg.Msg==down)OnMouseDown(mouse);else if(msg.Msg==up){OnMouseUp(mouse);Pressure=1;}else OnMouseMove(mouse);
                msg.Result=IntPtr.Zero;return;
            }
        }
        base.WndProc(ref msg);
    }
}
class BrushSlider:TrackBar {
    Color accent;
    public void UseTheme(Color value){accent=value;BackColor=Color.White;Invalidate();}
    [StructLayout(LayoutKind.Sequential)]struct ThumbBounds{public int left,top,right,bottom;}
    [StructLayout(LayoutKind.Sequential)]struct Header{public IntPtr window,id;public int code;}
    [StructLayout(LayoutKind.Sequential)]struct CustomDraw{public Header header;public uint stage;public IntPtr dc;}
    [DllImport("user32.dll")]static extern IntPtr SendMessage(IntPtr window,int message,IntPtr arg,out ThumbBounds result);
    protected override void WndProc(ref Message m){
        const int reflectedNotify=0x204e,customDraw=-12,prepaint=1,skipDefault=4;
        if(!accent.IsEmpty&&m.Msg==reflectedNotify&&m.LParam!=IntPtr.Zero){
            var draw=(CustomDraw)Marshal.PtrToStructure(m.LParam,typeof(CustomDraw));
            if(draw.header.code==customDraw&&draw.stage==prepaint){
                ThumbBounds box;SendMessage(Handle,0x419,IntPtr.Zero,out box); // TBM_GETTHUMBRECT
                using(var g=Graphics.FromHdc(draw.dc)){
                    g.Clear(BackColor);g.SmoothingMode=SmoothingMode.AntiAlias;
                    float dpi=g.DpiX/96f,x=(box.left+box.right)*.5f,y=(box.top+box.bottom)*.5f;
                    float inset=(box.right-box.left)*.5f+2*dpi,radius=5*dpi;
                    using(var track=new Pen(Color.FromArgb(215,222,233),3*dpi))
                    using(var active=new Pen(accent,3*dpi))
                    using(var knob=new SolidBrush(accent)){
                        g.DrawLine(track,inset,y,Width-inset,y);g.DrawLine(active,inset,y,x,y);
                        g.FillEllipse(knob,x-radius,y-radius,2*radius,2*radius);
                    }
                    if(Focused&&ShowFocusCues)ControlPaint.DrawFocusRectangle(g,ClientRectangle);
                }
                m.Result=(IntPtr)skipDefault;return;
            }
        }
        base.WndProc(ref m);
    }
}
class Editor:Form {
    XDocument template;int brushIndex;
    string sourcePath;
    bool loading;
    Painting painting=new Painting();Bitmap image;
    readonly Surface paper=new Surface();readonly FlowLayoutPanel options=new FlowLayoutPanel();
    readonly ComboBox preset=new ComboBox(),tip=new ComboBox(),grain=new ComboBox();readonly CheckBox gradient=new CheckBox(),follow=new CheckBox();
    readonly Dictionary<string,NumericUpDown> numbers=new Dictionary<string,NumericUpDown>();
    readonly Button color=new Button(),end=new Button();readonly Label hint=new Label();readonly PictureBox sample=new PictureBox{Width=224,Height=47,BackColor=Color.White};
    readonly Stack<Mark> undone=new Stack<Mark>();readonly Random seeds=new Random();
    readonly string result; bool lasso,drag,axis,dirty;List<double[]> points;double[] from,to;
    readonly Timer previewTimer=new Timer{Interval=45};Bitmap preview;bool needsPreview;int seed;
    static Color C(string hex){return ColorTranslator.FromHtml(hex);}
    float ScaleFactor{get{return Math.Max(.01f,Math.Min((paper.Width-20f)/painting.width,(paper.Height-20f)/painting.height));}}
    RectangleF Area{get{float s=ScaleFactor,w=painting.width*s,h=painting.height*s;return new RectangleF((paper.Width-w)/2,(paper.Height-h)/2,w,h);}}
    double[] PointAt(MouseEventArgs e){return new[]{Math.Max(0,Math.Min(painting.width,(e.X-Area.X)/(double)ScaleFactor)),Math.Max(0,Math.Min(painting.height,(e.Y-Area.Y)/(double)ScaleFactor)),paper.Pressure};}
    Button ActionButton(string label,Action action){var b=new Button{Text=label,AutoSize=true};b.Click+=(o,e)=>Safe(action);return b;}
    void Safe(Action f){try{f();}catch(Exception ex){MessageBox.Show(this,ex.Message,"画笔",MessageBoxButtons.OK,MessageBoxIcon.Error);}}
    void Row(string label,Control input){var row=new FlowLayoutPanel{Width=240,Height=28,WrapContents=false,Margin=Padding.Empty};row.Controls.Add(new Label{Text=label,Width=95,TextAlign=ContentAlignment.MiddleLeft,Height=25});input.Width=130;row.Controls.Add(input);options.Controls.Add(row);}
    static bool Percent(string field){return field!="size"&&field!="angle";}
    void Number(string field,string label,decimal min,decimal max,decimal step){
        decimal factor=Percent(field)?100:1;
        min*=factor;max*=factor;step*=factor;
        var num=new NumericUpDown{Minimum=min,Maximum=max,Increment=step,DecimalPlaces=0,Width=52};
        var slide=new BrushSlider{Minimum=(int)min,Maximum=(int)max,Value=(int)min,TickStyle=TickStyle.None,AutoSize=false,Width=83,Height=24,Margin=Padding.Empty};
        var line=new FlowLayoutPanel{Width=240,Height=28,WrapContents=false,Margin=Padding.Empty};
        line.Controls.Add(new Label{Text=label+(Percent(field)?" %":""),Width=85,Height=25,TextAlign=ContentAlignment.MiddleLeft});
        line.Controls.Add(slide);line.Controls.Add(num);options.Controls.Add(line);
        slide.ValueChanged+=(o,e)=>{if(num.Value!=slide.Value)num.Value=slide.Value;};
        num.ValueChanged+=(o,e)=>{if(slide.Value!=(int)num.Value)slide.Value=(int)num.Value;};
        numbers[field]=num;
    }
    bool updatingPreset,pageSettings;
    Dictionary<string,Settings> available;
    Action updateSample;
    [DllImport("BrushSwatch.dll",CallingConvention=CallingConvention.Cdecl,CharSet=CharSet.Ansi)]
    static extern int drawBrushSample(IntPtr dc,string xml,int width,int height);
    public static Bitmap PageSample(Settings tip,int width,int height){
        width=Math.Max(1,width);height=Math.Max(1,height);
        using(var large=new Bitmap(width*2,height*2,PixelFormat.Format24bppRgb)){
            using(var g=Graphics.FromImage(large)){
                var dc=g.GetHdc();
                try{if(drawBrushSample(dc,Engine.Attributes("brush",tip).ToString(),large.Width,large.Height)==0)throw new InvalidOperationException("无法生成样笔");}
                finally{g.ReleaseHdc(dc);}
            }
            var result=new Bitmap(width,height,PixelFormat.Format24bppRgb);
            using(var g=Graphics.FromImage(result)){
                g.InterpolationMode=InterpolationMode.HighQualityBicubic;g.PixelOffsetMode=PixelOffsetMode.HighQuality;
                using(var attributes=new ImageAttributes()){
                    attributes.SetWrapMode(WrapMode.TileFlipXY);
                    g.DrawImage(large,new Rectangle(0,0,width,height),0,0,large.Width,large.Height,GraphicsUnit.Pixel,attributes);
                }
            }
            return result;
        }
    }
    static string Hex(Color c){return "#"+c.R.ToString("X2")+c.G.ToString("X2")+c.B.ToString("X2");}
    static bool Same(Settings a,Settings b){
        return typeof(Settings).GetFields().All(f=>f.FieldType==typeof(double)?
            Math.Abs((double)f.GetValue(a)-(double)f.GetValue(b))<.000001:
            string.Equals(Convert.ToString(f.GetValue(a)),Convert.ToString(f.GetValue(b)),StringComparison.OrdinalIgnoreCase));
    }
    void SyncPreset(Settings settings,string preferred){
        Settings match;
        string name=preferred!=null&&available.TryGetValue(preferred,out match)&&Same(match,settings)?preferred:
            available.Keys.FirstOrDefault(k=>Same(available[k],settings));
        updatingPreset=true;
        try{preset.SelectedIndex=name==null?-1:preset.Items.IndexOf(name);if(name==null)preset.Text="自定义";}
        finally{updatingPreset=false;}
    }
    void Set(Settings b){updatingPreset=true;try{foreach(var kv in numbers)kv.Value.Value=Math.Round((Percent(kv.Key)?100:1)*(decimal)(double)typeof(Settings).GetField(kv.Key).GetValue(b));
        grain.SelectedIndex=Array.IndexOf(new[]{"paper","canvas","bristle"},b.grain);tip.SelectedIndex=Array.IndexOf(new[]{"round","flat","square"},b.shape);gradient.Checked=b.gradient;follow.Checked=b.follow;color.BackColor=C(b.color);end.BackColor=C(b.end);}finally{updatingPreset=false;}if(updateSample!=null)updateSample();}
    Settings Get(){var b=new Settings();foreach(var kv in numbers)typeof(Settings).GetField(kv.Key).SetValue(b,(double)kv.Value.Value/(Percent(kv.Key)?100:1));
        b.grain=new[]{"paper","canvas","bristle"}[grain.SelectedIndex];b.shape=new[]{"round","flat","square"}[tip.SelectedIndex];b.gradient=gradient.Checked;b.follow=follow.Checked;b.color=Hex(color.BackColor);b.end=Hex(end.BackColor);return b;}
    void Colors(Button b){using(var d=new ColorDialog{Color=b.BackColor,FullOpen=true})if(d.ShowDialog(this)==DialogResult.OK)b.BackColor=d.Color;}
    void ReloadPresets(string selected){available=Presets.All();preset.Items.Clear();foreach(var key in available.Keys)preset.Items.Add(key);preset.SelectedItem=selected;}
    public Editor(string output,bool gradientMode){
        result=output;Text="MoleculeStudio · 画笔工作区";var screen=Screen.FromPoint(Cursor.Position).WorkingArea;Width=Math.Min(1240,screen.Width);Height=Math.Min(830,screen.Height);MinimumSize=new Size(Math.Min(760,screen.Width),Math.Min(540,screen.Height));StartPosition=FormStartPosition.CenterScreen;KeyPreview=true;
        image=Engine.Blank(painting);paper.Dock=DockStyle.Fill;Controls.Add(paper);
        options.Dock=DockStyle.Right;options.Width=255;options.BackColor=Color.WhiteSmoke;options.FlowDirection=FlowDirection.TopDown;options.WrapContents=false;options.AutoScroll=true;options.Padding=new Padding(6);Controls.Add(options);
        var bar=new FlowLayoutPanel{Dock=DockStyle.Top,Height=38};Controls.Add(bar);hint.Dock=DockStyle.Bottom;hint.Height=26;Controls.Add(hint);
        bar.Controls.Add(ActionButton("画笔",()=>Mode(false)));bar.Controls.Add(ActionButton("套索渐变",()=>Mode(true)));
        bar.Controls.Add(ActionButton("撤销",Undo));bar.Controls.Add(ActionButton("重做",Redo));bar.Controls.Add(ActionButton("打开画稿",Open));
        bar.Controls.Add(ActionButton("保存画稿",Save));bar.Controls.Add(ActionButton("导出 PNG",Export));
        if(!string.IsNullOrEmpty(result))bar.Controls.Add(ActionButton("插入当前文档",()=>{Engine.VectorDocument(result,painting);dirty=false;Close();}));
        options.Controls.Add(sample);Row("画笔预设",preset);preset.SelectedIndexChanged+=(o,e)=>{if(!updatingPreset&&preset.SelectedItem!=null)Set(available[(string)preset.SelectedItem]);};
        options.Controls.Add(ActionButton("保存为命名预设",()=>{var name=preset.Text.Trim();if(Presets.All().ContainsKey(name)&&MessageBox.Show(this,"覆盖同名预设？",name,MessageBoxButtons.YesNo)!=DialogResult.Yes)return;var b=Get();Presets.Save(name,b);ReloadPresets(name);}));
        tip.DropDownStyle=ComboBoxStyle.DropDownList;tip.Items.AddRange(new[]{"圆头","扁平","方头"});Row("笔尖形状",tip);
        Number("size","直径（像素）",1,256,1);Number("opacity","不透明度",0,1,.05m);Number("flow","流量",0,1,.05m);Number("hardness","硬度",0,1,.05m);
        Number("spacing","笔尖间距",.04m,2,.02m);Number("angle","角度",-180,180,1);Number("roundness","圆度",.08m,1,.02m);
        Number("angleJitter","角度动态",0,1,.05m);Number("dynamics","大小动态",0,1,.05m);Number("scatter","散布",0,1,.05m);Number("transfer","传递",0,1,.05m);Number("texture","纸纹强度",0,1,.05m);
        grain.DropDownStyle=ComboBoxStyle.DropDownList;grain.Items.AddRange(new[]{"纸张颗粒","帆布经纬","刷毛条纹"});Row("纹理类型",grain);Row("沿笔迹转向",follow);Row("沿笔迹渐变",gradient);Row("前景色",color);Row("渐变终点色",end);color.Click+=(o,e)=>Colors(color);end.Click+=(o,e)=>Colors(end);
        ReloadPresets("硬圆笔");Mode(gradientMode);
        Action refreshSample=()=>{
            if(updatingPreset||tip.SelectedIndex<0||grain.SelectedIndex<0)return;
            var mark=new Mark{brush=Get(),seed=42};
            SyncPreset(mark.brush,preset.SelectedItem as string);
            Bitmap swatch;
            if(pageSettings)swatch=PageSample(mark.brush,sample.ClientSize.Width,sample.ClientSize.Height);
            else{swatch=new Bitmap(224,47,PixelFormat.Format24bppRgb);
            using(var g=Graphics.FromImage(swatch))g.Clear(Color.White);
            mark.brush.size=Math.Min(38,mark.brush.size);
            for(int i=0;i<=32;i++)mark.points.Add(new[]{12+i*6.0,24+Math.Sin(i*.19)*8,.3+.7*i/32.0});
            Engine.Apply(swatch,mark);}
            var old=sample.Image;sample.Image=swatch;if(old!=null)old.Dispose();
        };
        updateSample=refreshSample;sample.SizeChanged+=(o,e)=>{if(pageSettings&&sample.Visible)refreshSample();};
        foreach(var num in numbers.Values)num.ValueChanged+=(o,e)=>refreshSample();
        tip.SelectedIndexChanged+=(o,e)=>refreshSample();grain.SelectedIndexChanged+=(o,e)=>refreshSample();
        gradient.CheckedChanged+=(o,e)=>refreshSample();follow.CheckedChanged+=(o,e)=>refreshSample();
        color.BackColorChanged+=(o,e)=>refreshSample();end.BackColorChanged+=(o,e)=>refreshSample();refreshSample();
        paper.Paint+=Draw;paper.MouseDown+=Down;paper.MouseMove+=MovePen;paper.MouseUp+=(o,e)=>Safe(()=>Up(e));
        paper.MouseCaptureChanged+=(o,e)=>{if(drag&&!paper.Capture)Cancel();};
        previewTimer.Tick+=(o,e)=>{if(!needsPreview||!drag||lasso)return;needsPreview=false;Safe(()=>{ClearPreview();preview=(Bitmap)image.Clone();Engine.Apply(preview,Current());paper.Invalidate();});};previewTimer.Start();
        KeyDown+=(o,e)=>{if(loading)return;if(e.KeyCode==Keys.Escape){Cancel();e.Handled=true;}if(e.Control&&e.KeyCode==Keys.Z)Undo();if(e.Control&&e.KeyCode==Keys.Y)Redo();};
        FormClosing+=(o,e)=>{if(dirty&&MessageBox.Show(this,"离开前放弃尚未保存的画稿？","画笔",MessageBoxButtons.YesNo)!=DialogResult.Yes)e.Cancel=true;};
        FormClosed+=(o,e)=>{previewTimer.Dispose();ClearPreview();image.Dispose();};
    }
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode)]
    static extern uint GetPrivateProfileString(string section,string key,string fallback,System.Text.StringBuilder value,uint length,string path);
    static Color BrushAccent(string settingsFile){
        var palette=new System.Text.StringBuilder(128);
        GetPrivateProfileString("Skin","Palette","",palette,128,Path.Combine(Path.GetDirectoryName(Path.GetFullPath(settingsFile)),"interface.ini"));
        var values=palette.ToString().Split(new[]{' '},StringSplitOptions.RemoveEmptyEntries);
        int index,rgb;
        Color c=Color.FromArgb(64,98,190);
        if(values.Length==6&&int.TryParse(values[0],out index)&&index>=0&&index<5&&int.TryParse(values[index+1],out rgb))
            c=ColorTranslator.FromWin32(rgb);
        Func<int,double> linear=v=>v<=10?v/3294.6:Math.Pow((v/255.0+.055)/1.055,2.4);
        while(.2126*linear(c.R)+.7152*linear(c.G)+.0722*linear(c.B)>.1833)
            c=Color.FromArgb((int)Math.Round(c.R*.93),(int)Math.Round(c.G*.93),(int)Math.Round(c.B*.93));
        return c;
    }
    static void PanelButton(Button button,Color background,Color foreground){
        button.AutoSize=false;button.FlatStyle=FlatStyle.Flat;button.BackColor=background;button.ForeColor=foreground;
        button.UseVisualStyleBackColor=false;button.FlatAppearance.BorderSize=0;button.Height=30;
    }
    public void ConfigurePageBrush(string file){
        pageSettings=true;SuspendLayout();previewTimer.Stop();Text="页面画笔参数";ShowIcon=false;
        FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=MinimizeBox=false;
        AutoScaleMode=AutoScaleMode.None;Font=new Font("Microsoft YaHei UI",9f);
        var accent=BrushAccent(file);var ink=Color.FromArgb(32,43,61);
        BackColor=Color.FromArgb(239,242,247);ForeColor=ink;
        var save=options.Controls.OfType<Button>().Single();
        Controls.Clear();MinimumSize=Size.Empty;
        var root=new TableLayoutPanel{Dock=DockStyle.Fill,RowCount=5,ColumnCount=1,Padding=new Padding(14)};
        foreach(int height in new[]{42,62,40})root.RowStyles.Add(new RowStyle(SizeType.Absolute,height));
        root.RowStyles.Add(new RowStyle(SizeType.Percent,100));root.RowStyles.Add(new RowStyle(SizeType.Absolute,44));Controls.Add(root);
        var presets=new FlowLayoutPanel{Dock=DockStyle.Fill,WrapContents=false,Margin=Padding.Empty};
        presets.Controls.Add(new Label{Text="画笔预设",Width=76,Height=30,TextAlign=ContentAlignment.MiddleLeft});
        preset.Width=200;presets.Controls.Add(preset);PanelButton(save,Color.White,ink);save.Width=124;presets.Controls.Add(save);root.Controls.Add(presets,0,0);
        sample.Dock=DockStyle.Fill;sample.Margin=Padding.Empty;sample.SizeMode=PictureBoxSizeMode.Zoom;root.Controls.Add(sample,0,1);
        var tabs=new FlowLayoutPanel{Dock=DockStyle.Fill,WrapContents=false,Margin=Padding.Empty,Padding=new Padding(0,5,0,0)};
        root.Controls.Add(tabs,0,2);
        var content=new Panel{Dock=DockStyle.Fill,Margin=Padding.Empty,BackColor=Color.White};root.Controls.Add(content,0,3);
        var pages=new List<FlowLayoutPanel>();var buttons=new List<Button>();
        Action<int> select=index=>{
            for(int i=0;i<pages.Count;i++){pages[i].Visible=i==index;buttons[i].BackColor=i==index?accent:BackColor;buttons[i].ForeColor=i==index?Color.White:ink;}
        };
        Action<string,Control[]> group=(title,inputs)=>{
            int index=pages.Count;
            var page=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.TopDown,WrapContents=false,AutoScroll=true,Padding=new Padding(12,8,4,4)};
            content.Controls.Add(page);pages.Add(page);
            var tab=new Button{Text=title,Width=103,Margin=new Padding(0,0,4,0)};PanelButton(tab,BackColor,ink);buttons.Add(tab);tabs.Controls.Add(tab);tab.Click+=(o,e)=>select(index);
            foreach(var input in inputs){
                var row=(FlowLayoutPanel)input.Parent;row.Size=new Size(400,33);row.Controls[0].Width=110;
                if(input is NumericUpDown){((BrushSlider)row.Controls[1]).UseTheme(accent);row.Controls[1].Width=180;input.Width=75;}
                else input.Width=230;
                if(input is Button){var swatch=(Button)input;swatch.FlatStyle=FlatStyle.Flat;swatch.FlatAppearance.BorderColor=Color.FromArgb(205,213,224);}
                page.Controls.Add(row);
            }
        };
        group("笔尖",new Control[]{tip,numbers["size"],numbers["opacity"],numbers["flow"],numbers["hardness"],numbers["spacing"],numbers["angle"],numbers["roundness"]});
        group("动态与纹理",new Control[]{numbers["angleJitter"],numbers["dynamics"],numbers["scatter"],numbers["transfer"],follow,grain,numbers["texture"]});
        color.Parent.Controls[0].Text="起点色（前景色）";end.Parent.Controls[0].Text="终点色";gradient.Parent.Controls[0].Text="普通笔迹渐变";
        group("颜色",new Control[]{color,end,gradient});
        var gradientSample=new Panel{Width=365,Height=20,Margin=new Padding(3,10,0,0),AccessibleName="套索渐变预览"};
        gradientSample.Paint+=(o,e)=>{
            var bounds=gradientSample.ClientRectangle;
            if(bounds.Width<1||bounds.Height<1)return;
            using(var fill=new LinearGradientBrush(bounds,color.BackColor,end.BackColor,LinearGradientMode.Horizontal))
                e.Graphics.FillRectangle(fill,bounds);
        };
        color.BackColorChanged+=(o,e)=>gradientSample.Invalidate();
        end.BackColorChanged+=(o,e)=>gradientSample.Invalidate();
        pages.Last().Controls.Add(gradientSample);select(0);
        var footer=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.RightToLeft,WrapContents=false,Margin=Padding.Empty,Padding=new Padding(0,8,0,0)};
        root.Controls.Add(footer,0,4);
        var apply=ActionButton("应用到页面画笔",()=>{var settings=Get();var xml=Engine.Attributes("brush",settings);if(preset.SelectedItem!=null)xml.SetAttributeValue("preset",preset.SelectedItem);Store.Write(file,xml.ToString());Close();});
        PanelButton(apply,accent,Color.White);apply.Width=136;footer.Controls.Add(apply);AcceptButton=apply;
        var cancel=new Button{Text="取消",Width=70,DialogResult=DialogResult.Cancel};cancel.Click+=(o,e)=>Close();PanelButton(cancel,Color.White,ink);footer.Controls.Add(cancel);CancelButton=cancel;
        float dpi;using(var g=CreateGraphics())dpi=g.DpiX/96f;
        ClientSize=new Size(466,501);Scale(new SizeF(dpi,dpi));
        var screen=Screen.FromControl(this).WorkingArea;Height=Math.Min(Height,screen.Height);ResumeLayout(true);Shown+=(o,e)=>updateSample();
        if(File.Exists(file)){
            var saved=XElement.Load(file);var bag=new Dictionary<string,object>();
            foreach(var field in typeof(Settings).GetFields()){
                var attr=saved.Attribute(field.Name);if(attr==null)continue;
                bag[field.Name]=Convert.ChangeType(attr.Value,field.FieldType,System.Globalization.CultureInfo.InvariantCulture);
            }
            var settings=Engine.Json.ConvertToType<Settings>(bag);settings.Validate();Set(settings);SyncPreset(Get(),(string)saved.Attribute("preset"));
        }else updateSample();
    }
    void ClearPreview(){if(preview!=null){preview.Dispose();preview=null;}}
    void Cancel(){drag=axis=needsPreview=false;points=null;paper.Capture=false;ClearPreview();paper.Invalidate();}
    void Mode(bool selected){Cancel();lasso=selected;hint.Text=lasso?"  套索渐变　先圈出区域，松开后拖动确定渐变方向。Esc 取消。":"  画笔　拖动绘画。更改右侧笔尖与颜色可组合出新预设。";}
    Mark Current(){return new Mark{mode=lasso?"gradient":"stroke",brush=Get(),seed=seed,points=points,axis=axis?new[]{from[0],from[1],to[0],to[1]}:null};}
    void Down(object o,MouseEventArgs e){if(e.Button!=MouseButtons.Left||!Area.Contains(e.Location))return;drag=true;paper.Capture=true;seed=seeds.Next();var pt=PointAt(e);if(axis){from=to=pt;}else points=new List<double[]>{pt};needsPreview=true;}
    void MovePen(object o,MouseEventArgs e){if(!drag)return;var pt=PointAt(e);if(axis)to=pt;else{var last=points.Last();if(Math.Abs(pt[0]-last[0])+Math.Abs(pt[1]-last[1])<1)return;points.Add(pt);}needsPreview=true;if(lasso)paper.Invalidate();}
    void Up(MouseEventArgs e){if(!drag)return;MovePen(this,e);drag=false;paper.Capture=false;ClearPreview();
        if(lasso&&!axis){if(points.Count<3){Cancel();return;}axis=true;hint.Text="  在圈选区域上拖出一条线，设置渐变起点和终点。";paper.Invalidate();return;}
        var mark=Current();Engine.Apply(image,mark);painting.marks.Add(mark);dirty=true;undone.Clear();Mode(lasso);}
    void Draw(object o,PaintEventArgs e){var g=e.Graphics;g.FillRectangle(Brushes.White,Area);g.DrawImage(preview??image,Area);if(!lasso||points==null||points.Count<2)return;
        g.TranslateTransform(Area.X,Area.Y);g.ScaleTransform(ScaleFactor,ScaleFactor);
        using(var pen=new Pen(Color.RoyalBlue,1.5f/ScaleFactor)){pen.DashStyle=DashStyle.Dash;var line=points.Select(p=>new PointF((float)p[0],(float)p[1])).ToArray();g.DrawLines(pen,line);if(axis){g.DrawLine(pen,line.Last(),line[0]);if(drag)g.DrawLine(pen,(float)from[0],(float)from[1],(float)to[0],(float)to[1]);}}}
    void Undo(){Cancel();if(painting.marks.Count==0)return;undone.Push(painting.marks.Last());painting.marks.RemoveAt(painting.marks.Count-1);var next=Engine.Render(painting);image.Dispose();image=next;dirty=true;paper.Invalidate();}
    void Redo(){Cancel();if(undone.Count==0)return;var mark=undone.Pop();Engine.Apply(image,mark);painting.marks.Add(mark);dirty=true;paper.Invalidate();}
    void SetSource(string path){sourcePath=path;Text="MoleculeStudio · 画笔工作区 · "+Path.GetFileName(path);}
    void Save(){
        bool brush=string.Equals(Path.GetExtension(sourcePath),".msbrush",StringComparison.OrdinalIgnoreCase);
        using(var d=new SaveFileDialog{Filter="可编辑 CDXML|*.cdxml|画稿 (*.msbrush)|*.msbrush",DefaultExt=brush?"msbrush":"cdxml",
            FilterIndex=brush?2:1,FileName=Path.GetFileNameWithoutExtension(sourcePath)}){
            if(d.ShowDialog(this)!=DialogResult.OK)return;
            if(Engine.IsDocument(d.FileName))Engine.VectorInDocument(d.FileName,painting,template,brushIndex);
            else Store.Write(d.FileName,Engine.Json.Serialize(painting));
            SetSource(d.FileName);dirty=false;
        }
    }
    void Open(){
        using(var d=new OpenFileDialog{Filter="可编辑画稿|*.cdxml;*.msbrush"}){
            if(d.ShowDialog(this)!=DialogResult.OK)return;
            if(dirty&&MessageBox.Show(this,"放弃当前未保存的画稿？","画笔",MessageBoxButtons.YesNo)!=DialogResult.Yes)return;
            OpenPainting(d.FileName);
        }
    }
    public async void OpenPainting(string path){
        if(loading)return;
        Cancel();loading=true;UseWaitCursor=true;
        foreach(Control control in Controls)if(control!=hint)control.Enabled=false;
        hint.Text="  正在打开画稿…";
        try{
        XDocument doc=null;XElement selected=null;int index=0;
        if(Engine.IsDocument(path)){
            doc=Engine.LoadXml(path);var objects=Engine.BrushObjects(doc);
            if(objects.Length==0)throw new InvalidDataException("这个 CDXML 没有逐笔数据。旧版画稿可从 .msbrush 打开后另存为 CDXML。");
            if(objects.Length>1)using(var dialog=new Form{Text="选择要编辑的画稿",Width=330,Height=140,StartPosition=FormStartPosition.CenterParent}){
                var list=new ComboBox{Dock=DockStyle.Top,DropDownStyle=ComboBoxStyle.DropDownList};
                for(int i=0;i<objects.Length;i++)list.Items.Add("画稿 "+(i+1)+" · ID "+(string)objects[i].Attribute("id"));
                list.SelectedIndex=0;var ok=new Button{Text="打开",DialogResult=DialogResult.OK,Dock=DockStyle.Bottom};dialog.Controls.Add(list);dialog.Controls.Add(ok);dialog.AcceptButton=ok;
                if(dialog.ShowDialog(this)!=DialogResult.OK)return;index=list.SelectedIndex;
            }
            selected=objects[index];
        }
        var loaded=await Task.Run(()=>{
            var p=selected!=null?Engine.ReadBrush(selected):Engine.Json.Deserialize<Painting>(File.ReadAllText(path));
            if(p==null)throw new InvalidDataException("画稿内容为空。");
            return Tuple.Create(p,Engine.Render(p));
        });
        if(IsDisposed){loaded.Item2.Dispose();return;}
        image.Dispose();image=loaded.Item2;painting=loaded.Item1;
        template=doc;brushIndex=index;undone.Clear();dirty=false;SetSource(path);
        }catch(Exception ex){
            if(!IsDisposed)MessageBox.Show(this,ex.Message,"打开画稿失败",MessageBoxButtons.OK,MessageBoxIcon.Error);
        }finally{
            if(!IsDisposed){
                loading=false;UseWaitCursor=false;
                foreach(Control control in Controls)control.Enabled=true;
                Mode(lasso);
            }
        }
    }
    void Export(){using(var d=new SaveFileDialog{Filter="PNG 图片|*.png"})if(d.ShowDialog(this)==DialogResult.OK)image.Save(d.FileName,ImageFormat.Png);}
}
class Program {
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
    [STAThread]static int Main(string[] args){
        try{
            if(args.Length==0)return 2;
            if(args[0]=="--open"&&args.Length>=2){
                if(args.Length>2)Engine.VectorHost=args[2];
                Application.EnableVisualStyles();
                var editor=new Editor(null,false);editor.Shown+=(o,e)=>editor.OpenPainting(args[1]);
                Application.Run(editor);return 0;
            }
            if(args[0]=="--settings"){SetProcessDPIAware();Application.EnableVisualStyles();var panel=new Editor("",false);panel.ConfigurePageBrush(args[1]);Application.Run(panel);return 0;}
            if(args[0]=="--editor"){Application.EnableVisualStyles();Application.Run(new Editor(args[1],args.Length>2));return 0;}
            if(args[0]=="--presets"){File.WriteAllText(args[1],Engine.Json.Serialize(Presets.All()));return 0;}
            if(args[0]=="--save-preset"){Presets.Save(args[1],Engine.Json.Deserialize<Settings>(File.ReadAllText(args[2])));return 0;}
            if(args[0]=="--extract"){
                var objects=Engine.BrushObjects(Engine.LoadXml(args[1]));int index=int.Parse(args[3]);
                if(index<0||index>=objects.Length)throw new InvalidDataException("没有对应的可编辑画笔对象");
                File.WriteAllText(args[2],Engine.Json.Serialize(Engine.ReadBrush(objects[index])));return 0;
            }
            if(args[0]!="--render")return 2;
            var painting=Engine.Json.Deserialize<Painting>(File.ReadAllText(args[1]));
            if(Engine.IsDocument(args[2]))Engine.VectorInDocument(args[2],painting,args.Length>3?Engine.LoadXml(args[3]):null,args.Length>4?int.Parse(args[4]):0);
            else using(var img=Engine.Render(painting))img.Save(args[2],ImageFormat.Png);
            return 0;
        }catch(Exception ex){
            using(var stderr=new StreamWriter(Console.OpenStandardError(),new System.Text.UTF8Encoding(false)))stderr.WriteLine(ex.Message);
            return 1;
        }
    }
}
}
