"""Local raster tracing shared by desktop and MCP. No network access."""
from pathlib import Path
import sys, json, re, os, tempfile
import xml.etree.ElementTree as ET
ROOT=Path(__file__).resolve().parent
sys.path[:0]=[str(ROOT),str(ROOT/'trace_runtime')]
from ai_vector import knots

def trace(image, mode='color', detail='normal', gap=1):
    import cv2, numpy as np, vtracer
    from PIL import Image, ImageOps
    if mode not in ('color','mono') or detail not in ('low','normal','high') or type(gap)!=int or not 0<=gap<=3:
        raise ValueError('Invalid tracing options')
    file=Path(image)
    if not file.is_file() or file.stat().st_size>32*1024*1024:raise ValueError('图片不存在或超过 32 MiB')
    level=['low','normal','high'].index(detail)
    with Image.open(file) as src:
        if src.format not in ('PNG','JPEG','BMP','WEBP') or src.width*src.height>24000000:raise ValueError('图片格式或尺寸不支持')
        im=ImageOps.exif_transpose(src).convert('RGBA')
    edge=[800,1280,1600][level]
    im.thumbnail((edge,edge),Image.Resampling.LANCZOS)
    im=Image.alpha_composite(Image.new('RGBA',im.size,'white'),im)
    rgb=np.array(im.convert('RGB'))
    gray=cv2.cvtColor(rgb,cv2.COLOR_RGB2GRAY)
    mask=(gray<(110 if mode=='mono' else 58)).astype(np.uint8)
    if gap:
        kernel=cv2.getStructuringElement(cv2.MORPH_ELLIPSE,(2*gap+1,2*gap+1))
        closed=cv2.morphologyEx(mask,cv2.MORPH_CLOSE,kernel)
        repair=(closed>mask)
        rgb[repair]=cv2.erode(rgb,kernel)[repair]
        mask=closed
    if mode=='mono':rgb[:]=np.where(mask[:,:,None],0,255)
    else:
        rgb=cv2.bilateralFilter(rgb,5,28,2)
        rgb[np.min(rgb,axis=2)>247]=255
    w,h=im.size;scale=480/max(w,h)
    cfg=vtracer.Config(optimize=0,filter_speckle=[5,4,2][level],color_precision=[4,5,6][level],
                       layer_difference=[32,22,15][level],simplify=[1.2,.75,.45][level])
    svg=cfg.convert_pixels(cv2.cvtColor(rgb,cv2.COLOR_RGB2RGBA).tobytes(),w,h)
    paths=[];total=0
    for el in ET.fromstring(svg):
        if not el.tag.endswith('path'):continue
        if el.get('transform'):raise ValueError('Unexpected SVG transformation')
        ink=int(el.attrib['fill'][1:],16)
        pts=[]
        for sub in re.findall('M[^M]*',el.attrib['d']):
            xy,controls,z=knots(sub,20000)
            if len(xy)<3:continue
            ring=[(x*scale,y*scale,int(j in controls)) for j,(x,y) in enumerate(xy)]
            if ring[-1]!=ring[0]:ring.append(ring[0])
            if pts:pts.extend(ring+[pts[0]])
            else:pts=ring
        if not pts:continue
        total+=len(pts)
        if total>200000 or len(paths)>=5000:raise ValueError('图片过于复杂，请降低细节或缩小图片')
        paths.append((ink,pts))
    if not paths:raise ValueError('未找到可绘制的轮廓')
    return paths,w*scale,h*scale

def cdxml(paths,w,h):
    root=ET.Element('CDXML',BondLength='14.4',LineWidth='0.6')
    table=ET.SubElement(root,'colortable')
    colors={}
    for ink in [0xffffff,0]+[ink for ink,_ in paths]:
        if ink in colors:continue
        colors[ink]=str(len(colors)+2)
        ET.SubElement(table,'color',**{k:str(((ink>>s)&255)/255) for k,s in zip('rgb',[16,8,0])})
    page=ET.SubElement(root,'page',id='1',BoundingBox='0 0 595 842',WidthPages='1',HeightPages='1')
    def pair(p):return f'{p[0]+36:.4f} {p[1]+36:.4f}'
    for i,(ink,pts) in enumerate(paths):
        handles=[]
        for j,p in enumerate(pts):
            if p[2]:continue
            for k in [j-1,j,j+1]:
                q=pts[k] if 0<=k<len(pts) and pts[k][2] else p
                handles.append(pair(((p[0]+2*q[0])/3,(p[1]+2*q[1])/3)))
        ET.SubElement(page,'curve',id=str(i+2),Z=str(i+1),CurveType='129',Closed='yes',FillType='Solid',
            color=colors[ink],FillColor=colors[ink],LineWidth='0.06',CurvePoints=' '.join(handles),
            MoleculeStudioPath=' '.join(map(pair,pts)),MoleculeStudioPathKinds=''.join(str(p[2]) for p in pts),
            MoleculeStudioFill=str(ink*256+255))
    return ET.tostring(root,encoding='utf-8',xml_declaration=True)

def mcp(args):
    image,output=Path(args['image']),Path(args['output'])
    if not image.is_absolute() or not output.is_absolute() or output.suffix.lower()!='.cdxml' or output.exists():
        raise ValueError('Supply absolute image and new .cdxml output paths')
    paths,w,h=trace(image,args.get('mode','color'),args.get('detail','normal'),args.get('gap',1))
    data=cdxml(paths,w,h)
    with tempfile.NamedTemporaryFile(dir=output.parent,delete=False) as tmp:
        temp=Path(tmp.name)
        tmp.write(data)
    try:os.link(temp,output)
    finally:temp.unlink()
    return dict(output=str(output),paths=len(paths),nodes=sum(len(p) for _,p in paths),width=w,height=h)

if __name__=='__main__':
    if sys.argv[1]=='--mcp':
        print(json.dumps(mcp(json.load(sys.stdin))))
    else:
        out=Path(sys.argv[2])
        try:
            mode,file=Path(sys.argv[1]).read_text(encoding='utf8').split('\n',1)
            paths,w,h=trace(file,mode)
            with out.open('w',encoding='utf8') as f:
                print(len(paths),w,h,file=f)
                for ink,pts in paths:
                    print(ink*256+255,len(pts),file=f)
                    for x,y,k in pts:print(f'{x:.4f} {y:.4f} {k}',file=f)
        except Exception as e:
            out.write_text(str(e),encoding='utf8');sys.exit(2)
