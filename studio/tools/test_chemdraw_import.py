"""Regression checks for the desktop import path. Pass the built EXE as argv[1]."""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def field(tag, data):
    return struct.pack('<HH', tag, len(data)) + data


def obj(tag, ident, children):
    return struct.pack('<HI', tag, ident) + children + bytes(2)


def test(exe):
    def render(name, data, valid=True):
        path = tmp/name
        path.write_bytes(data)
        png = path.with_suffix('.png')
        result = subprocess.run([exe, '--render-cdxml', path, png],
                                capture_output=True, timeout=30)
        assert path.read_bytes() == data
        assert (result.returncode == 0) == valid, (name, result.stderr)
        if valid:
            raw = png.read_bytes()
            assert raw.startswith(b'\x89PNG\r\n\x1a\n')
            return struct.unpack_from('>II', raw, 16)

    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        # The anonymous captions occur before an existing low ID.
        content = (b'<CDXML><page id="3"><t id="0" p="10 40"><s>A</s></t>'
                   b'<t id="0" p="80 40"><s>B</s></t>'
                   b'<annotation id="0" Keyword="Test" Content="OK"/>'
                   b'<fragment id="2"><n id="1" p="20 20"/><n id="5" p="80 20"/>'
                   b'<b id="6" B="1" E="5"/></fragment></page></CDXML>')
        baseline = content.replace(b'id="0"', b'id="7"', 1).replace(
            b'id="0"', b'id="8"', 1).replace(b'id="0"', b'id="9"')
        assert render('normal.cdxml', baseline) == render('anonymous.cdxml', content)
        render('bad-endpoint.cdxml', content.replace(b'B="1"', b'B="0"'), False)
        def picture(name, objects):
            render(name+'.cdxml', b'<CDXML><page id="1">'+objects+b'</page></CDXML>')
            return (tmp/(name+'.png')).read_bytes()
        line = (b'<arrow id="12" Tail3D="25 10 0" Head3D="25 70 0" '
                b'LineWidth="0.85" BoundingBox="23.8 10 26.2 70"/>')
        wave = line.replace(b'LineWidth', b'LineType="Wavy" LineWidth')
        assert picture('line',line) != picture('wave',wave)
        old = (b'<graphic id="8" GraphicType="Arc" SupersededBy="12" '
               b'BoundingBox="100 80 30 70" AngularSize="90" ArrowType="FullHead"/>')
        assert picture('legacy',old+line) == picture('modern',line)
        square = b'<graphic id="7" GraphicType="Rectangle" BoundingBox="10 10 20 20"/>'
        assert picture('square',square) != picture('shadow',square.replace(
            b'BoundingBox',b'RectangleType="Shadow" ShadowSize="400" BoundingBox'))
        # A one-level difference must behave like a widely separated pair,
        # in both directions. A generic "always place circles on top" fails.
        def sphere(z):
            objects = (b'<fragment id="2"><n id="3" p="10 30"/><n id="4" p="50 30"/>'
                       b'<b id="5" B="3" E="4" Z="20" LineWidth="2"/></fragment>'
                       b'<graphic id="6" GraphicType="Oval" OvalType="Circle Shaded" '
                       b'BoundingBox="60 30 50 30" Center3D="50 30 0" '
                       b'MajorAxisEnd3D="60 30 0" MinorAxisEnd3D="50 40 0" '
                       b'Z="%d"/>' % z)
            return picture('sphere-'+str(z), objects)
        assert sphere(21) == sphere(40)
        assert sphere(19) == sphere(1)
        assert sphere(19) != sphere(21)
        # A native CDX arrow is accompanied by a backward-compatible line.
        # Its width differs here to make an accidental second shaft visible.
        header=b'VjCD0100\4\3\2\1'+bytes(10)
        def coords(*values):
            return struct.pack('<'+'i'*len(values),*(round(x*65536) for x in values))
        modern=obj(0x8021,12,field(0x207,coords(25,70,0))+field(0x208,coords(25,10,0))
                   +field(0x204,coords(10,23.8,70,26.2))+field(0xa01,struct.pack('<H',4))
                   +field(0x807,coords(.85)))
        def cdx_picture(name,objects):
            render(name+'.cdx',header+obj(0x8000,0,obj(0x8001,1,objects))+bytes(2))
            return (tmp/(name+'.png')).read_bytes()
        reference=cdx_picture('only-modern',modern)
        for prop in (0x12,0x13):
            fallback=obj(0x8007,8,field(prop,struct.pack('<I',12))
                         +field(0xa00,struct.pack('<H',1))+field(0x204,coords(70,25,10,25))
                         +field(0x807,coords(3)))
            assert cdx_picture('paired-'+str(prop),fallback+modern)==reference,hex(prop)
        # 400 twips equals 20 points. Interpreting it as 400 pt creates a tall strip.
        text = obj(0x8006, 0, field(0x200, struct.pack('<ii', 30<<16, 10<<16))
                   + field(0x702, struct.pack('<H', 400))
                   + field(0x700, b'\0\0AAA\rBBB\rCCC\rDDD'))
        binary = b'VjCD0100\4\3\2\1'+bytes(10)+obj(0x8000,0,obj(0x8001,1,text))+bytes(2)
        w,h = render('fixed-height.cdx',binary)
        assert h < w*8, (w,h)
        render('truncated.cdx', binary[:34], False)
        print('PASS: anonymous IDs, bond references, wavy lines, shadows, paired CDX/CDXML arrows, fixed line height and truncation')


if __name__ == '__main__':
    test(Path(sys.argv[1]).resolve())
