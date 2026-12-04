"""Export the desktop renderer's page geometry in document points."""
import base64
import os
from pathlib import Path
import subprocess
import tempfile
import zlib
import xml.etree.ElementTree as ET


def document_info(root):
    page = root.find('page')
    def box(node):
        raw = node.get('BoundingBox') if node is not None else None
        return [float(value) for value in raw.split()] if raw else None
    bounds, sheet = box(root), box(page)
    info = {'coordinate_system': 'cdxml-page-pt', 'bounds': bounds, 'page_bounds': sheet}
    if sheet:
        info['canvas_mm'] = [(sheet[i+2]-sheet[i])*25.4/72 for i in range(2)]
    if page is not None:
        info['page_settings'] = dict(page.attrib)
    if bounds and sheet and any(bounds[i] < sheet[i]-.01 or bounds[i+2] > sheet[i+2]+.01 for i in range(2)):
        info['warnings'] = ['Content extends beyond the page. Resize the page or move the objects before export.']
    return info


def publish(path, data, overwrite):
    path = Path(path)
    if not path.is_absolute():
        raise ValueError('Use an absolute export path')
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as stream:
        temporary = Path(stream.name)
    try:
        temporary.write_bytes(data)
        if overwrite:
            os.replace(temporary, path)
        else:
            os.link(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)


def geometry(file):
    with file.open(encoding='utf8') as stream:
        width, height = map(float, next(stream).split())
        paths = []
        for line in stream:
            tokens = iter(line.split())
            rgba, mode = int(next(tokens)), next(tokens)
            loops = []
            for count in tokens:
                points = [(float(next(tokens)), float(next(tokens))) for _ in range(int(count))]
                if len(points) < 3:
                    continue
                if mode == 'mesh':
                    a,b,c = points
                    if (b[0]-a[0])*(c[1]-a[1]) < (b[1]-a[1])*(c[0]-a[0]):
                        points.reverse()
                loops.append(points)
            if loops:
                paths.append((rgba, mode, loops))
    return width, height, paths


def svg(width, height, paths):
    root = ET.Element('svg', xmlns='http://www.w3.org/2000/svg', width=f'{width:g}pt',
                      height=f'{height:g}pt', viewBox=f'0 0 {width} {height}')
    ET.SubElement(root, 'rect', width='100%', height='100%', fill='white')
    for rgba, mode, loops in paths:
        d = ' '.join('M'+' L'.join(f'{x:.5f} {y:.5f}' for x,y in loop)+' Z' for loop in loops)
        ET.SubElement(root, 'path', d=d, fill=f'#{rgba>>8:06x}', **{
            'fill-opacity': str((rgba & 255)/255), 'fill-rule': 'evenodd' if mode=='contours' else 'nonzero'})
    return ET.tostring(root, encoding='utf-8', xml_declaration=True)


def pdf(width, height, paths):
    commands = []
    alphas = sorted({rgba & 255 for rgba,_,_ in paths})
    for rgba, mode, loops in paths:
        rgb = ' '.join(f'{((rgba>>shift)&255)/255:.6f}' for shift in (24,16,8))
        commands.append(f'/A{rgba & 255} gs {rgb} rg')
        for loop in loops:
            commands.extend(f'{x:.5f} {height-y:.5f} '+('l' if i else 'm') for i,(x,y) in enumerate(loop))
            commands.append('h')
        commands.append('f*' if mode=='contours' else 'f')
    stream = zlib.compress(('\n'.join(commands)+'\n').encode())
    states = ' '.join(f'/A{a} << /Type /ExtGState /ca {a/255:.6f} >>' for a in alphas)
    objects = [b'<< /Type /Catalog /Pages 2 0 R >>', b'<< /Type /Pages /Count 1 /Kids [3 0 R] >>',
               (f'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {width:.6f} {height:.6f}] '
                f'/Resources << /ExtGState << {states} >> >> /Contents 4 0 R >>').encode(),
               f'<< /Filter /FlateDecode /Length {len(stream)} >>\nstream\n'.encode()+stream+b'\nendstream']
    out = bytearray(b'%PDF-1.4\n')
    offsets = [0]
    for index, obj in enumerate(objects, 1):
        offsets.append(len(out))
        out.extend(f'{index} 0 obj\n'.encode()+obj+b'\nendobj\n')
    start = len(out)
    out.extend(b'xref\n0 5\n0000000000 65535 f \n')
    for offset in offsets[1:]:
        out.extend(f'{offset:010d} 00000 n \n'.encode())
    out.extend(f'trailer\n<< /Size 5 /Root 1 0 R >>\nstartxref\n{start}\n%%EOF\n'.encode())
    return bytes(out)


def export(exe, source, args):
    output = args.get('path')
    fmt = Path(output).suffix.lower()[1:] if output else 'png'
    if fmt not in ('svg','pdf','png'):
        raise ValueError('Export path must end in .png, .svg or .pdf')
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)/('preview.png' if fmt=='png' else 'geometry.txt')
        if fmt=='png':
            width,height,dpi=(args.get(k) for k in ('width','height','dpi'))
            if dpi is not None and (width is not None or height is not None or
                                    isinstance(dpi,bool) or not isinstance(dpi,(int,float)) or not 1<=dpi<=1200):
                raise ValueError('Use either dpi (1–1200) or pixel dimensions')
            if any(type(n)!=int or not 1<=n<=16384 for n in (width,height) if n is not None):
                raise ValueError('PNG width and height must be integers from 1 to 16384')
            if width is None and height is None and dpi is None: width=1200
            cmd=['--ai-page-png',str(source),str(path),str(width or 0),str(height or 0),str(dpi or 0)]
        else:
            if any(k in args for k in ('width','height','dpi')):
                raise ValueError('Pixel dimensions and dpi apply to PNG')
            cmd=['--ai-page-geometry',str(source),str(path)]
        proc = subprocess.run([str(exe),*cmd],cwd=exe.parent,stdin=subprocess.DEVNULL,capture_output=True,timeout=120)
        if proc.returncode or not path.is_file():
            raise ValueError(proc.stderr.decode('utf8','replace') or 'Page export failed')
        info={'format':fmt}
        if fmt=='png':
            from PIL import Image
            with Image.open(path) as image:
                info.update(width=image.width,height=image.height)
                if image.info.get('dpi'): info['dpi']=image.info['dpi'][0]
            data=path.read_bytes()
        else:
            w,h,paths=geometry(path)
            info['page_size_pt']=[w,h]
            data=svg(w,h,paths) if fmt=='svg' else pdf(w,h,paths)
    if output:
        publish(output,data,args.get('overwrite',False))
        info['path']=str(Path(output).resolve())
    else:
        info.update(mime='image/png',url='data:image/png;base64,'+base64.b64encode(data).decode())
    return info
