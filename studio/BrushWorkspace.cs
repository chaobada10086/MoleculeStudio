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
    public Surface(){SetStyle(ControlStyles.Selectable,true);TabStop=true;DoubleBuffered=true;ResizeRedraw=true;BackColor=Color.FromArgb(51,55,64);}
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
    public void UseTheme(Color value,Color surface){accent=value;BackColor=surface;Invalidate();}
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
class StudioColorPicker {
    // Mirrored from studio/color_picker.hpp so WinForms matches the native C++ picker.
    public struct SwatchItem {
        public Color Color;
        public string Name;
        public SwatchItem(int r,int g,int b,string name){Color=Color.FromArgb(255,r,g,b);Name=name;}
    }
    public static readonly SwatchItem[] PrimarySwatches=new[]{
        new SwatchItem(0x00,0x00,0x00,"黑色"),
        new SwatchItem(0x25,0x63,0xEB,"蓝色"),
        new SwatchItem(0x7C,0x3A,0xED,"紫色"),
        new SwatchItem(0xDC,0x26,0x26,"红色"),
        new SwatchItem(0x16,0xA3,0x4A,"绿色"),
        new SwatchItem(0xEA,0xB3,0x08,"黄色"),
        new SwatchItem(0x64,0x74,0x8B,"蓝灰"),
        new SwatchItem(0x33,0x41,0x55,"石板灰")
    };
    public static readonly SwatchItem[] ExtendedSwatches=new[]{
        new SwatchItem(0xFF,0xFF,0xFF,"白色"),
        new SwatchItem(0xDC,0x1E,0x1E,"经典红"),
        new SwatchItem(0x00,0x46,0xDC,"经典蓝"),
        new SwatchItem(0x00,0x8C,0x46,"经典绿"),
        new SwatchItem(0xB4,0x00,0xB4,"经典紫"),
        new SwatchItem(0xE6,0x82,0x00,"橙色"),
        new SwatchItem(0x6E,0x6E,0x6E,"中灰"),
        new SwatchItem(0x0D,0x94,0x88,"青绿")
    };
    [DllImport("dwmapi.dll")]
    static extern int DwmSetWindowAttribute(IntPtr hwnd,int attr,ref int value,int size);
    static void ApplyRoundedCorners(IntPtr handle,bool dark){
        if(dark){int enabled=1;DwmSetWindowAttribute(handle,20,ref enabled,sizeof(int));}
        try{int pref=2;DwmSetWindowAttribute(handle,33,ref pref,sizeof(int));}catch{}
    }
    static bool SameRgb(Color a,Color b){return a.R==b.R&&a.G==b.G&&a.B==b.B;}
    static double Luminance(Color c){
        Func<int,double> lin=v=>{double x=v/255.0;return x<=0.04045?x/12.92:Math.Pow((x+0.055)/1.055,2.4);};
        return 0.2126*lin(c.R)+0.7152*lin(c.G)+0.0722*lin(c.B);
    }
    static GraphicsPath RoundRect(RectangleF r,float radius){
        var p=new GraphicsPath();
        float d=Math.Max(1f,Math.Min(radius*2f,Math.Min(r.Width,r.Height)));
        p.AddArc(r.X,r.Y,d,d,180,90);
        p.AddArc(r.Right-d,r.Y,d,d,270,90);
        p.AddArc(r.Right-d,r.Bottom-d,d,d,0,90);
        p.AddArc(r.X,r.Bottom-d,d,d,90,90);
        p.CloseFigure();
        return p;
    }
    static void PaintSwatch(Graphics g,RectangleF cell,Color fill,bool selected,bool hovered,bool focused,Color accent,float dpi){
        float inset=3f*dpi;
        var inner=new RectangleF(cell.X+inset,cell.Y+inset,cell.Width-inset*2f,cell.Height-inset*2f);
        float radius=Math.Min(5.5f*dpi,inner.Width*0.26f);
        if(hovered&&!selected){
            using(var hp=RoundRect(cell,radius+2f*dpi))
            using(var hb=new SolidBrush(Color.FromArgb(236,242,250)))
                g.FillPath(hb,hp);
        }
        using(var fp=RoundRect(inner,radius))
        using(var fb=new SolidBrush(Color.FromArgb(255,fill.R,fill.G,fill.B))){
            g.FillPath(fb,fp);
            double lum=Luminance(fill);
            using(var op=new Pen(lum>0.65?Color.FromArgb(88,15,23,42):Color.FromArgb(30,15,23,42),1f*dpi))
                g.DrawPath(op,fp);
        }
        if(selected||focused){
            var ring=new RectangleF(cell.X+0.8f*dpi,cell.Y+0.8f*dpi,cell.Width-1.6f*dpi,cell.Height-1.6f*dpi);
            using(var rp=RoundRect(ring,radius+2.2f*dpi))
            using(var pen=new Pen(accent,(selected?1.85f:1.25f)*dpi))
                g.DrawPath(pen,rp);
        }
    }
    static void RgbToHsv(Color c,out double h,out double s,out double v){
        double rf=c.R/255.0,gf=c.G/255.0,bf=c.B/255.0;
        double mx=Math.Max(rf,Math.Max(gf,bf)),mn=Math.Min(rf,Math.Min(gf,bf)),d=mx-mn;
        v=mx;s=mx>1e-9?d/mx:0.0;
        if(d<=1e-9)h=0.0;
        else if(mx==rf){h=60.0*(((gf-bf)/d)%6.0);if(h<0)h+=360.0;}
        else if(mx==gf)h=60.0*(((bf-rf)/d)+2.0);
        else h=60.0*(((rf-gf)/d)+4.0);
    }
    static Color HsvToRgb(double h,double s,double v){
        h=h%360.0;if(h<0)h+=360.0;
        s=Math.Max(0.0,Math.Min(1.0,s));v=Math.Max(0.0,Math.Min(1.0,v));
        double c=v*s,x=c*(1.0-Math.Abs((h/60.0)%2.0-1.0)),m=v-c;
        double rf=0,gf=0,bf=0;
        if(h<60){rf=c;gf=x;}else if(h<120){rf=x;gf=c;}else if(h<180){gf=c;bf=x;}
        else if(h<240){gf=x;bf=c;}else if(h<300){rf=x;bf=c;}else{rf=c;bf=x;}
        return Color.FromArgb(255,
            Math.Max(0,Math.Min(255,(int)Math.Round((rf+m)*255.0))),
            Math.Max(0,Math.Min(255,(int)Math.Round((gf+m)*255.0))),
            Math.Max(0,Math.Min(255,(int)Math.Round((bf+m)*255.0))));
    }
    static bool TryParseHex(string text,out Color color){
        color=Color.Black;
        if(text==null)return false;
        string s=text.Trim();
        if(s.StartsWith("#"))s=s.Substring(1);
        if(s.Length==3)s=""+s[0]+s[0]+s[1]+s[1]+s[2]+s[2];
        if(s.Length!=6)return false;
        int rgb;
        if(!int.TryParse(s,System.Globalization.NumberStyles.HexNumber,System.Globalization.CultureInfo.InvariantCulture,out rgb))return false;
        color=Color.FromArgb(255,(rgb>>16)&255,(rgb>>8)&255,rgb&255);
        return true;
    }
    class CustomDialog:Form {
        readonly Color original,accent;
        readonly float dpi;
        readonly List<SwatchItem> swatches=new List<SwatchItem>();
        readonly List<RectangleF> swatchRects=new List<RectangleF>();
        readonly TextBox hexBox=new TextBox(),rBox=new TextBox(),gBox=new TextBox(),bBox=new TextBox();
        readonly ToolTip tip=new ToolTip();
        Rectangle svRect,hueRect,origRect,currRect;
        Bitmap svBmp,hueBmp;
        double hue,sat,val;
        int dragMode,hoverSwatch=-1;
        bool updating;
        public Color SelectedColor{get;private set;}
        readonly bool dark;
        public CustomDialog(string title,Color initial,Color themeAccent,bool dark){
            this.dark=dark;
            original=Color.FromArgb(255,initial.R,initial.G,initial.B);
            SelectedColor=original;
            accent=themeAccent;
            RgbToHsv(original,out hue,out sat,out val);
            swatches.AddRange(PrimarySwatches);
            swatches.AddRange(ExtendedSwatches);
            Text=string.IsNullOrEmpty(title)?"更多颜色":title;
            FormBorderStyle=FormBorderStyle.FixedDialog;
            MaximizeBox=MinimizeBox=false;ShowInTaskbar=false;
            StartPosition=FormStartPosition.CenterParent;
            BackColor=dark?Color.FromArgb(38,46,57):Color.White;ForeColor=dark?Color.FromArgb(229,236,245):Color.FromArgb(32,43,61);
            Font=new Font("Microsoft YaHei UI",9f);
            DoubleBuffered=true;KeyPreview=true;
            using(var g=CreateGraphics())dpi=Math.Max(1f,g.DpiX/96f);
            Func<int,int> S=v=>(int)Math.Round(v*dpi);
            ClientSize=new Size(S(264),S(326));
            svRect=new Rectangle(S(14),S(12),S(210),S(112));
            hueRect=new Rectangle(S(232),S(12),S(18),S(112));
            origRect=new Rectangle(S(14),S(134),S(36),S(24));
            currRect=new Rectangle(S(50),S(134),S(36),S(24));
            Action<TextBox,int,int,int,int> placeBox=(box,x,y,w,max)=>{
                if(dark){box.BackColor=Color.FromArgb(50,60,73);box.ForeColor=ForeColor;}
                box.SetBounds(S(x),S(y),S(w),S(22));box.MaxLength=max;box.BorderStyle=BorderStyle.FixedSingle;
                Controls.Add(box);
            };
            placeBox(hexBox,102,135,76,7);
            placeBox(rBox,14,174,56,3);
            placeBox(gBox,80,174,56,3);
            placeBox(bBox,146,174,56,3);
            for(int i=0;i<swatches.Count;i++){
                int col=i%8,row=i/8;
                swatchRects.Add(new RectangleF(S(14)+col*S(30),S(210)+row*S(30),S(26),S(26)));
            }
            var cancel=new Button{Text="取消",DialogResult=DialogResult.Cancel,FlatStyle=FlatStyle.Flat,BackColor=dark?Color.FromArgb(58,70,85):Color.White,ForeColor=this.ForeColor};
            cancel.FlatAppearance.BorderColor=Color.FromArgb(205,213,224);
            cancel.SetBounds(S(112),S(284),S(64),S(28));
            var ok=new Button{Text="确定",DialogResult=DialogResult.OK,FlatStyle=FlatStyle.Flat,BackColor=accent,ForeColor=Color.White};
            ok.FlatAppearance.BorderSize=0;
            ok.SetBounds(S(184),S(284),S(66),S(28));
            Controls.Add(cancel);Controls.Add(ok);
            AcceptButton=ok;CancelButton=cancel;
            hexBox.TextChanged+=(o,e)=>{
                if(updating)return;
                Color parsed;
                if(TryParseHex(hexBox.Text,out parsed)){SetColor(parsed,true,false,true);}
            };
            EventHandler rgbChanged=(o,e)=>{
                if(updating)return;
                int rv,gv,bv;
                if(int.TryParse(rBox.Text,out rv)&&int.TryParse(gBox.Text,out gv)&&int.TryParse(bBox.Text,out bv)){
                    rv=Math.Max(0,Math.Min(255,rv));gv=Math.Max(0,Math.Min(255,gv));bv=Math.Max(0,Math.Min(255,bv));
                    SetColor(Color.FromArgb(255,rv,gv,bv),true,true,false);
                }
            };
            rBox.TextChanged+=rgbChanged;gBox.TextChanged+=rgbChanged;bBox.TextChanged+=rgbChanged;
            RebuildHue();RebuildSv();SyncBoxes(true,true);
        }
        protected override void OnHandleCreated(EventArgs e){base.OnHandleCreated(e);ApplyRoundedCorners(Handle,dark);}
        protected override void Dispose(bool disposing){
            if(disposing){if(svBmp!=null)svBmp.Dispose();if(hueBmp!=null)hueBmp.Dispose();tip.Dispose();}
            base.Dispose(disposing);
        }
        void RebuildHue(){
            if(hueBmp!=null)hueBmp.Dispose();
            int w=Math.Max(1,hueRect.Width),h=Math.Max(1,hueRect.Height);
            hueBmp=new Bitmap(w,h,PixelFormat.Format32bppArgb);
            for(int y=0;y<h;y++){
                Color c=HsvToRgb(360.0*y/Math.Max(1,h-1),1.0,1.0);
                for(int x=0;x<w;x++)hueBmp.SetPixel(x,y,c);
            }
        }
        void RebuildSv(){
            if(svBmp!=null)svBmp.Dispose();
            int w=Math.Max(1,svRect.Width),h=Math.Max(1,svRect.Height);
            svBmp=new Bitmap(w,h,PixelFormat.Format32bppArgb);
            for(int y=0;y<h;y++){
                double vv=1.0-(double)y/Math.Max(1,h-1);
                for(int x=0;x<w;x++){
                    double ss=(double)x/Math.Max(1,w-1);
                    svBmp.SetPixel(x,y,HsvToRgb(hue,ss,vv));
                }
            }
        }
        void SyncBoxes(bool syncHex,bool syncRgb){
            updating=true;
            if(syncHex)hexBox.Text="#"+SelectedColor.R.ToString("X2")+SelectedColor.G.ToString("X2")+SelectedColor.B.ToString("X2");
            if(syncRgb){
                rBox.Text=SelectedColor.R.ToString(System.Globalization.CultureInfo.InvariantCulture);
                gBox.Text=SelectedColor.G.ToString(System.Globalization.CultureInfo.InvariantCulture);
                bBox.Text=SelectedColor.B.ToString(System.Globalization.CultureInfo.InvariantCulture);
            }
            updating=false;
        }
        void SetColor(Color c,bool updateHsv,bool syncHex,bool syncRgb){
            SelectedColor=Color.FromArgb(255,c.R,c.G,c.B);
            if(updateHsv){double oldH=hue;RgbToHsv(SelectedColor,out hue,out sat,out val);if(sat<1e-6)hue=oldH;RebuildSv();}
            SyncBoxes(syncHex,syncRgb);
            Invalidate();
        }
        void UpdateDrag(Point pt){
            if(dragMode==1){
                sat=Math.Max(0.0,Math.Min(1.0,(pt.X-svRect.Left)/(double)Math.Max(1,svRect.Width-1)));
                val=Math.Max(0.0,Math.Min(1.0,1.0-(pt.Y-svRect.Top)/(double)Math.Max(1,svRect.Height-1)));
                SelectedColor=HsvToRgb(hue,sat,val);
                SyncBoxes(true,true);Invalidate();
            }else if(dragMode==2){
                hue=Math.Max(0.0,Math.Min(359.99,360.0*(pt.Y-hueRect.Top)/(double)Math.Max(1,hueRect.Height-1)));
                RebuildSv();SelectedColor=HsvToRgb(hue,sat,val);
                SyncBoxes(true,true);Invalidate();
            }
        }
        protected override void OnMouseDown(MouseEventArgs e){
            base.OnMouseDown(e);
            if(e.Button!=MouseButtons.Left)return;
            if(svRect.Contains(e.Location)){dragMode=1;Capture=true;UpdateDrag(e.Location);return;}
            if(hueRect.Contains(e.Location)){dragMode=2;Capture=true;UpdateDrag(e.Location);return;}
            if(origRect.Contains(e.Location)){SetColor(original,true,true,true);return;}
            for(int i=0;i<swatchRects.Count;i++){
                if(swatchRects[i].Contains(e.Location)){SetColor(swatches[i].Color,true,true,true);return;}
            }
        }
        protected override void OnMouseMove(MouseEventArgs e){
            base.OnMouseMove(e);
            if(dragMode!=0){UpdateDrag(e.Location);return;}
            int hit=-1;
            for(int i=0;i<swatchRects.Count;i++)if(swatchRects[i].Contains(e.Location)){hit=i;break;}
            if(hit!=hoverSwatch){
                hoverSwatch=hit;
                tip.SetToolTip(this,hit>=0?swatches[hit].Name:"");
                Invalidate();
            }
        }
        protected override void OnMouseUp(MouseEventArgs e){
            base.OnMouseUp(e);
            if(dragMode!=0){dragMode=0;Capture=false;}
        }
        protected override void OnPaint(PaintEventArgs e){
            var g=e.Graphics;g.SmoothingMode=SmoothingMode.AntiAlias;
            if(svBmp!=null)g.DrawImageUnscaled(svBmp,svRect.Location);
            if(hueBmp!=null)g.DrawImageUnscaled(hueBmp,hueRect.Location);
            using(var bp=new Pen(Color.FromArgb(205,213,224),1f*dpi)){
                g.DrawRectangle(bp,svRect);g.DrawRectangle(bp,hueRect);
            }
            float sx=svRect.Left+(float)(sat*(svRect.Width-1));
            float sy=svRect.Top+(float)((1.0-val)*(svRect.Height-1));
            float sr=5f*dpi;
            using(var outer=new Pen(Color.White,2f*dpi))
            using(var inner=new Pen(Color.FromArgb(32,43,61),1f*dpi)){
                g.DrawEllipse(outer,sx-sr,sy-sr,sr*2,sr*2);
                g.DrawEllipse(inner,sx-sr-1f,sy-sr-1f,sr*2+2f,sr*2+2f);
            }
            float hy=hueRect.Top+(float)((hue/360.0)*(hueRect.Height-1));
            using(var hp=new Pen(Color.FromArgb(32,43,61),2f*dpi))
                g.DrawRectangle(hp,hueRect.Left-1,hy-2f*dpi,hueRect.Width+2,4f*dpi);
            using(var ob=new SolidBrush(original))g.FillRectangle(ob,origRect);
            using(var cb=new SolidBrush(SelectedColor))g.FillRectangle(cb,currRect);
            using(var bp=new Pen(Color.FromArgb(205,213,224),1f*dpi)){
                g.DrawRectangle(bp,origRect);g.DrawRectangle(bp,currRect);
            }
            using(var lblFont=new Font("Microsoft YaHei UI",8f))
            using(var mb=new SolidBrush(dark?Color.FromArgb(177,193,212):Color.FromArgb(96,110,130))){
                g.DrawString("HEX",lblFont,mb,hexBox.Left,hexBox.Top-14f*dpi);
                g.DrawString("R",lblFont,mb,rBox.Left,rBox.Top-14f*dpi);
                g.DrawString("G",lblFont,mb,gBox.Left,gBox.Top-14f*dpi);
                g.DrawString("B",lblFont,mb,bBox.Left,bBox.Top-14f*dpi);
            }
            for(int i=0;i<swatches.Count;i++){
                PaintSwatch(g,swatchRects[i],swatches[i].Color,SameRgb(SelectedColor,swatches[i].Color),i==hoverSwatch,false,accent,dpi);
            }
        }
    }
    class Popover:Form {
        readonly string caption;
        readonly Color initialColor,accent;
        readonly float dpi;
        readonly RectangleF[] swatchRects=new RectangleF[8];
        readonly RectangleF moreRect;
        readonly ToolTip tip=new ToolTip();
        int hoverIndex=-1,focusIndex=0;
        bool openingCustom;
        public Color SelectedColor{get;private set;}
        protected override CreateParams CreateParams{
            get{
                var cp=base.CreateParams;
                cp.ClassStyle|=0x00020000; // CS_DROPSHADOW
                return cp;
            }
        }
        readonly bool dark;
        public Popover(string title,Color initial,Color themeAccent,Control anchor,bool dark){
            this.dark=dark;
            caption=string.IsNullOrEmpty(title)?"颜色":title;
            initialColor=Color.FromArgb(255,initial.R,initial.G,initial.B);
            SelectedColor=initialColor;
            accent=themeAccent;
            FormBorderStyle=FormBorderStyle.None;ShowInTaskbar=false;StartPosition=FormStartPosition.Manual;
            BackColor=dark?Color.FromArgb(38,46,57):Color.White;ForeColor=dark?Color.FromArgb(229,236,245):Color.FromArgb(32,43,61);DoubleBuffered=true;KeyPreview=true;
            using(var g=CreateGraphics())dpi=Math.Max(1f,g.DpiX/96f);
            float pad=10f*dpi,headerH=20f*dpi,cell=30f*dpi,gap=4f*dpi,moreH=28f*dpi;
            float gridW=4*cell+3*gap;
            float w=pad*2f+gridW;
            float gridTop=pad+headerH+4f*dpi;
            for(int i=0;i<8;i++){
                int col=i%4,row=i/4;
                swatchRects[i]=new RectangleF(pad+col*(cell+gap),gridTop+row*(cell+gap),cell,cell);
                if(SameRgb(PrimarySwatches[i].Color,initialColor))focusIndex=i;
            }
            float divY=gridTop+2*cell+gap+8f*dpi;
            moreRect=new RectangleF(pad,divY+5f*dpi,gridW,moreH);
            float h=moreRect.Bottom+pad;
            ClientSize=new Size((int)Math.Ceiling(w),(int)Math.Ceiling(h));
            var work=(anchor!=null?Screen.FromControl(anchor):Screen.FromPoint(Cursor.Position)).WorkingArea;
            Point pos=anchor!=null?anchor.PointToScreen(new Point(0,anchor.Height+(int)(4*dpi))):Cursor.Position;
            if(pos.Y+Height>work.Bottom&&anchor!=null){
                pos=anchor.PointToScreen(new Point(0,-Height-(int)(4*dpi)));
            }
            pos.X=Math.Max(work.Left+4,Math.Min(work.Right-Width-4,pos.X));
            pos.Y=Math.Max(work.Top+4,Math.Min(work.Bottom-Height-4,pos.Y));
            Location=pos;
            Deactivate+=(o,e)=>{if(!openingCustom&&DialogResult==DialogResult.None){DialogResult=DialogResult.Cancel;Close();}};
        }
        protected override void OnHandleCreated(EventArgs e){base.OnHandleCreated(e);ApplyRoundedCorners(Handle,dark);}
        protected override void Dispose(bool disposing){if(disposing)tip.Dispose();base.Dispose(disposing);}
        void OpenMore(){
            openingCustom=true;
            Hide();
            using(var dlg=new CustomDialog(caption,initialColor,accent,dark)){
                if(dlg.ShowDialog(Owner)==DialogResult.OK){
                    SelectedColor=dlg.SelectedColor;
                    DialogResult=DialogResult.OK;
                }else{
                    DialogResult=DialogResult.Cancel;
                }
            }
            Close();
        }
        void ActivateIndex(int idx){
            if(idx>=0&&idx<8){SelectedColor=PrimarySwatches[idx].Color;DialogResult=DialogResult.OK;Close();}
            else if(idx==8)OpenMore();
        }
        protected override void OnMouseMove(MouseEventArgs e){
            base.OnMouseMove(e);
            int hit=-1;
            for(int i=0;i<8;i++)if(swatchRects[i].Contains(e.Location)){hit=i;break;}
            if(hit<0&&moreRect.Contains(e.Location))hit=8;
            if(hit!=hoverIndex){
                hoverIndex=hit;
                if(hit>=0)focusIndex=hit;
                tip.SetToolTip(this,(hit>=0&&hit<8)?PrimarySwatches[hit].Name:"");
                Invalidate();
            }
        }
        protected override void OnMouseLeave(EventArgs e){
            base.OnMouseLeave(e);
            if(hoverIndex!=-1){hoverIndex=-1;Invalidate();}
        }
        protected override void OnMouseUp(MouseEventArgs e){
            base.OnMouseUp(e);
            if(e.Button!=MouseButtons.Left)return;
            for(int i=0;i<8;i++)if(swatchRects[i].Contains(e.Location)){ActivateIndex(i);return;}
            if(moreRect.Contains(e.Location))OpenMore();
        }
        protected override bool ProcessCmdKey(ref Message msg,Keys keyData){
            if(keyData==Keys.Escape){DialogResult=DialogResult.Cancel;Close();return true;}
            if(keyData==Keys.Return||keyData==Keys.Space){ActivateIndex(focusIndex);return true;}
            if(keyData==Keys.Left){focusIndex=(focusIndex+8)%9;Invalidate();return true;}
            if(keyData==Keys.Right){focusIndex=(focusIndex+1)%9;Invalidate();return true;}
            if(keyData==Keys.Up){focusIndex=focusIndex==8?4:(focusIndex>=4?focusIndex-4:8);Invalidate();return true;}
            if(keyData==Keys.Down){focusIndex=focusIndex==8?0:(focusIndex<4?focusIndex+4:8);Invalidate();return true;}
            return base.ProcessCmdKey(ref msg,keyData);
        }
        protected override void OnPaint(PaintEventArgs e){
            var g=e.Graphics;g.SmoothingMode=SmoothingMode.AntiAlias;
            g.Clear(BackColor);
            var borderRect=new RectangleF(0.5f,0.5f,ClientSize.Width-1f,ClientSize.Height-1f);
            using(var pen=new Pen(Color.FromArgb(205,213,224),1f*dpi))
                g.DrawRectangle(pen,borderRect.X,borderRect.Y,borderRect.Width,borderRect.Height);
            float pad=10f*dpi;
            using(var titleFont=new Font("Microsoft YaHei UI",9f,FontStyle.Bold))
            using(var tb=new SolidBrush(ForeColor))
                g.DrawString(caption,titleFont,tb,pad,pad);
            for(int i=0;i<8;i++){
                PaintSwatch(g,swatchRects[i],PrimarySwatches[i].Color,SameRgb(initialColor,PrimarySwatches[i].Color),hoverIndex==i,focusIndex==i,accent,dpi);
            }
            float divY=moreRect.Top-5f*dpi;
            using(var dp=new Pen(Color.FromArgb(228,233,240),1f*dpi))
                g.DrawLine(dp,pad,divY,ClientSize.Width-pad,divY);
            if(hoverIndex==8||focusIndex==8){
                using(var mp=RoundRect(moreRect,6f*dpi))
                using(var mb=new SolidBrush(dark?Color.FromArgb(66,83,103):Color.FromArgb(236,242,250)))
                    g.FillPath(mb,mp);
            }
            using(var sf=new StringFormat{Alignment=StringAlignment.Center,LineAlignment=StringAlignment.Center})
            using(var mf=new Font("Microsoft YaHei UI",9f))
            using(var tb=new SolidBrush(ForeColor))
                g.DrawString("更多颜色…",mf,tb,moreRect,sf);
        }
    }
    public static bool Pick(IWin32Window owner,Control anchor,string title,Color initial,Color themeAccent,bool dark,out Color chosen){
        chosen=initial;
        using(var pop=new Popover(title,initial,themeAccent,anchor,dark)){
            if(pop.ShowDialog(owner)==DialogResult.OK){
                chosen=pop.SelectedColor;
                return true;
            }
        }
        return false;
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
    class Edit {
        public int index;public Mark before,after;
    }
    readonly Stack<Edit> history=new Stack<Edit>(),undone=new Stack<Edit>();
    readonly List<Rectangle> bounds=new List<Rectangle>();
    readonly NumericUpDown number=new NumericUpDown{Minimum=1,Maximum=60000,Width=70};
    readonly FlowLayoutPanel editBar=new FlowLayoutPanel{Dock=DockStyle.Top,Height=36,WrapContents=false};
    readonly Label count=new Label{Width=85,Height=26,TextAlign=ContentAlignment.MiddleLeft};
    Button selectButton,applyButton,removeButton;
    Settings initial;
    bool picking,moving;int chosen=-1;
    Point lastClick=new Point(-100,-100),startDrag;
    float dx,dy,zoom=1,offsetX,offsetY;
    readonly Random seeds=new Random();
    readonly string result; bool lasso,drag,axis,dirty;List<double[]> points;double[] from,to;
    readonly Timer previewTimer=new Timer{Interval=45};Bitmap preview;bool needsPreview;int seed;
    static Color C(string hex){return ColorTranslator.FromHtml(hex);}
    float ScaleFactor{get{return zoom*Math.Max(.01f,Math.Min((paper.Width-20f)/painting.width,(paper.Height-20f)/painting.height));}}
    RectangleF Area{get{float s=ScaleFactor,w=painting.width*s,h=painting.height*s;return new RectangleF((paper.Width-w)/2+offsetX,(paper.Height-h)/2+offsetY,w,h);}}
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
    Color themeAccent=Color.FromArgb(64,98,190);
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
    void Colors(Button b){
        string title=b==end?"终点色":"起点色";
        Color picked;
        if(StudioColorPicker.Pick(this,b,title,b.BackColor,themeAccent,night&&!SystemInformation.HighContrast,out picked))b.BackColor=picked;
    }
    void ReloadPresets(string selected){available=Presets.All();preset.Items.Clear();foreach(var key in available.Keys)preset.Items.Add(key);preset.SelectedItem=selected;}
    public Editor(string output,bool gradientMode){
        result=output;Text="MoleculeStudio · 画笔工作区";var screen=Screen.FromPoint(Cursor.Position).WorkingArea;Width=Math.Min(1240,screen.Width);Height=Math.Min(830,screen.Height);MinimumSize=new Size(Math.Min(760,screen.Width),Math.Min(540,screen.Height));StartPosition=FormStartPosition.CenterScreen;KeyPreview=true;
        image=Engine.Blank(painting);paper.Dock=DockStyle.Fill;Controls.Add(paper);
        options.Dock=DockStyle.Right;options.Width=255;options.BackColor=Color.WhiteSmoke;options.FlowDirection=FlowDirection.TopDown;options.WrapContents=false;options.AutoScroll=true;options.Padding=new Padding(6);Controls.Add(options);
        Controls.Add(editBar);
        var bar=new FlowLayoutPanel{Dock=DockStyle.Top,AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink};Controls.Add(bar);hint.Dock=DockStyle.Bottom;hint.Height=26;Controls.Add(hint);
        selectButton=ActionButton("选笔",PickMode);bar.Controls.Add(selectButton);
        editBar.Controls.Add(new Label{Text="第",Width=24,Height=26,TextAlign=ContentAlignment.MiddleRight});
        editBar.Controls.Add(number);editBar.Controls.Add(count);
        editBar.Controls.Add(ActionButton("定位",()=>{SelectMark((int)number.Value-1);paper.Focus();}));
        applyButton=ActionButton("应用到本笔",ChangeBrush);editBar.Controls.Add(applyButton);
        removeButton=ActionButton("删除本笔",DeleteMark);editBar.Controls.Add(removeButton);
        editBar.Controls.Add(ActionButton("适合窗口",()=>{zoom=1;offsetX=offsetY=0;paper.Invalidate();}));
        number.KeyDown+=(o,e)=>{if(e.KeyCode==Keys.Enter){SelectMark((int)number.Value-1);paper.Focus();e.SuppressKeyPress=true;}};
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
        paper.PreviewKeyDown+=(o,e)=>{if(picking&&(e.KeyCode==Keys.Left||e.KeyCode==Keys.Right||e.KeyCode==Keys.Up||e.KeyCode==Keys.Down))e.IsInputKey=true;};
        paper.Paint+=Draw;paper.MouseDown+=(o,e)=>Safe(()=>Down(o,e));
        paper.MouseWheel+=(o,e)=>{
            if(drag||moving||!picking||!Area.Contains(e.Location))return;
            var pt=PointAt(e);zoom=Math.Min(16,Math.Max(1,zoom*(e.Delta>0?1.25f:.8f)));
            offsetX+=(float)(e.X-Area.Left-pt[0]*ScaleFactor);offsetY+=(float)(e.Y-Area.Top-pt[1]*ScaleFactor);
            if(zoom<=1)offsetX=offsetY=0;paper.Invalidate();
        };paper.MouseMove+=MovePen;paper.MouseUp+=(o,e)=>Safe(()=>Up(e));
        paper.MouseCaptureChanged+=(o,e)=>{if((drag||moving)&&!paper.Capture)Cancel();};
        previewTimer.Tick+=(o,e)=>{if(!needsPreview||!drag||lasso)return;needsPreview=false;Safe(()=>{ClearPreview();preview=(Bitmap)image.Clone();Engine.Apply(preview,Current());paper.Invalidate();});};previewTimer.Start();
        KeyDown+=(o,e)=>{if(loading)return;if(e.KeyCode==Keys.Escape){Cancel();if(picking)SelectMark(-1);e.Handled=true;}
            else if(e.Control&&e.KeyCode==Keys.Z){Safe(Undo);e.SuppressKeyPress=true;}
            else if(e.Control&&e.KeyCode==Keys.Y){Safe(Redo);e.SuppressKeyPress=true;}
            else if(picking&&chosen>=0&&paper.Focused&&!moving&&(e.KeyCode==Keys.Left||e.KeyCode==Keys.Right||e.KeyCode==Keys.Up||e.KeyCode==Keys.Down)){
                int step=e.Shift?10:1;
                Safe(()=>MoveMark(e.KeyCode==Keys.Left?-step:e.KeyCode==Keys.Right?step:0,e.KeyCode==Keys.Up?-step:e.KeyCode==Keys.Down?step:0));e.SuppressKeyPress=true;
            }
            else if(picking&&paper.Focused&&e.KeyCode==Keys.Delete){Safe(DeleteMark);e.SuppressKeyPress=true;}};
        FormClosing+=(o,e)=>{if(dirty&&MessageBox.Show(this,"离开前放弃尚未保存的画稿？","画笔",MessageBoxButtons.YesNo)!=DialogResult.Yes)e.Cancel=true;};
        FormClosed+=(o,e)=>{previewTimer.Dispose();ClearPreview();image.Dispose();};
    }
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode)]
    static extern uint GetPrivateProfileString(string section,string key,string fallback,System.Text.StringBuilder value,uint length,string path);
    bool night;
    Color FrameColor{get{return night?Color.FromArgb(38,46,57):SystemColors.Control;}}
    Color PanelColor{get{return night?Color.FromArgb(50,60,73):Color.White;}}
    Color ToolColor{get{return night?Color.FromArgb(58,70,85):SystemColors.Control;}}
    Color BrushAccent(string settingsFile){
        var palette=new System.Text.StringBuilder(512);
        GetPrivateProfileString("Skin","Palette","",palette,512,Path.Combine(Path.GetDirectoryName(Path.GetFullPath(settingsFile)),"interface.ini"));
        var values=palette.ToString().Split(new[]{' '},StringSplitOptions.RemoveEmptyEntries);
        int index,rgb;
        Color c=Color.FromArgb(64,98,190);
        if(values.Length>=6&&int.TryParse(values[0],out index)&&index>=0&&index<10&&index+1<values.Length&&int.TryParse(values[index+1],out rgb)){
            c=ColorTranslator.FromWin32(rgb);night=index==5;
        }
        Func<int,double> linear=v=>v<=10?v/3294.6:Math.Pow((v/255.0+.055)/1.055,2.4);
        while(.2126*linear(c.R)+.7152*linear(c.G)+.0722*linear(c.B)>.1833)
            c=Color.FromArgb((int)Math.Round(c.R*.93),(int)Math.Round(c.G*.93),(int)Math.Round(c.B*.93));
        return c;
    }
    [DllImport("dwmapi.dll")]static extern int DwmSetWindowAttribute(IntPtr hwnd,int attr,ref int value,int bytes);
    void ThemeTools(Control parent){
        foreach(Control child in parent.Controls){
            if(child==color||child==end||child==paper||child==sample)continue;
            if(child is Button){
                var button=(Button)child;
                button.FlatStyle=FlatStyle.Flat;button.FlatAppearance.BorderColor=Color.FromArgb(80,96,115);
                if(button.BackColor!=themeAccent)button.BackColor=ToolColor;
            }else if(child is NumericUpDown||child is ComboBox||child is TextBox){
                child.BackColor=ToolColor;
                if(child is ComboBox)((ComboBox)child).FlatStyle=FlatStyle.Flat;
            }else child.BackColor=parent.BackColor;
            child.ForeColor=ForeColor;
            if(!(child is NumericUpDown))ThemeTools(child);
        }
    }
    protected override void OnShown(EventArgs e){
        if(!pageSettings){
            string dir=Environment.GetEnvironmentVariable("MOLECULE_STUDIO_DATA_DIR");
            if(!String.IsNullOrEmpty(dir))themeAccent=BrushAccent(Path.Combine(dir,"interface.ini"));
        }
        if(night&&!SystemInformation.HighContrast){
            BackColor=FrameColor;ForeColor=Color.FromArgb(229,236,245);
            ThemeTools(this);
            int on=1;DwmSetWindowAttribute(Handle,20,ref on,4);
        }
        base.OnShown(e);
    }
    static void PanelButton(Button button,Color background,Color foreground){
        button.AutoSize=false;button.FlatStyle=FlatStyle.Flat;button.BackColor=background;button.ForeColor=foreground;
        button.UseVisualStyleBackColor=false;button.FlatAppearance.BorderSize=0;button.Height=30;
    }
    public void ConfigurePageBrush(string file){
        pageSettings=true;SuspendLayout();previewTimer.Stop();Text="页面画笔参数";ShowIcon=false;
        FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=MinimizeBox=false;
        AutoScaleMode=AutoScaleMode.None;Font=new Font("Microsoft YaHei UI",9f);
        var accent=BrushAccent(file);themeAccent=accent;var ink=night?Color.FromArgb(229,236,245):Color.FromArgb(32,43,61);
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
                if(input is NumericUpDown){((BrushSlider)row.Controls[1]).UseTheme(accent,PanelColor);row.Controls[1].Width=180;input.Width=75;}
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
    void Cancel(){moving=false;dx=dy=0;drag=axis=needsPreview=false;points=null;paper.Capture=false;ClearPreview();paper.Invalidate();}
    void Mode(bool selected){Cancel();picking=false;chosen=-1;editBar.Visible=false;selectButton.BackColor=ToolColor;lasso=selected;hint.Text=lasso?"  套索渐变　先圈出区域，松开后拖动确定渐变方向。Esc 取消。":"  画笔　拖动绘画。更改右侧笔尖与颜色可组合出新预设。";}
    Mark Current(){return new Mark{mode=lasso?"gradient":"stroke",brush=Get(),seed=seed,points=points,axis=axis?new[]{from[0],from[1],to[0],to[1]}:null};}
    void Down(object o,MouseEventArgs e){if(e.Button!=MouseButtons.Left||!Area.Contains(e.Location))return;
        if(picking){PickAt(e);return;}
        drag=true;paper.Capture=true;seed=seeds.Next();var pt=PointAt(e);if(axis){from=to=pt;}else points=new List<double[]>{pt};needsPreview=true;}
    void MovePen(object o,MouseEventArgs e){
        if(moving){
            dx=(e.X-startDrag.X)/ScaleFactor;dy=(e.Y-startDrag.Y)/ScaleFactor;
            paper.Invalidate();return;
        }
        if(!drag)return;var pt=PointAt(e);if(axis)to=pt;else{var last=points.Last();if(Math.Abs(pt[0]-last[0])+Math.Abs(pt[1]-last[1])<1)return;points.Add(pt);}needsPreview=true;if(lasso)paper.Invalidate();}
    void MoveMark(float x,float y){
        var current=painting.marks[chosen];var next=CopyMark(current);
        foreach(var p in next.points){p[0]+=x;p[1]+=y;}
        if(next.axis!=null)for(int i=0;i<next.axis.Length;i+=2){next.axis[i]+=x;next.axis[i+1]+=y;}
        Commit(chosen,current,next);lastClick=new Point(-100,-100);
    }
    void Up(MouseEventArgs e){
        if(moving){
            MovePen(this,e);moving=false;paper.Capture=false;float x=dx,y=dy;dx=dy=0;
            if(Math.Abs(e.X-startDrag.X)+Math.Abs(e.Y-startDrag.Y)>=3){
                MoveMark(x,y);
            }
            paper.Invalidate();return;
        }
        if(!drag)return;MovePen(this,e);drag=false;paper.Capture=false;ClearPreview();
        if(lasso&&!axis){if(points.Count<3){Cancel();return;}axis=true;hint.Text="  在圈选区域上拖出一条线，设置渐变起点和终点。";paper.Invalidate();return;}
        var mark=Current();Commit(painting.marks.Count,null,mark);Mode(lasso);}
    void Draw(object o,PaintEventArgs e){var g=e.Graphics;g.FillRectangle(Brushes.White,Area);g.DrawImage(preview??image,Area);if(picking&&chosen>=0){Highlight(g);return;}if(!lasso||points==null||points.Count<2)return;
        g.TranslateTransform(Area.X,Area.Y);g.ScaleTransform(ScaleFactor,ScaleFactor);
        using(var pen=new Pen(Color.RoyalBlue,1.5f/ScaleFactor)){pen.DashStyle=DashStyle.Dash;var line=points.Select(p=>new PointF((float)p[0],(float)p[1])).ToArray();g.DrawLines(pen,line);if(axis){g.DrawLine(pen,line.Last(),line[0]);if(drag)g.DrawLine(pen,(float)from[0],(float)from[1],(float)to[0],(float)to[1]);}}}
    static Mark CopyMark(Mark m){
        return new Mark{mode=m.mode,seed=m.seed,brush=m.brush.Copy(),axis=m.axis==null?null:m.axis.ToArray(),
            points=m.points.Select(p=>p.ToArray()).ToList()};
    }
    void PickMode(){
        Cancel();picking=true;lasso=false;editBar.Visible=true;selectButton.BackColor=night?themeAccent:Color.LightSkyBlue;
        lastClick=new Point(-100,-100);SelectMark(-1);
    }
    void SelectMark(int index){
        chosen=index>=0&&index<painting.marks.Count?index:-1;
        number.Maximum=Math.Max(1,painting.marks.Count);count.Text="笔 / "+painting.marks.Count;
        applyButton.Enabled=removeButton.Enabled=chosen>=0;
        if(chosen>=0){
            number.Value=chosen+1;Set(painting.marks[chosen].brush);initial=Get();
            hint.Text="  第 "+(chosen+1)+" 笔　拖动或方向键移动 · 再点选下层 · 修改右侧参数后点“应用到本笔” · 滚轮缩放";
        }else hint.Text="  选笔　点击笔画或输入编号定位 · 重复点击切换下层 · 拖动移动 · 滚轮缩放";
        paper.Invalidate();
    }
    void PickAt(MouseEventArgs e){
        paper.Focus();var pt=PointAt(e);int x=(int)pt[0],y=(int)pt[1];
        var pixel=new Rectangle(x,y,1,1);
        int n=bounds.Count,top=chosen>=0&&Math.Abs(e.X-lastClick.X)<3&&Math.Abs(e.Y-lastClick.Y)<3?chosen-1:n-1;
        int found=-1;
        using(var scratch=new Bitmap(image.Width,image.Height,PixelFormat.Format32bppArgb)){
            for(int k=0;k<n;k++){
                int i=(n+top-k)%n;
                if(!bounds[i].Contains(x,y))continue;
                scratch.SetPixel(x,y,Color.Transparent);Engine.Apply(scratch,painting.marks[i],pixel);
                if(scratch.GetPixel(x,y).A>0){found=i;break;}
            }
        }
        lastClick=e.Location;SelectMark(found);
        if(found>=0){startDrag=e.Location;moving=true;paper.Capture=true;}
    }
    void Highlight(Graphics g){
        var m=painting.marks[chosen];float scale=ScaleFactor;var area=Area;
        var line=m.points.Select(p=>new PointF(area.X+((float)p[0]+dx)*scale,area.Y+((float)p[1]+dy)*scale)).ToArray();
        g.SmoothingMode=SmoothingMode.AntiAlias;
        foreach(bool outline in new[]{true,false})using(var pen=new Pen(outline?Color.Black:Color.Cyan,outline?4:2)){
            pen.LineJoin=LineJoin.Round;
            if(m.mode=="gradient")g.DrawPolygon(pen,line);else if(line.Length>1)g.DrawLines(pen,line);
            foreach(var pos in new[]{line.First(),line.Last()})g.DrawEllipse(pen,pos.X-4,pos.Y-4,8,8);
        }
    }
    void ChangeBrush(){
        if(chosen<0)return;
        var m=painting.marks[chosen];var next=CopyMark(m);var settings=Get();
        // Controls round to display precision. Preserve the original values of
        // every property the user left alone, including fractional diameters.
        foreach(var f in typeof(Settings).GetFields())
            if(!object.Equals(f.GetValue(initial),f.GetValue(settings)))f.SetValue(next.brush,f.GetValue(settings));
        if(!Same(m.brush,next.brush))Commit(chosen,m,next);
    }
    void DeleteMark(){if(chosen>=0)Commit(chosen,painting.marks[chosen],null);}
    void RepaintRegion(Rectangle region){
        region.Intersect(new Rectangle(0,0,image.Width,image.Height));
        if(region.Width<=0||region.Height<=0)return;
        using(var layer=Engine.Blank(painting)){
            for(int i=0;i<bounds.Count;i++)if(bounds[i].IntersectsWith(region))Engine.Apply(layer,painting.marks[i],region);
            Engine.CopyPixels(layer,image,region);
        }
    }
    void Replace(int i,Mark old,Mark next){
        Rectangle before=old==null?Rectangle.Empty:bounds[i];
        if(next!=null){
            if(old==null&&painting.marks.Count>=60000)throw new ArgumentException("笔画数已达上限");
            using(var check=new Bitmap(1,1))Engine.Apply(check,next);
        }
        if(old!=null){painting.marks.RemoveAt(i);bounds.RemoveAt(i);}
        if(next!=null){painting.marks.Insert(i,next);bounds.Insert(i,Engine.Bounds(next));}
        try{
            if(old==null&&i==bounds.Count-1)Engine.Apply(image,next);
            else if(next==null)RepaintRegion(before);
            else if(old==null)RepaintRegion(bounds[i]);
            else if(before.IntersectsWith(bounds[i]))RepaintRegion(Rectangle.Union(before,bounds[i]));
            else{RepaintRegion(before);RepaintRegion(bounds[i]);}
        }catch{
            if(next!=null){painting.marks.RemoveAt(i);bounds.RemoveAt(i);}
            if(old!=null){painting.marks.Insert(i,old);bounds.Insert(i,before);}
            var restored=Engine.Render(painting);image.Dispose();image=restored;throw;
        }
        dirty=true;if(picking)SelectMark(next==null?-1:i);paper.Invalidate();
    }
    void Commit(int i,Mark old,Mark next){
        Replace(i,old,next);history.Push(new Edit{index=i,before=old,after=next});undone.Clear();
    }
    void Undo(){
        Cancel();if(history.Count==0)return;var m=history.Peek();
        Replace(m.index,m.after,m.before);undone.Push(history.Pop());
    }
    void Redo(){
        Cancel();if(undone.Count==0)return;var m=undone.Peek();
        Replace(m.index,m.before,m.after);history.Push(undone.Pop());
    }
    void SetSource(string path){sourcePath=path;Text="MoleculeStudio · 画笔工作区 · "+Path.GetFileName(path);}
    void Save(){
        bool brush=string.Equals(Path.GetExtension(sourcePath),".msbrush",StringComparison.OrdinalIgnoreCase);
        using(var d=new SaveFileDialog{Filter="可编辑 CDXML|*.cdxml|画稿 (*.msbrush)|*.msbrush",DefaultExt=brush?"msbrush":"cdxml",
            FilterIndex=brush?2:1,FileName=Path.GetFileNameWithoutExtension(sourcePath)}){
            if(d.ShowDialog(this)!=DialogResult.OK)return;
            if(Engine.IsDocument(d.FileName))Engine.VectorInDocument(d.FileName,painting,template,brushIndex,image);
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
        hint.Text="  正在读取笔画数据…";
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
            if(!IsDisposed)BeginInvoke((Action)(()=>hint.Text="  正在还原 "+p.marks.Count+" 笔…"));
            return Tuple.Create(p,Engine.Render(p));
        });
        if(IsDisposed){loaded.Item2.Dispose();return;}
        image.Dispose();image=loaded.Item2;painting=loaded.Item1;
        template=doc;brushIndex=index;undone.Clear();history.Clear();bounds.Clear();
        bounds.AddRange(painting.marks.Select(Engine.Bounds));zoom=1;offsetX=offsetY=0;
        dirty=false;SetSource(path);
        }catch(Exception ex){
            if(!IsDisposed)MessageBox.Show(this,ex.Message,"打开画稿失败",MessageBoxButtons.OK,MessageBoxIcon.Error);
        }finally{
            if(!IsDisposed){
                UseWaitCursor=false;
                foreach(Control control in Controls)control.Enabled=true;
                if(painting.marks.Count>0)PickMode();else Mode(lasso);
                loading=false;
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
