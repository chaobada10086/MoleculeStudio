using System;
using System.IO;
using System.IO.Compression;
using System.Text;
using System.Xml;
using System.Linq;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Web.Script.Serialization;
using System.Xml.Linq;

namespace MoleculeBrush {
public class Settings {
    public double size=24, opacity=1, flow=.7, hardness=.8, spacing=.18, angle=0,
        roundness=1, angleJitter=0, dynamics=0, scatter=0, transfer=0, texture=0;
    public string grain="paper", shape="round", color="#29496B", end="#EFC974";
    public bool gradient=false, follow=false;
    public Settings Copy(){return (Settings)MemberwiseClone();}
    public void Validate(){
        foreach(var field in typeof(Settings).GetFields().Where(f=>f.FieldType==typeof(double))){
            double value=(double)field.GetValue(this);
            double min=field.Name=="size"?1:field.Name=="angle"?-180:field.Name=="spacing"?.04:field.Name=="roundness"?.08:0;
            double max=field.Name=="size"?256:field.Name=="angle"?180:field.Name=="spacing"?2:1;
            if(double.IsNaN(value)||value<min||value>max)throw new ArgumentException(field.Name+" 超出范围");
        }
        if(!new[]{"paper","canvas","bristle"}.Contains(grain))throw new ArgumentException("grain");
        if(!new[]{"round","flat","square"}.Contains(shape))throw new ArgumentException("shape");
        foreach(string hex in new[]{color,end})if(!System.Text.RegularExpressions.Regex.IsMatch(hex??"","^#[0-9a-fA-F]{6}$"))throw new ArgumentException("颜色需要 #RRGGBB");
    }
}
public class Mark {
    public string mode="stroke"; public int seed=1; public Settings brush=new Settings();
    public List<double[]> points=new List<double[]>(); public double[] axis;
}
public class Painting {
    public int width=900,height=650; public string background="transparent";
    public List<Mark> marks=new List<Mark>();
    public void Validate(){
        if(width<1||height<1||width>4096||height>4096||width*(long)height>12000000)throw new ArgumentException("画布尺寸超出范围");
        if(background!="transparent")ColorTranslator.FromHtml(background);
        if(marks==null||marks.Count>60000)throw new ArgumentException("笔画数超出范围");
    }
}
public static class Engine {
    internal static string VectorHost { get; set; }
    public static readonly JavaScriptSerializer Json=new JavaScriptSerializer{MaxJsonLength=64000000};
    public static Color Mix(Color a, Color b,double t){return Color.FromArgb((int)(a.R+(b.R-a.R)*t),(int)(a.G+(b.G-a.G)*t),(int)(a.B+(b.B-a.B)*t));}
    public static Bitmap Blank(Painting p){
        p.Validate();var img=new Bitmap(p.width,p.height,PixelFormat.Format32bppArgb);
        if(p.background!="transparent")using(var g=Graphics.FromImage(img))g.Clear(ColorTranslator.FromHtml(p.background));
        return img;
    }
    public static Bitmap Render(Painting p){var image=Blank(p);try{foreach(var mark in p.marks)Apply(image,mark);return image;}catch{image.Dispose();throw;}}
    static bool Valid(double[] p){return p!=null&&p.Length>=2&&p.All(v=>!double.IsNaN(v)&&Math.Abs(v)<=16384);}
    // Copy straight-alpha pixels verbatim. A GDI+ SourceCopy round-trip can
    // change semi-transparent edge pixels even when a brush is unchanged.
    public static void CopyPixels(Bitmap src,Bitmap dst,Rectangle area){
        area.Intersect(new Rectangle(0,0,src.Width,src.Height));
        if(area.Width<=0||area.Height<=0)return;
        var a=src.LockBits(area,ImageLockMode.ReadOnly,PixelFormat.Format32bppArgb);
        try{
            var b=dst.LockBits(area,ImageLockMode.WriteOnly,PixelFormat.Format32bppArgb);
            try{
                byte[] row=new byte[area.Width*4];
                for(int y=0;y<area.Height;y++){
                    Marshal.Copy(IntPtr.Add(a.Scan0,a.Stride*y),row,0,row.Length);
                    Marshal.Copy(row,0,IntPtr.Add(b.Scan0,b.Stride*y),row.Length);
                }
            }finally{dst.UnlockBits(b);}
        }finally{src.UnlockBits(a);}
    }
    public static Rectangle Bounds(Mark mark){
        var pts=mark.points;
        int pad=mark.mode=="gradient"?2:(int)Math.Ceiling(mark.brush.size*(1+mark.brush.scatter))+3;
        return Rectangle.FromLTRB((int)Math.Floor(pts.Min(p=>p[0]))-pad,(int)Math.Floor(pts.Min(p=>p[1]))-pad,
            (int)Math.Ceiling(pts.Max(p=>p[0]))+pad+1,(int)Math.Ceiling(pts.Max(p=>p[1]))+pad+1);
    }
    public static void Apply(Bitmap canvas,Mark mark,Rectangle? clip=null){
        var b=mark.brush;b.Validate();var pts=mark.points;
        if(pts==null||pts.Count==0||pts.Count>50000||!pts.All(Valid))throw new ArgumentException("无效的笔画坐标");
        Color start=ColorTranslator.FromHtml(b.color),end=ColorTranslator.FromHtml(b.end);
        if(mark.mode=="gradient"){
            if(pts.Count<3||!Valid(mark.axis)||mark.axis.Length!=4)throw new ArgumentException("渐变需要闭合区域与方向");
            var a=new PointF((float)mark.axis[0],(float)mark.axis[1]);var z=new PointF((float)mark.axis[2],(float)mark.axis[3]);
            if(a==z)z.X+=1;
            using(var path=new GraphicsPath())using(var g=Graphics.FromImage(canvas)){
                path.AddPolygon(pts.Select(p=>new PointF((float)p[0],(float)p[1])).ToArray());
                // Extend endpoints outside the polygon with constant end colours.
                var bounds=path.GetBounds();double dx=z.X-a.X,dy=z.Y-a.Y,len=dx*dx+dy*dy;
                var ts=(from x in new[]{bounds.Left,bounds.Right} from y in new[]{bounds.Top,bounds.Bottom} select ((x-a.X)*dx+(y-a.Y)*dy)/len).ToArray();
                double low=Math.Min(-.001,ts.Min()-1),high=Math.Max(1.001,ts.Max()+1);
                var left=new PointF((float)(a.X+low*dx),(float)(a.Y+low*dy));var right=new PointF((float)(a.X+high*dx),(float)(a.Y+high*dy));
                start=Color.FromArgb((int)(255*b.opacity),start);end=Color.FromArgb(start.A,end);
                using(var grad=new LinearGradientBrush(left,right,start,end)){
                    grad.InterpolationColors=new ColorBlend(4){Colors=new[]{start,start,end,end},Positions=new[]{0f,(float)(-low/(high-low)),(float)((1-low)/(high-low)),1f}};
                    if(clip.HasValue)g.SetClip(clip.Value);g.SmoothingMode=SmoothingMode.AntiAlias;g.FillPath(grad,path);
                }
            }return;
        }
        if(mark.mode!="stroke")throw new ArgumentException("未知笔画类型");
        var rect=Rectangle.Intersect(new Rectangle(0,0,canvas.Width,canvas.Height),Bounds(mark));
        // Preserve the original dab origin so clipping never changes
        // floating point rounding in pigment accumulation.
        var origin=rect.Location;
        if(clip.HasValue)rect=Rectangle.Intersect(rect,clip.Value);
        int ox=rect.X-origin.X,oy=rect.Y-origin.Y;
        if(rect.IsEmpty||rect.Width<1||rect.Height<1)return;
        int w=rect.Width,h=rect.Height;byte[] layer=new byte[w*h*4];var rng=new Random(mark.seed);
        double[] lengths=new double[pts.Count];for(int i=1;i<pts.Count;i++)lengths[i]=lengths[i-1]+Math.Sqrt(Math.Pow(pts[i][0]-pts[i-1][0],2)+Math.Pow(pts[i][1]-pts[i-1][1],2));
        double total=lengths.Last(),step=Math.Max(.65,b.size*b.spacing);
        if(total/step>1000000)throw new ArgumentException("笔画过长");
        int seg=1;
        for(double distance=0;;distance=Math.Min(total,distance+step)){
            while(seg<pts.Count-1&&lengths[seg]<distance)seg++;
            var p=pts[Math.Max(0,seg-1)];var q=pts[Math.Min(seg,pts.Count-1)];
            double t=pts.Count==1?0:(distance-lengths[seg-1])/Math.Max(.00001,lengths[seg]-lengths[seg-1]);
            double pressure=(p.Length>2?p[2]:1)*(1-t)+(q.Length>2?q[2]:1)*t;
            double radius=Math.Max(.5,b.size*.5*(1-b.dynamics+b.dynamics*Math.Max(.02,Math.Min(1,pressure))*(.5+.5*rng.NextDouble())));
            double cx=p[0]+(q[0]-p[0])*t-origin.X+(rng.NextDouble()*2-1)*b.scatter*b.size;
            double cy=p[1]+(q[1]-p[1])*t-origin.Y+(rng.NextDouble()*2-1)*b.scatter*b.size;
            double theta=b.angle*Math.PI/180+(b.angleJitter>0?(rng.NextDouble()*2-1)*Math.PI*b.angleJitter:0)+(b.follow?Math.Atan2(q[1]-p[1],q[0]-p[0]):0);
            double cs=Math.Cos(theta),sn=Math.Sin(theta),ry=Math.Max(.5,radius*b.roundness*(b.shape=="flat"?.32:1));
            double amount=b.flow*(1-b.transfer+b.transfer*rng.NextDouble()*Math.Max(0,Math.Min(1,pressure)));
            Color color=b.gradient?Mix(start,end,total==0?0:distance/total):start;
            double box=radius*1.42+1;
            for(int y=Math.Max(0,(int)(cy-box)-oy);y<h&&y+oy<=cy+box;y++)for(int x=Math.Max(0,(int)(cx-box)-ox);x<w&&x+ox<=cx+box;x++){
                double dx=x+ox+.5-cx,dy=y+oy+.5-cy,u=(cs*dx+sn*dy)/radius,v=(-sn*dx+cs*dy)/ry;
                double r=b.shape=="square"?Math.Max(Math.Abs(u),Math.Abs(v)):Math.Sqrt(u*u+v*v);
                double coverage=Math.Min(1,Math.Max(0,(1-r)*ry+.5))*Math.Min(1,Math.Max(0,(1-r)/Math.Max(.001,1-b.hardness)));
                if(coverage<=0)continue;
                int hash=unchecked((x+rect.X)*73856093^(y+rect.Y)*19349663^mark.seed);
                double grain=((hash^(hash>>13))&255)/255.0;
                if(b.grain=="canvas")grain=.4*grain+.6*((x+rect.X)%4==0||(y+rect.Y)%5==0?1:0);
                if(b.grain=="bristle")grain=.22*grain+.78*(.5+.5*Math.Cos(v*ry*2.2));
                double a=coverage*amount*(1-b.texture*grain);
                int j=(y*w+x)*4;double old=layer[j+3]/255.0*(1-a),alpha=a+old;if(alpha<.002)continue;
                layer[j]=(byte)((color.B*a+layer[j]*old)/alpha);layer[j+1]=(byte)((color.G*a+layer[j+1]*old)/alpha);layer[j+2]=(byte)((color.R*a+layer[j+2]*old)/alpha);layer[j+3]=(byte)Math.Round(255*alpha);
            }
            if(distance>=total)break;
        }
        for(int j=3;j<layer.Length;j+=4)layer[j]=(byte)Math.Round(layer[j]*b.opacity);
        using(var stamp=new Bitmap(w,h,PixelFormat.Format32bppArgb)){
            var data=stamp.LockBits(new Rectangle(0,0,w,h),ImageLockMode.WriteOnly,PixelFormat.Format32bppArgb);
            try{Marshal.Copy(layer,0,data.Scan0,layer.Length);}finally{stamp.UnlockBits(data);}
            using(var g=Graphics.FromImage(canvas))g.DrawImageUnscaled(stamp,rect.Location);
        }
    }
    [DllImport("gdi32.dll")]static extern uint GetEnhMetaFileBits(IntPtr h,uint size,byte[] bytes);
    [DllImport("gdi32.dll")]static extern bool DeleteEnhMetaFile(IntPtr h);
    const string DataKey="MoleculeStudioBrushV1";
    public static bool IsDocument(string path){return path.EndsWith(".cdxml",StringComparison.OrdinalIgnoreCase);}
    public static XDocument LoadXml(string path){
        var settings=new XmlReaderSettings{DtdProcessing=DtdProcessing.Parse,XmlResolver=null,MaxCharactersFromEntities=1024,MaxCharactersInDocument=200000000};
        using(var reader=XmlReader.Create(path,settings))return XDocument.Load(reader,LoadOptions.PreserveWhitespace);
    }
    public static XElement[] BrushObjects(XDocument doc){
        var embedded=doc.Descendants("embeddedobject").Where(e=>e.Attribute(DataKey)!=null);
        var pages=doc.Descendants("page").Where(page=>page.Elements().Any()&&page.Elements().All(e=>e.Name=="curve"||(e.Name=="group"&&(string)e.Attribute("Name")=="Brush stroke"))&&page.Descendants("curve").Any()&&page.Descendants("curve").All(e=>e.Attribute("MoleculeStudioPath")!=null&&((int?)e.Attribute("CurveType")&128)==128));
        return embedded.Concat(pages).ToArray();
    }
    public static Painting ReadBrush(XElement element){
        if(element.Name=="page"){
            var painting=new Painting{width=(int)Math.Round((double?)element.Attribute("Width")??900),height=(int)Math.Round((double?)element.Attribute("Height")??650)};
            foreach(var curve in element.Descendants("curve")){
                var coords=((string)curve.Attribute("MoleculeStudioPath")).Split((char[])null,StringSplitOptions.RemoveEmptyEntries);
                var m=new Mark{mode="gradient"};
                for(int i=0;i+1<coords.Length;i+=2)m.points.Add(new[]{XmlConvert.ToDouble(coords[i]),XmlConvert.ToDouble(coords[i+1])});
                if(m.points.Count<3)continue;
                uint ink=(uint?)curve.Attribute("MoleculeStudioFill")??255;
                uint end=(uint?)curve.Attribute("MoleculeStudioGradient")??ink;
                m.brush.color="#"+(ink>>8).ToString("X6");m.brush.end="#"+(end>>8).ToString("X6");m.brush.opacity=(ink&255)/255.0;
                double left=m.points.Min(p=>p[0]),right=m.points.Max(p=>p[0]);
                m.axis=new[]{left,0,Math.Max(left+0.01,right),0};painting.marks.Add(m);
            }return painting;
        }
        byte[] data=Convert.FromBase64String((string)element.Attribute(DataKey));
        using(var source=new MemoryStream(data))
        using(var gzip=new GZipStream(source,CompressionMode.Decompress))
        using(var raw=new MemoryStream()){
            byte[] block=new byte[32768];int n;
            while((n=gzip.Read(block,0,block.Length))>0){
                if(raw.Length+n>64000000)throw new InvalidDataException("画笔数据超过可读取范围");
                raw.Write(block,0,n);
            }
            return Json.Deserialize<Painting>(Encoding.UTF8.GetString(raw.ToArray()));
        }
    }
    static string Pack(Painting painting){
        var bytes=Encoding.UTF8.GetBytes(Json.Serialize(painting));
        if(bytes.Length>64000000)throw new InvalidDataException("画笔数据超过可保存范围");
        using(var raw=new MemoryStream()){
            using(var zip=new GZipStream(raw,CompressionMode.Compress,true))zip.Write(bytes,0,bytes.Length);
            return Convert.ToBase64String(raw.ToArray());
        }
    }
    public static XElement Attributes(string name,Settings brush){
        brush.Validate();var element=new XElement(name);
        foreach(var field in typeof(Settings).GetFields())element.SetAttributeValue(field.Name,field.GetValue(brush));
        return element;
    }
    public static void VectorDocument(string path,Painting painting){
        painting.Validate();
        var root=new XElement("painting",new XAttribute("width",painting.width),new XAttribute("height",painting.height),new XAttribute("background",painting.background));
        foreach(var m in painting.marks){
            if(m.points==null||m.points.Count==0||!m.points.All(Valid))throw new InvalidDataException("笔画坐标无效");
            var elem=Attributes("mark",m.brush);elem.SetAttributeValue("region",m.mode=="gradient");elem.SetAttributeValue("seed",m.seed);
            elem.Value=string.Join(" ",m.points.Select(p=>XmlConvert.ToString(p[0])+" "+XmlConvert.ToString(p[1])));root.Add(elem);
        }
        var dir=AppDomain.CurrentDomain.BaseDirectory;
        string exe=VectorHost;if(!File.Exists(exe))exe=Path.Combine(dir,"MoleculeStudio-BrushPresets.exe");if(!File.Exists(exe))exe=Path.Combine(dir,"MoleculeStudio-PageBrush.exe");if(!File.Exists(exe))exe=Path.Combine(dir,"MoleculeStudio.exe");
        string plan=Path.GetTempFileName(),stage=path+"."+Guid.NewGuid().ToString("N")+".tmp";
        try{
            root.Save(plan,SaveOptions.DisableFormatting);
            var info=new System.Diagnostics.ProcessStartInfo(exe,"--brush-vector "+Quote(plan)+" "+Quote(stage)){UseShellExecute=false,CreateNoWindow=true};
            using(var proc=System.Diagnostics.Process.Start(info)){proc.WaitForExit();if(proc.ExitCode!=0||!File.Exists(stage))throw new IOException("无法生成独立矢量笔画");}
            if(File.Exists(path))File.Replace(stage,path,null);else File.Move(stage,path);
        }finally{File.Delete(plan);if(File.Exists(stage))File.Delete(stage);}
    }
    // Replace just the chosen painting, preserving page contents, object IDs and presentation order.
    public static void VectorInDocument(string path,Painting painting,XDocument template,int index,Bitmap preview=null){
        painting.Validate();
        // Large textured strokes expand to thousands of outline coordinates each.
        // Keep a single display object and the original, lossless brush program.
        if(painting.marks.Count>=2000 || painting.marks.Sum(m=>(long)m.points.Count)>=50000 ||
           (template!=null && BrushObjects(template)[index].Name=="embeddedobject")){
            if(preview!=null)Document(preview,path,painting,template,index);
            else using(var rendered=Render(painting))Document(rendered,path,painting,template,index);
            return;
        }
        if(template==null){VectorDocument(path,painting);return;}
        var doc=new XDocument(template);var target=BrushObjects(doc)[index];
        string part=Path.GetTempFileName();
        try{
            VectorDocument(part,painting);var fragment=LoadXml(part);
            var table=doc.Root.Element("colortable");
            if(table==null){table=new XElement("colortable",new XElement("color",new XAttribute("r",1),new XAttribute("g",1),new XAttribute("b",1)),new XElement("color",new XAttribute("r",0),new XAttribute("g",0),new XAttribute("b",0)));doc.Root.AddFirst(table);}
            int offset=table.Elements("color").Count();
            table.Add(fragment.Root.Element("colortable").Elements().Select(e=>new XElement(e)));
            int id=0;foreach(var attr in doc.Descendants().Attributes("id")){int key;if(int.TryParse(attr.Value,out key))id=Math.Max(id,key);}
            var objects=fragment.Root.Element("page").Elements().Select(e=>new XElement(e)).ToList();
            foreach(var group in objects.Where(e=>e.Name=="group"))group.SetAttributeValue("id",checked(++id));
            var curves=objects.SelectMany(e=>e.DescendantsAndSelf("curve"));
            bool page=target.Name=="page";
            double x0=0,y0=0,ux=1,uy=0,vx=0,vy=1;
            if(!page){
                var corners=(string)target.Attribute("MoleculeStudioImageCorners");
                var coords=(corners??(string)target.Attribute("BoundingBox")).Split((char[])null,StringSplitOptions.RemoveEmptyEntries).Select(XmlConvert.ToDouble).ToArray();
                x0=coords[0];y0=coords[1];
                if(corners!=null&&coords.Length==8){ux=(coords[2]-x0)/painting.width;uy=(coords[3]-y0)/painting.width;vx=(coords[6]-x0)/painting.height;vy=(coords[7]-y0)/painting.height;}
                else{ux=(coords[2]-x0)/painting.width;vy=(coords[3]-y0)/painting.height;}
            }
            foreach(var curve in curves){
                curve.SetAttributeValue("id",checked(++id));
                foreach(var key in new[]{"color","FillColor"})curve.SetAttributeValue(key,(int)curve.Attribute(key)+offset);
                if(!page)foreach(var key in new[]{"MoleculeStudioPath","CurvePoints"}){
                    var arr=curve.Attribute(key).Value.Split((char[])null,StringSplitOptions.RemoveEmptyEntries).Select(XmlConvert.ToDouble).ToArray();
                    for(int i=0;i<arr.Length;i+=2){double x=arr[i],y=arr[i+1];arr[i]=x0+x*ux+y*vx;arr[i+1]=y0+x*uy+y*vy;}
                    curve.SetAttributeValue(key,string.Join(" ",arr.Select(XmlConvert.ToString)));
                }
            }
            if(page){target.Elements().Remove();target.Add(objects);}else target.ReplaceWith(objects);
            Store.Write(path,doc.ToString(SaveOptions.DisableFormatting));
        }finally{File.Delete(part);}
    }
    static string Quote(string path){return "\""+path+"\"";}
    public static void Document(Bitmap image,string path,Painting painting,XDocument template=null,int index=0){
        using(var stream=new MemoryStream())using(var refG=Graphics.FromImage(image)){
            IntPtr dc=refG.GetHdc();Metafile emf;
            try{emf=new Metafile(stream,dc,EmfType.EmfPlusDual);}finally{refG.ReleaseHdc(dc);}
            using(emf){using(var g=Graphics.FromImage(emf))g.DrawImage(image,new Rectangle(0,0,image.Width,image.Height),0,0,image.Width,image.Height,GraphicsUnit.Pixel);
                IntPtr h=emf.GetHenhmetafile();try{uint len=GetEnhMetaFileBits(h,0,null);byte[] buf=new byte[len];if(len==0||GetEnhMetaFileBits(h,len,buf)!=len)throw new IOException("无法创建图片对象");
                    string bounds="0 0 "+image.Width+" "+image.Height;
                    var doc=template==null?new XDocument(new XElement("CDXML",new XElement("page",new XAttribute("BoundingBox",bounds),
                        new XAttribute("Width",image.Width),new XAttribute("Height",image.Height),
                        new XElement("embeddedobject",new XAttribute("id",1),new XAttribute("BoundingBox",bounds))))):new XDocument(template);
                    var obj=template==null?doc.Descendants("embeddedobject").First():BrushObjects(doc)[index];
                    if(obj.Name=="page"){
                        var page=obj;
                        int last=doc.Descendants().Attributes("id").Select(a=>{int key;return int.TryParse(a.Value,out key)?key:0;}).DefaultIfEmpty().Max();
                        obj=new XElement("embeddedobject",new XAttribute("id",checked(last+1)),new XAttribute("BoundingBox",bounds));
                        page.ReplaceNodes(obj);
                    }
                    obj.SetAttributeValue("MoleculeStudioRaster","yes");
                    obj.SetAttributeValue("EnhancedMetafile",BitConverter.ToString(buf).Replace("-",""));
                    obj.SetAttributeValue("CompressedEnhancedMetafile",null);
                    obj.SetAttributeValue(DataKey,Pack(painting));
                    string tmp=path+"."+Guid.NewGuid().ToString("N")+".tmp";
                    try{doc.Save(tmp,SaveOptions.DisableFormatting);if(File.Exists(path))File.Replace(tmp,path,null);else File.Move(tmp,path);}
                    finally{if(File.Exists(tmp))File.Delete(tmp);}
                }finally{DeleteEnhMetaFile(h);}
            }
        }
    }
}
}
