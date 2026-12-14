"""Offline end-to-end regression on clean RDKit drawings with known topology."""
import sys,time
from pathlib import Path
import xml.etree.ElementTree as ET
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from rdkit import Chem
from rdkit.Chem import rdCoordGen
from rdkit.Chem.Draw import rdMolDraw2D
from ocsr_service import dispatch

def test_stroke_recovery():
    import numpy as np
    import cv2
    from ocsr_geometry import letters, bridge_hashes, join_contours, drawn_alkenes
    mask=np.zeros((180,260),np.uint8)
    for k in range(1,10):
        mask[70-k:71+k,40+10*k:44+10*k]=1
    assert not letters(mask,100)[1].any()
    pos=np.array([[40,70],[140,70],[5,5],[5,135]],float)
    for bars,expected in ((mask,True),(np.zeros_like(mask),False)):
        edges={(0,2):1,(0,3):1}
        stereo={}
        bridge_hashes(list(pos),['C','N','C','C'],edges,bars,100,stereo)
        assert ((0,1) in edges)==expected
        if expected:assert stereo[0,1]==(0,6)
    lines=np.array([[[10,60],[52,60]],[[68,60],[110,60]],[[60,10],[60,110]]],float)
    for count in (2,3):
        trial=lines[:count].copy()
        _,lens=join_contours(trial,np.linalg.norm(trial[:,1]-trial[:,0],axis=1),100)
        assert len(lens)==2 and (max(lens)>90)==(count==3)
    nodes=[('C',30,20),('C',70,90),('C',150,90),('C',190,160)]
    edges=[(0,1,1),(1,2,2),(2,3,1)]
    for crossed in (False,True):
        mask.fill(0)
        for a,b in [(0,1),(2,3)]:
            cv2.line(mask,nodes[a][1:],nodes[b][1:],1,2)
        for dy in (-6,6):
            cv2.line(mask,(70,90+dy),(150,90-dy if crossed else 90+dy),1,2)
        assert ((1,2) in drawn_alkenes(nodes,edges,mask,80)) != crossed


def test_large_drawing_details():
    import numpy as np
    import cv2
    from ocsr_geometry import letters, repair_nitriles, recover_tapers, review_geometry
    mask=np.zeros((160,260),np.uint8)
    mask[10:30,40:42]=1
    mask[[10,29],37:45]=1
    assert [s for _,s,_,_ in letters(mask,55)[0]]==['I']
    for rails in (1,3):
        mask.fill(0)
        mask[70,42:221]=1
        if rails==3:mask[[54,86],42:121]=1
        points=list(np.array([[20,70],[120,54],[120,86],[220,70]],float))
        edges={(0,1):1,(0,2):1}
        repair_nitriles(points,['N','C','C','C'],edges,mask,100)
        assert (edges=={(0,1):3,(1,3):1})==(rails==3)
    points=list(np.array([[70,80],[170,80],[20,25],[20,135]],float))
    for wedge in (True,False):
        gray=np.full_like(mask,255)
        if wedge:cv2.fillConvexPoly(gray,np.array([[70,80],[170,70],[170,90]]),0)
        else:cv2.line(gray,(70,80),(170,80),0,4)
        stereo={}
        recover_tapers(points,['C']*4,{(0,1):1,(0,2):1,(0,3):1},stereo,gray,100)
        assert (stereo.get((0,1))==(0,1))==wedge
    nodes=[('C',50*i,80) for i in range(61)]
    edges=[(i,i+1,1) for i in range(60)]
    assert not review_geometry(nodes,edges,[],{},gray,50)
    assert review_geometry(nodes,edges,[(np.array([100,30]),'N',20,.92)],{},gray,50)
    nodes[-1]=('C',2955,80)
    assert review_geometry(nodes,edges,[],{},gray,50)


    from ocsr_geometry import restore_ring_rails, margin_text
    ring=list(np.array([[80,20],[140,20],[170,72],[140,124],[80,124],[50,72]],float))
    for double in (False,True):
        mask.fill(0)
        edges={tuple(sorted((i,(i+1)%6))):1 for i in range(6)}
        for i,j in edges:
            cv2.line(mask,tuple(ring[i].astype(int)),tuple(ring[j].astype(int)),1,1)
        if double:cv2.line(mask,(88,28),(132,28),1,1)
        restore_ring_rails(ring,['C']*6,edges,{},mask,60)
        assert edges[0,1]==1+int(double)
    stats=np.array([[0,0,500,500,0]]+[[15*i,3,12,17,80] for i in range(14)]
                   +[[250,250,20,20,100]]*40)
    assert margin_text(stats,(500,500),60).sum()==14
    stats[-1]=[85,19,20,60,120]
    assert not margin_text(stats,(500,500),60).any()


def test_small_print():
    import numpy as np
    from ocsr_geometry import fine_templates, fine_matches, repair_nitriles, stereobonds
    fonts=fine_templates(15,'times.ttf')
    if fonts:
        ink=np.zeros((80,140),np.uint8)
        for x,s in ((10,'N'),(60,'O')):
            tile=dict(fonts)[s]
            ink[25:25+tile.shape[0],x:x+tile.shape[1]]=tile
        assert {s for q,s,*_ in fine_matches(ink,15,'times.ttf') if q>.94}=={'N','O'}
    mask=np.zeros((160,260),np.uint8)
    mask[70,42:221]=1
    mask[[54,86],42:121]=1
    points=list(np.array([[20,70],[220,70]],float))
    symbols=['N','C']
    edges={(0,1):1}
    repair_nitriles(points,symbols,edges,mask,100)
    assert symbols==['N','C','C'] and edges=={(0,2):3,(1,2):1}
    mask.fill(0)
    mask[[65,75],40:141]=1
    edges={(0,1):2,(0,2):1,(0,3):1}
    points=list(np.array([[40,70],[140,70],[5,5],[5,135]],float))
    assert not stereobonds(points,['C']*4,edges,mask,100)
    assert edges[0,1]==2


def test_print_and_stereo():
    import numpy as np
    from PIL import Image,ImageDraw
    from ocsr_geometry import isolate_drawing, aromatic_circles, Bonds, block
    # A sequence of growing hatch strokes must survive caption removal.
    im=Image.new('RGB',(420,170),'white')
    draw=ImageDraw.Draw(im)
    for k in range(11):
        draw.line((92+8*k,71-k,92+8*k,75+k),fill='black',width=3)
    cleaned,_=isolate_drawing(im)
    assert np.array_equal(np.asarray(im),np.asarray(cleaned))
    # A circle inside a six-membered ring gives delocalized bonds.
    im=Image.new('RGB',(220,215),'white')
    draw=ImageDraw.Draw(im)
    xy=[(108+78*np.cos(i*np.pi/3),106+78*np.sin(i*np.pi/3)) for i in range(6)]
    draw.line(xy+[xy[0]],fill='black',width=3)
    draw.ellipse((60,58,156,154),outline='black',width=2)
    cleaned,rings=isolate_drawing(im)
    assert len(rings)==1
    result=([('C',*pt) for pt in xy],Bonds([(i,(i+1)%6,1) for i in range(6)],{}),78.)
    assert aromatic_circles(result,rings)
    assert Chem.MolToSmiles(Chem.MolFromMolBlock(block(*result)))=='c1ccccc1'

def test_printed_endpoints():
    from ocsr_geometry import Bonds,restore_printed_h,detached_species,Glyphs
    import numpy as np
    ink=np.zeros((240,340),np.uint8)
    nodes=[('C',64.,58.),('C',90.,58.),('C',24.,59.),('C',64.,98.),('C',64.,18.)]
    e=Bonds([(0,i,1) for i in range(1,5)],{(0,1):(0,6)})
    g=(nodes,e,40.)
    h=('H',104.,58.,10.,13.,1.,1.)
    near=('N',115.,58.,10.,13.,1.,1.)
    features=lambda rows:(ink,0,0,13.,Glyphs(rows))
    restore_printed_h(g,features([h,near]))
    assert nodes[1][0]=='C'
    restore_printed_h(g,features([h]))
    assert nodes[1][0]=='H'
    detached_species(features([('Cl',255.,111.,15.,13.,1.,1.)]),g)
    assert len(nodes)==5
    detached_species(features([('H',239.,111.,12.,13.,1.,1.),('Cl',255.,111.,15.,13.,1.,1.)]),g)
    assert len(nodes)==6 and nodes[-1][0]=='Cl' and e.review

def test_chain_repeats():
    from ocsr_geometry import Bonds,expand_repeats,block,bond_outliers
    from rdkit import Chem
    import numpy as np
    pts=[('C',10.,10.),('O',30.,10.),('C',50.,22.),('C',70.,10.),('O',90.,10.),('C',110.,22.)]
    bonds=Bonds([(i,i+1,1) for i in range(5)],{})
    bonds.drawn=set()
    marks=[(np.array([20.,10.]),np.array([80.,10.]),3)]
    got=expand_repeats((pts,bonds,20.),marks)
    assert got[1].review and len(pts)==6 and len(bonds)==5
    assert Chem.MolToSmiles(Chem.MolFromMolBlock(block(*got)))=="COCCOCCOCCOC"
    bonds.append((2,5,1))
    try:
        expand_repeats((pts,bonds,20.),marks)
    except ValueError:
        pass
    else:
        raise AssertionError('Branched or cyclic repeats must require manual interpretation')
    pos=np.array([(i*13.,(i%2)*7.) for i in range(36)])
    edges=[(i,i+1,1)for i in range(35)]
    ns=[('C',*p) for p in pos]
    assert bond_outliers(ns,edges,pos,np.linalg.norm(np.diff(pos,axis=0),axis=1),30.)==0


def test_iodine_and_wedge():
    from ocsr_geometry import Bonds,iodine_endpoints,recover_solid_to_letter
    from PIL import Image,ImageDraw
    im=Image.new('RGB',(150,160),'white')
    draw=ImageDraw.Draw(im)
    draw.line([(30,100),(70,80),(96,65)],fill='black',width=2)
    draw.rectangle((104,50,106,69),fill='black')
    nodes=[('C',30.,100.),('C',70.,80.),('C',103.,61.)]
    e=Bonds([(0,1,1),(1,2,1)],{(1,2):(1,6)})
    iodine_endpoints(im,(nodes,e,40.))
    assert nodes[2][0]=='C'
    e.stereo.clear()
    iodine_endpoints(im,(nodes,e,40.))
    assert nodes[2][0]=='I'
    im=Image.new('RGB',(200,130),'white')
    draw=ImageDraw.Draw(im)
    nodes=[('C',65.,66.),('N',125.,66.),('C',35.,14.),('C',35.,118.)]
    e=Bonds([(0,1,1),(0,2,1),(0,3,1)],{})
    draw.line([(65,66),(105,66)],fill='black',width=3)
    recover_solid_to_letter(im,(nodes,e,60.))
    assert not e.stereo
    draw.polygon([(65,66),(105,58),(105,74)],fill='black')
    recover_solid_to_letter(im,(nodes,e,60.))
    assert e.stereo[(0,1)]==(0,1)


def test_stroke_repairs():
    from ocsr_geometry import Bonds,standardize_n_oxides,block,restore_long_rails
    from ocsr_service import parse_molblock
    from PIL import Image,ImageDraw
    nodes=[('N',50.,45.),('O',75.,46.),('O',35.,65.),('C',35.,24.)]
    bonds=Bonds([(0,1,2),(0,2,2),(0,3,1)],{})
    standardize_n_oxides(nodes,bonds)
    standardize_n_oxides(nodes,bonds)
    parsed=parse_molblock(block(nodes,bonds,25.))
    assert not parsed['sanitize_error']
    assert sorted(b['order'] for b in parsed['bonds']) == [1,1,2]
    assert [a['charge'] for a in parsed['atoms']] == [1,-1,0,0]
    for visible in (False,True):
        im=Image.new('RGB',(240,160),'white')
        p=[(24,105),(60,105),(60,65),(131,65),(131,105),(171,105)]
        nodes=[('C',float(x),float(y)) for x,y in p]
        b=Bonds([(0,1,1),(1,2,1),(3,4,1),(4,5,1)],{})
        pen=ImageDraw.Draw(im)
        for i,j,_ in b:pen.line([p[i],p[j]],fill='black',width=2)
        if visible:pen.line([p[2],p[3]],fill='black',width=2)
        restore_long_rails(im,(nodes,b,40.))
        assert ((2,3,1) in b)==visible


def test_topology_evidence():
    from ocsr_geometry import Bonds,mark_charges,cage_projection,terminal_nitrile
    from PIL import Image,ImageDraw
    import numpy as np

    for shown in (True,False):
        ink=np.zeros((21,30),np.uint8)
        ink[7:10,13:16]=[[0,42 if shown else 0,0],[61,111,48],[8,65,6]]
        marks=mark_charges(ink,5.,[('N',10.,11.,5.,5.,1.,1.)])
        assert (marks.charges.get(0)==1)==shown

        im=Image.new('RGB',(150,80),'white')
        d=ImageDraw.Draw(im)
        for y in (36,40,44) if shown else (36,40):
            d.line((55,y,80,y),fill='black')
        pts=[('C',23,40),('C',55,40),('C',79,36),('N',87,40),('C',12,14)]
        bonds=Bonds([(0,1,1),(1,2,2),(1,3,1),(0,4,1)],{})
        bonds.props={4:(0,13)}
        p,e,_=terminal_nitrile(im,(pts,bonds,32.))
        assert any(o==3 for _,_,o in e)==shown
        assert e.props[len(p)-1]==(0,13) and len(p)==5-int(shown)

        p=[(80,30),(115,50),(115,90),(80,110),(45,90),(45,50),
           (60,60),(60,122),(25,140),(91,140)]
        links=[(0,1),(1,2),(2,3),(3,4),(4,5),(0,5),
               (0,6),(7,8),(7,9),(4,8),(2,9)]
        im=Image.new('RGB',(160,175),'white')
        d=ImageDraw.Draw(im)
        for i,j in links+([(6,7)] if shown else []):
            d.line([p[i],p[j]],fill='black',width=2)
        bonds=Bonds([(i,j,1)for i,j in links],{})
        _,e,_=cage_projection(im,([('C',x,y)for x,y in p],bonds,40.))
        assert ((6,7,1) in e)==shown


    from ocsr_geometry import long_separate_strokes,projected_hatches,link_anchors,Glyphs
    for shown in (True,False):
        # Two stretches of short bonds joined by a much longer one.
        im=Image.new("RGB",(500,660),"white")
        d=ImageDraw.Draw(im)
        nodes=[("C",50,75),("C",180,75),("C",50,35),("C",180,115)]
        edges=[(0,2,1),(1,3,1)]
        for k in range(32):
            a=30+100*(k%5)
            y=170+65*(k//5)
            edges.append((len(nodes),len(nodes)+1,1))
            nodes.extend([("C",a,y),("C",a+40,y)])
        for i,j,o in edges:d.line([nodes[i][1:],nodes[j][1:]],fill="black",width=2)
        d.line((50,75,180,75),fill="black",width=2)
        if not shown:d.rectangle((100,72,110,78),fill="white")
        bonds=Bonds(edges,{})
        long_separate_strokes(im,(nodes,bonds,40.))
        assert ((0,1,1) in bonds)==shown

        pts=[("C",50,75),("C",90,75),("C",26,44),("C",26,106)]+nodes[4:]
        bonds=Bonds([(0,1,1),(0,2,1),(0,3,1)]+edges[2:],{})
        im=Image.new("RGB",(500,660),"white")
        d=ImageDraw.Draw(im)
        for i,j,o in bonds[1:]:d.line([pts[i][1:],pts[j][1:]],fill="black",width=2)
        for k in range(1,6):
            h=k if shown else 2
            d.line((50+7*k,75-h,50+7*k,75+h),fill="black",width=2)
        projected_hatches(im,(pts,bonds,40.))
        assert (bonds.stereo.get((0,1))==(0,6))==shown

        labels=Glyphs([])
        labels.words={0:('C',''),1:('C',''),2:('O','')}
        labels.joins=[(0,1,2)]
        coords=[(23,22),(41,22),(60,22),(3,22),(85 if shown else 40,22)]
        edges={(0,3):1,(2,4):1}
        link_anchors((None,0,0,8,labels),coords,edges,{}, {})
        assert (((0,1) in edges) and ((1,2) in edges))==shown


def test_optical_evidence():
    import numpy as np
    from PIL import Image, ImageDraw
    from ocsr_geometry import (
        Bonds,
        tapered_single,
        inspect_wedge_ends,
        faint_hash_end,
        descreen_drawing,
        retry_disconnected,
        formula_info,
    )

    # Use a filled triangle and two regular rails at the same position.
    for triangular in (False, True):
        image = Image.new("RGB", (155, 130), "white")
        draw = ImageDraw.Draw(image)
        if triangular:
            draw.polygon([(48, 62), (98, 55), (98, 69)], fill="black")
        else:
            draw.line((48, 59, 98, 59), fill="black", width=2)
            draw.line((48, 65, 98, 65), fill="black", width=2)
        atoms = [("C", 48.0, 62.0), ("C", 98.0, 62.0), ("N", 20.0, 100.0), ("C", 17.0, 22.0)]
        for old in (1, 2):
            e = Bonds([(0, 1, old), (0, 2, 1), (0, 3, 1)], {})
            e.drawn = {(0, 1)} if old == 2 else set()
            (tapered_single if old == 1 else inspect_wedge_ends)(image, (atoms, e, 50.0))
            assert (e.stereo.get((0, 1)) == (0, 1)) == triangular
            assert e[0][2] == (1 if triangular else old)

    for tapered in (False, True):
        image = Image.new("RGB", (95, 95), "white")
        draw = ImageDraw.Draw(image)
        for k in range(1, 7):
            size = (k - 1) // 2 if tapered else 1
            draw.line((40 - size, 42 - k * 3, 40 + size, 42 - k * 3), fill="black")
        atoms = [("C", 40, 42), ("N", 24, 51), ("C", 56, 51)]
        e = Bonds([(0, 1, 1), (0, 2, 1)], {})
        faint_hash_end(image, (atoms, e, 19.0))
        assert (e.stereo.get((0, 3)) == (0, 6)) == tapered
        assert len(atoms) == 3 + int(tapered)

    # A regular diagonal print screen is different from a clean stroke.
    y, x = np.indices((128, 168))
    clean = np.full_like(x, 255)
    clean[44:61, 8:151] = 55
    assert descreen_drawing(Image.fromarray(clean.astype("uint8"))) is None
    screen = np.cos((x + y) * np.pi / 2) + np.cos((x - y) * np.pi / 2)
    image = Image.fromarray(np.where(clean < 150, 108 + 49 * screen, 255).astype("uint8"))
    out = descreen_drawing(image)
    assert out is not None and out.size == image.size
    assert np.array(out)[48:56, 18:140, 0].std() < np.array(image)[48:56, 18:140].std()
    assert formula_info("NHOH")[:2] == ("N", "NO")
    assert formula_info("HOHN")[:2] == ("N", "NO")
    atoms = [("C", 12 + k * 16, 10) for k in range(7)] + [("Cl", 113, 32)]
    bonds = Bonds([(k, k + 1, 1) for k in range(6)], {})
    bonds.props = {7: (-1, 0)}
    res = atoms, bonds, 16.0
    assert retry_disconnected(image, res) is res

    from ocsr_geometry import chromatic_oxygen, crossed_rails, colored_ion_marks

    for painted in (False, True):
        # Two crossing rails must never acquire a six-valent carbon.
        pts = [("C", 52, 52), ("C", 32, 52), ("C", 72, 52), ("C", 52, 32), ("C", 52, 72)]
        pts.extend(("C", 120 + j * 35, 70) for j in range(10))
        order = 2 if painted else 1
        e = Bonds([(0, 1, 1), (0, 2, 1), (0, 3, order), (0, 4, order)], {})
        e.drawn = set()
        e.props = {13: (0, 13)}
        crossed_rails(image, (pts, e, 40.0))
        assert len(pts) == 15 - int(painted) and e.props[13 - int(painted)] == (0, 13)
        if painted:
            assert sorted(e) == [(0, 1, 1), (2, 3, 2)]

        im = Image.new("RGB", (171, 146), "white")
        d = ImageDraw.Draw(im)
        if painted:
            d.ellipse((99, 63, 120, 88), outline="red", width=3)
            d.rectangle((120, 64, 123, 73), fill="black")
        pts = [("P", 40, 76), ("C", 89, 76)] + [("C", 1 + k * 70, 10) for k in range(23)]
        e = Bonds([(0, 1, 2)] + [(k, k + 1, 1) for k in range(2, 24)], {})
        chromatic_oxygen(im, (pts, e, 70))
        assert pts[1][0] == ("O" if painted else "C")

        im = Image.new("RGB", (140, 104), "white")
        d = ImageDraw.Draw(im)
        d.line([(51, 63), (51, 38), (70, 63), (70, 38)], fill="blue", width=3)
        if painted:
            d.line((75, 43, 84, 43), fill="blue", width=2)
            d.line((80, 38, 80, 48), fill="blue", width=2)
        pts = [("N", 60, 51)] + [("C", v, w) for v, w in [(5, 20), (10, 99), (110, 20), (110, 99)]]
        e = Bonds([(0, r, 1) for r in range(1, 5)], {})
        colored_ion_marks(im, (pts, e, 70))
        assert e.props.get(0, (0, 0))[0] == int(painted)

    from PIL import ImageOps
    from ocsr_geometry import cut_edges

    im = Image.new("RGB", (145, 127), "white")
    d = ImageDraw.Draw(im)
    d.line((108, 78, 144, 92), fill="black", width=2)
    assert not cut_edges(im, 32)
    d.line((105, 51, 144, 28), fill="black", width=2)
    assert cut_edges(im, 32)
    assert cut_edges(ImageOps.expand(im, 6, "white"), 32)
    assert not cut_edges(ImageOps.expand(im, 17, "white"), 32)


def test_printed_terminal_and_bridged_bond():
    import cv2
    import numpy as np
    from PIL import Image
    from ocsr_geometry import (
        Bonds,
        condensed_chain,
        four_coordinate_nitrogen,
        interrupted_ring_bonds,
        restore_spelled_terminals,
    )

    assert condensed_chain("CF3SO2HN") == ("NS(=O)(=O)C(F)(F)F", True)
    assert condensed_chain("(CH2)10CO2H") == ("C" * 10 + "C(=O)O", False)
    for unknown in ["(CH2)nCl", "(CH2)0CH3", "C(O)CH3", "(CH2)999Ph"]:
        assert condensed_chain(unknown) is None
    for word, want in [("NHOH", True), ("NH", False)]:
        pts = [("N", 50.0, 50.0), ("C", 25.0, 65.0), ("C", 8.0, 50.0)]
        bonds = Bonds([(0, 1, 1), (1, 2, 1)], {})
        glyphs = [(letter, 50 + 7 * j, 50, 5, 8, 1.0, 1.0) for j, letter in enumerate(word)]
        restore_spelled_terminals((pts, bonds, 27.0), (None, 0, 0, 8.0, glyphs))
        assert ("O" in [q[0] for q in pts]) == want
    pts = [("N", 60.0, 60.0)] + [("C", x, y) for x, y in [(85, 60), (60, 85), (35, 60), (60, 35)]]
    for degree in (3, 4):
        bonds = Bonds([(0, k, 1) for k in range(1, degree + 1)], {})
        four_coordinate_nitrogen(
            (pts, bonds, 25.0), (None, 0, 0, 10.0, [("N", 60, 60, 9, 10, 1.0, 1.0)])
        )
        assert getattr(bonds, "props", {}).get(0, (0, 0))[0] == int(degree == 4)
    xy = np.array(
        [
            (40, 80),
            (20, 48),
            (4, 88),
            (48, 108),
            (88, 68),
            (112, 35),
            (140, 77),
            (86, 106),
            (115, 155),
        ],
        float,
    )
    pts = [("C", *map(float, q)) for q in xy]
    for painted in (False, True):
        im = np.full((170, 155), 255, "uint8")
        bonds = Bonds([(i, i + 1, 1) for i in range(8)], {})
        pt = lambda q: tuple(np.rint(q).astype(int))
        if painted:
            ray = xy[7] - xy[0]
            # The projected crossing is at x+y=156.
            cut = (156 - sum(xy[0])) / sum(ray)
            cv2.line(im, pt(xy[0]), pt(xy[0] + (cut - 0.115) * ray), 0, 2)
            cv2.line(im, pt(xy[0] + (cut + 0.115) * ray), pt(xy[7]), 0, 2)
        for i, j, _ in bonds:
            cv2.line(im, pt(xy[i]), pt(xy[j]), 0, 2)
        interrupted_ring_bonds(Image.fromarray(im).convert("RGB"), (pts, bonds, 46.0))
        assert ((0, 7, 1) in bonds) == painted


def test_overlapping_bond_endpoints():
    import cv2
    import numpy as np
    from PIL import Image
    from ocsr_geometry import Bonds, colored_bond_ends, overlaid_vertex

    pos = np.array(
        [(80, 80), (52, 64), (114, 100), (80, 24), (32, 112), (90, 141), (25, 38), (142, 132)],
        float,
    )
    nodes = [("C", *p) for p in pos]
    pt = lambda p: tuple(np.rint(p).astype(int))
    edge_list = [(0, 1, 1), (0, 2, 1), (0, 3, 1), (0, 4, 2), (0, 5, 1), (1, 6, 1), (2, 7, 1)]
    for present in (False, True):
        ink = np.full((170, 170), 255, "uint8")
        bonds = Bonds(list(edge_list), {})
        for a, b, _ in edge_list[2:]:
            cv2.line(ink, pt(pos[a]), pt(pos[b]), 0, 2)
        if present:
            cv2.line(ink, pt(pos[1]), pt(pos[2]), 0, 2)
        overlaid_vertex(Image.fromarray(ink).convert("RGB"), (nodes, bonds, 64.0))
        assert ((1, 2, 1) in bonds) == present
        assert ((0, 1, 1) in bonds) != present

    pos = np.array(
        [(95, 92), (94, 70), (142, 36), (144, 148), (38, 92), (43, 32), (58, 148), (173, 168)],
        float,
    )
    nodes = [(s, *p) for s, p in zip(("C", "N", "O", "N", "C", "C", "C", "C"), pos)]
    for coloured in (False, True):
        ink = np.full((195, 195, 3), 255, "uint8")
        for a, b in [(0, 4), (1, 5), (1, 6), (3, 7)]:
            cv2.line(ink, pt(pos[a]), pt(pos[b]), (0, 0, 0), 2)
        for i, end_color, rails in [(2, (235, 5, 0), (-0.075, 0.075)), (3, (0, 5, 235), (0.0,))]:
            ray = pos[0] - pos[i]
            side = ray[::-1] * [-1.0, 1.0] / np.linalg.norm(ray)
            for gap in rails:
                offset = gap * 72 * side
                cv2.line(
                    ink,
                    pt(pos[i] + ray * 0.19 + offset),
                    pt(pos[i] + ray * 0.53 + offset),
                    end_color if coloured else (0, 0, 0),
                    2,
                )
                cv2.line(ink, pt(pos[i] + ray * 0.53 + offset), pt(pos[0] + offset), (0, 0, 0), 2)
        bonds = Bonds([(0, 4, 1), (1, 2, 2), (1, 3, 1), (1, 5, 1), (1, 6, 1), (3, 7, 1)], {})
        colored_bond_ends(Image.fromarray(ink), (nodes, bonds, 72.0))
        assert ((0, 2, 2) in bonds) == coloured
        assert ((0, 3, 1) in bonds) == coloured


def test_stacked_hydrogen_and_r_subscript():
    import cv2
    import numpy as np
    from PIL import Image
    from unittest.mock import patch
    import ocsr_geometry as geometry

    for stacked in (True, False):
        ink = np.zeros((84, 94), np.uint8)
        x, y = (40, 52) if stacked else (53, 40)
        # H is drawn using two stems and a crossbar at the supplied letter box.
        for side in (-3, 3):
            cv2.line(ink, (x + side, y - 4), (x + side, y + 4), 255, 1)
        cv2.line(ink, (x - 3, y), (x + 3, y), 255, 1)
        nodes = [("N", 40.0, 40.0), ("C", 69.0, 40.0), ("C", x + 3.0, y + 5.0)]
        bonds = geometry.Bonds([(0, 1, 1), (0, 2, 1)], {})
        letters = [("N", 40.0, 40.0, 8.0, 10.0, 1.0, 1.0), ("H", x, y, 7.0, 9.0, 1.0, 1.0)]
        geometry.hydrogen_letter_ends((ink, 0, 0, 10.0, letters), (nodes, bonds, 24.0))
        assert len(nodes) == (2 if stacked else 3)

    for has_index in (True, False):
        ink = np.zeros((70, 100), np.uint8)
        digit = (
            np.array([[1, 1, 1], [0, 0, 1], [1, 1, 1], [1, 0, 0], [1, 1, 1]], dtype=np.uint8) * 255
        )
        for start in (42, 46):
            ink[24:29, start : start + 3] = digit
        nodes = [("*", 35.0, 32.0), ("C", 9.0, 32.0), ("C", 49.0, 27.0)]
        bonds = geometry.Bonds([(0, 1, 1), (0, 2, 1)], {})
        if has_index:
            bonds.props = {0: (0, 22)}
        with patch.object(geometry, "type_size", return_value=10.0):
            geometry.index_letter_strokes(Image.fromarray(255 - ink), (nodes, bonds, 30.0))
        assert len(nodes) == (2 if has_index else 3)
        if has_index:
            assert bonds.props[0] == (0, 22)


def test_extended_silicon_oxygen_stroke():
    import cv2
    import numpy as np
    from PIL import Image
    from ocsr_geometry import Bonds, extended_silicon_oxygen_bonds

    for interrupted in (True, False):
        n = [
            ("Si", 55.0, 63.0),
            ("O", 133.0, 63.0),
            ("C", 32.0, 47.0),
            ("O", 34.0, 77.0),
            ("O", 61.0, 88.0),
            ("C", 152.0, 80.0),
        ]
        b = Bonds([(0, 2, 1), (0, 3, 1), (0, 4, 1), (1, 5, 1)], {})
        ink = np.zeros((120, 180), np.uint8)
        cv2.line(ink, (64, 63), (126, 63), 255, 1, cv2.LINE_AA)
        if interrupted:
            ink[58:69, 86:104] = 0
        extended_silicon_oxygen_bonds(Image.fromarray(255 - ink), (n, b, 30.0))
        assert ((0, 1, 1) in b) == (not interrupted)
        assert len(b) == (4 if interrupted else 5)


def test_bonds_ending_before_printed_nitrogen():
    import cv2
    import numpy as np
    from PIL import Image
    from unittest.mock import patch
    import ocsr_geometry as g

    for visible in (True, False):
        ink = np.zeros((125, 125), np.uint8)
        n = [
            ("C", 50.0, 60.0),
            ("O", 50.0, 31.0),
            ("C", 26.0, 74.0),
            ("N", 77.0, 75.0),
            ("C", 99.0, 60.0),
            ("C", 80.0, 105.0),
        ]
        b = g.Bonds([(0, 1, 2), (0, 2, 1), (3, 4, 1), (3, 5, 1)], {})
        cv2.line(ink, (50, 60), (26, 74), 255, 2)
        cv2.line(ink, (50, 60), (50, 31), 255, 2)
        if visible:
            cv2.line(ink, (50, 60), (60, 65), 255, 1, cv2.LINE_AA)
        features = (ink, 0, 0, 16.0, [("N", 77.0, 75.0, 17.0, 20.0, 1.0, 1.0)])
        with patch.object(g, "ink_labels", return_value=features):
            g.separated_amide_labels(Image.fromarray(255 - ink), (n, b, 30.0))
        assert ((0, 3, 1) in b) == visible

    for visible, subscript in ((True, False), (False, False), (True, True)):
        ink = np.zeros((110, 110), np.uint8)
        n = [("N", 45.0, 35.0), ("C", 25.0, 19.0), ("C", 43.5, 72.0), ("C", 66.0, 86.0)]
        b = g.Bonds([(0, 1, 1), (2, 3, 1)], {})
        letters = [("N", 45.0, 35.0, 13.0, 15.0, 1.0, 1.0), ("H", 45.0, 52.0, 11.0, 14.0, 1.0, 1.0)]
        if subscript:
            letters.append(("2", 55.0, 58.0, 5.0, 7.0, 1.0, 1.0))
        for x in (41, 49):
            cv2.line(ink, (x, 45), (x, 58), 255, 1)
        cv2.line(ink, (41, 52), (49, 52), 255, 1)
        cv2.line(ink, (45, 72), (66, 86), 255, 2)
        if visible:
            cv2.line(ink, (45, 64), (45, 72), 255, 2)
        with patch.object(g, "ink_labels", return_value=(ink, 0, 0, 15.0, letters)):
            g.stacked_nh_connections(Image.fromarray(255 - ink), (n, b, 35.0))
        assert ((0, 2, 1) in b) == (visible and not subscript)


def test_overlapping_bond_strokes():
    import cv2
    import numpy as np
    from PIL import Image
    import ocsr_geometry as g

    def picture(segments):
        image = np.full((180, 180), 255, np.uint8)
        for u, v in segments:
            cv2.line(image, u, v, 0, 2, cv2.LINE_AA)
        return Image.fromarray(image)

    # An extra parallel ridge between N and C must be independent of the ring strokes.
    for rails in (1, 2):
        nodes = [
            ("C", 48.0, 68.0),
            ("N", 98.0, 68.0),
            ("C", 116.0, 98.0),
            ("C", 92.0, 125.0),
            ("C", 55.0, 119.0),
            ("C", 35.0, 94.0),
            ("C", 33.0, 41.0),
        ]
        bonds = g.Bonds(
            [(0, 1, 1), (1, 2, 1), (2, 3, 2), (3, 4, 1), (4, 5, 1), (0, 5, 1), (0, 6, 1)],
            {(0, 1): (1, 6)},
        )
        strokes = [((48, 68), (76, 68))]
        if rails == 2:
            strokes.append(((54, 75), (76, 75)))
        g.ring_nitrogen_rails(picture(strokes), (nodes, bonds, 50.0))
        assert (0, 1, rails) in bonds and ((0, 1) in bonds.stereo) == (rails == 1)

    for extra_rail in (False, True):
        nodes = [
            ("C", 40.0, 70.0),
            ("C", 90.0, 70.0),
            ("C", 96.0, 96.0),
            ("C", 109.0, 110.0),
            ("C", 20.0, 85.0),
            ("C", 98.0, 36.0),
        ]
        bonds = g.Bonds([(0, 1, 2), (0, 2, 1), (2, 3, 1), (0, 4, 1), (1, 5, 1)], {})
        strokes = [((40, 70), (90, 70)), ((40, 70), (96, 96))]
        if extra_rail:
            strokes.append(((45, 62), (85, 62)))
        g.divergent_bond_strokes(picture(strokes), (nodes, bonds, 50.0))
        assert (0, 1, 2 if extra_rail else 1) in bonds

    for gap in (False, True):
        nodes = [
            ("C", 80.0, 140.0),
            ("C", 80.0, 90.0),
            ("C", 80.0, 65.0),
            ("C", 123.0, 100.0),
            ("C", 110.0, 145.0),
        ]
        bonds = g.Bonds(
            [(0, 1, 1), (0, 2, 1), (0, 4, 1), (3, 4, 1), (2, 3, 1)],
            {(0, 1): (0, 6), (0, 2): (0, 6)},
        )
        strokes = [((80 - k, 140 - 10 * k), (80 + k, 140 - 10 * k)) for k in range(1, 6)]
        if not gap:
            strokes.append(((80, 89), (80, 65)))
        g.split_hatch_targets(picture(strokes), (nodes, bonds, 50.0))
        assert ((0, 2, 1) in bonds) == (not gap)
        assert (0, 1, 1) in bonds and bonds.stereo[0, 1] == (0, 6)


def test_terminal_marks_and_wavy_bonds():
    import numpy as np
    import cv2
    from unittest.mock import patch
    from PIL import Image
    import ocsr_geometry as g

    for wave in (False, True):
        x = np.arange(30, 131)
        y = np.full(len(x), 55.0) if not wave else 55 + 5 * np.sin((x - 30) * np.pi / 10)
        black = np.zeros((118, 166), np.uint8)
        cv2.polylines(
            black, [np.rint(np.column_stack((x, y))).astype("int32")], False, 255, 2, cv2.LINE_AA
        )
        if not wave:
            cv2.line(black, (30, 61), (130, 61), 255, 2)
        nodes = [("C", 30.0, 55.0), ("C", 130.0, 55.0)]
        b = g.Bonds([(0, 1, 2)], {})
        g.wavy_single_bonds(Image.fromarray(255 - black), (nodes, b, 100.0))
        assert b[0][2] == (1 if wave else 2)

    for arrow in (False, True):
        ink = np.zeros((120, 220), np.uint8)
        cv2.line(ink, (140, 53), (200, 53), 255, 1)
        if arrow:
            cv2.fillPoly(ink, [np.array([(183, 47), (200, 53), (183, 59)], np.int32)], 255)
        nodes = [
            ("C", 25.0, 80.0),
            ("C", 45.0, 60.0),
            ("O", 65.0, 78.0),
            ("C", 85.0, 60.0),
            ("C", 140.0, 53.0),
            ("C", 200.0, 53.0),
        ]
        b = g.Bonds([(0, 1, 1), (1, 2, 1), (2, 3, 1), (4, 5, 1)], {})
        g.detached_drawing_marks(Image.fromarray(255 - ink), (nodes, b, 42.0))
        assert len(nodes) == (4 if arrow else 6)

    for digit in (False, True):
        mask = np.zeros((90, 150), np.uint8)
        cv2.putText(mask, "R", (87, 51), cv2.FONT_HERSHEY_SIMPLEX, 0.55, 255, 1)
        if digit:
            cv2.putText(mask, "2", (99, 56), cv2.FONT_HERSHEY_SIMPLEX, 0.32, 255, 1)
        nodes = [("C", 59.0, 45.0), ("C", 92.0, 45.0)]
        b = g.Bonds([(0, 1, 1)], {})

        def reader(ink, cap, points, net):
            result = np.zeros((len(points), 99))
            result[:, 1] = 0.99
            return result

        with (
            patch.object(g, "index_score_at", side_effect=reader),
            patch.object(g, "type_size", return_value=12.0),
        ):
            g.unassigned_numbered_end(Image.fromarray(255 - mask), (nodes, b, 33.0))
        assert (nodes[1][0] == "*") == digit
        if digit:
            assert b.props[1] == (0, 2)


def test_printed_depiction():
    from ocsr_service import build_cdxml, source_depiction
    atoms = [dict(element=z, x_px=x, y_px=y) for z,x,y in
             [(6,0,0), (8,0,-30), (8,26,15), (6,52,0), (6,78,15), (6,-26,15)]]
    atoms[0]['ink_rgb'] = (255,0,100)
    bonds = [dict(begin=a, end=b, order=o, length_px=30) for a,b,o in
             [(0,1,2), (0,2,1), (2,3,1), (3,4,1), (0,5,1)]]
    candidate = dict(atoms=atoms, bonds=bonds)
    flat = build_cdxml(candidate)
    assert ET.fromstring(flat).find(".//n[@id='10']").get("LabelDisplay") is None
    assert source_depiction(flat, {}, candidate) == flat
    xml = source_depiction(flat, {'_printed_groups': [('OEt', [2,3,4])]}, candidate)
    root = ET.fromstring(xml)
    group = root.find("./page/fragment/n[@NodeType='Nickname']")
    assert group is not None and group.findtext('t/s') == 'OEt'
    assert group.find("fragment/n[@NodeType='ExternalConnectionPoint']") is not None
    assert len(root.findall('./page/fragment/n')) == 4
    assert Chem.MolToSmiles(Chem.MolsFromCDXML(xml)[0]) == 'CCOC(C)=O'
    for field,value in [('printed_carbon',True), ('isotope',13), ('charge',1)]:
        atoms[0][field] = value
        assert ET.fromstring(build_cdxml(candidate)).find(".//n[@id='10']").get("LabelDisplay") == 'Shown'
        del atoms[0][field]


def test_projected_cage_and_coordination():
    from PIL import Image, ImageDraw, ImageFont
    from ocsr_geometry import crossed_cage, coordination_labels, graph_with_coordination, block
    from ocsr_geometry import cut_edges
    for clipped in (False, True):
        crop = Image.new('RGB',(150,95),'white')
        draw = ImageDraw.Draw(crop)
        draw.line((16,6,116,6),fill='black')
        draw.line((120,6,133,6),fill='black')
        if clipped:
            draw.line((20,6,25,45),fill='black',width=2)
            draw.line((125,6,120,45),fill='black',width=2)
        assert cut_edges(crop,30)==clipped
    pts = [(22,58),(86,58),(86,122),(22,122),(50,30),(114,30),(114,94),(50,94)]
    links = [(0,1),(1,2),(2,3),(3,0),(4,5),(5,6),(6,7),(7,4),
             (0,4),(1,5),(2,6),(3,7)]
    for underpass in (True,False):
        im = Image.new('RGB',(146,153),'white')
        pen = ImageDraw.Draw(im)
        for i,j in links:
            if underpass:
                pen.line((pts[i],pts[j]),fill='white',width=9)
            pen.line((pts[i],pts[j]),fill='black',width=3)
        for angle in (0,90):
            res = crossed_cage(im.rotate(angle,expand=True,fillcolor='white'))
            if not underpass:
                assert res is None
            else:
                assert res is not None
                nodes,edges,_ = res
                assert len(edges.bridge_layers)==2
                for front,back in edges.bridge_layers:
                    assert set(front).isdisjoint(back)
                    assert (*front,1) in edges and (*back,1) in edges
                mol = Chem.MolFromMolBlock(block(*res))
                assert Chem.MolToSmiles(mol)==Chem.MolToSmiles(Chem.MolFromSmiles('C12C3C4C1C1C2C3C41'))
    try:
        face = ImageFont.truetype('arial.ttf',20)
    except OSError:
        face = ImageFont.truetype('DejaVuSans.ttf',20)
    for word in ('Pd','Ni','CO'):
        im = Image.new('RGB',(280,140),'white')
        pen = ImageDraw.Draw(im)
        pen.line((41,70,235,70),fill='black',width=3)
        for x,text in ((41,'Cl'),(138,word),(235,'Cl')):
            a,b,c,d = pen.textbbox((x,70),text,font=face,anchor='mm')
            pen.rectangle((a-2,b-2,c+2,d+2),fill='white')
            pen.text((x,70),text,font=face,fill='black',anchor='mm')
        if word=='CO':
            assert not coordination_labels(im)
        else:
            result = graph_with_coordination(im)
            assert Chem.MolToSmiles(Chem.MolFromMolBlock(block(*result)))=='Cl['+word+']Cl'


def test_triangle_interior():
    from PIL import Image,ImageDraw
    from ocsr_projection import open_triangle_interiors

    im=Image.new("RGB",(120,110),"white")
    pen=ImageDraw.Draw(im)
    pen.line([(30,82),(56,32),(88,82),(30,82)],fill="black",width=2)
    assert len(open_triangle_interiors(im))==1
    pen.line((44,72,76,72),fill="black",width=2)
    assert not open_triangle_interiors(im)


def test_bridge_edges_at_letters_and_margins():
    from PIL import Image,ImageDraw
    from ocsr_geometry import Bonds, marginal_strokes, recover_span_beside_label

    nodes=[("N",48,60),("C",76,32),("C",76,88),("C",40,40),("C",40,80),
           ("C",110,40),("C",110,80),("C",12,60)]
    backbone=[(0,1,1),(0,2,1),(0,7,1),(1,3,1),(1,5,1),(2,4,1),(2,6,1),(5,6,1)]
    for continuous in (False,True):
        im=Image.new("RGB",(140,120),"white")
        draw=ImageDraw.Draw(im)
        for a,b,_ in backbone:
            draw.line([nodes[a][1:],nodes[b][1:]],fill="black",width=2)
        draw.line((40,40,40,51),fill="black",width=2)
        draw.line((40,69,40,80),fill="black",width=2)
        if continuous:
            draw.line((40,50,40,70),fill="black",width=2)
        edges=Bonds(backbone,{})
        assert recover_span_beside_label(im,nodes,edges,40) == continuous
        assert ((3,4,1) in edges) == continuous

    # Three or more border points need the minor spatial axis, including on a bend.
    for center_y,expected in ((5,9),(17,12)):
        ns=[("C",20+8*i,80) for i in range(9)]+[("C",30,5),("C",40,center_y),("C",50,5)]
        edges=Bonds([(i,i+1,1) for i in range(8)]+[(9,10,1),(10,11,1)],{})
        edges.review=""
        marginal_strokes(im,(ns,edges,20))
        assert len(ns)==expected


def test_counted_coordination_bracket():
    import numpy as np
    from PIL import Image, ImageDraw, ImageFont
    from ocsr_projection import _metal_ligand_parenthesis, _read_ligand_count, _gapped_arm, _branch_formula
    import cv2

    assert _branch_formula("N(Bn)2") == "N(Cc1ccccc1)(Cc1ccccc1)"
    donor,metal = np.array([95.,73.]),np.array([135.,73.])
    for text in ("2","3","4","n",""):
        image = Image.new("RGB",(215,160),"white")
        draw = ImageDraw.Draw(image)
        draw.line((95,73,135,73),fill="black",width=2)
        points = [(round(112-12*t*t),round(73+48*t)) for t in np.linspace(-1,1,120)]
        draw.line(points,fill="black",width=2)
        draw.text((103,116),text,font=ImageFont.truetype("arial.ttf",16),fill="black")
        ink = 255-np.asarray(image.convert("L"))
        arc = _metal_ligand_parenthesis(ink,donor,metal,40.)
        assert arc is not None
        result = _read_ligand_count(ink,arc,40.)
        if text.isdigit():
            assert result and result[0] == int(text)
        else:
            assert result is None

    # A crossing vertex is connected when its branch reaches the front stroke.
    for gap in (False,True):
        ink = np.zeros((120,130),np.uint8)
        cv2.line(ink,(40,10),(40,105),255,2)
        cv2.line(ink,(49,56) if gap else (40,60),(106,31),255,2)
        distance = cv2.distanceTransform(np.uint8(ink==0),cv2.DIST_L2,3)
        assert _gapped_arm(distance,np.array([40.,60.]),np.array([106.,31.])) == gap


def test_printed_coordination_groups():
    from PIL import Image, ImageDraw
    from ocsr_projection import _branch_formula, _terminal_methylene_labels, _opposite_aminodiacetate_words, _expand_verified_diamine

    repeats = [("(CH2)10",0.98,(10,12,35,20),(0.95,)*7),("Me",0.96,(47,11,57,19),(0.95,)*2)]
    paper = Image.new("RGB",(72,32),"white")
    assert not _terminal_methylene_labels(repeats,paper)
    ImageDraw.Draw(paper).line((35,16,47,15),fill="black",width=1)
    assert _terminal_methylene_labels(repeats,paper)[0][0] == "(CH2)10Me"
    assert _branch_formula("Me(CH2)10") == _branch_formula("(CH2)10Me") == "C"*11
    assert _branch_formula("(CH2)100Me") is None

    left,right = "(NaO2CH2C)2N","N(CH2CO2Na)2"
    assert _branch_formula(left) == _branch_formula(right) == "N(CC(=O)O[Na])CC(=O)O[Na]"
    words = [(left,0.98,(7,20,43,30),(0.94,)*len(left)),(right,0.98,(107,20,144,30),(0.95,)*len(right))]
    assert len(_opposite_aminodiacetate_words(words,"Na")) == 2
    assert not _opposite_aminodiacetate_words(words[:1],"Na")
    assert not _opposite_aminodiacetate_words(words,"Li")

    mol = Chem.RWMol(Chem.MolFromSmiles("C*C"))
    mol.GetAtomWithIdx(1).SetProp("molFileAlias","NHC2H4NH")
    atoms = [dict(atom_symbol=word,x=x,y=0) for x,word in enumerate(("C","[NHC2H4NH]","C"))]
    bonds = [dict(endpoint_atoms=[0,1],bond_type="single"),dict(endpoint_atoms=[1,2],bond_type="single")]
    assert not _expand_verified_diamine(mol,atoms,bonds,[])
    assert _expand_verified_diamine(mol,atoms,bonds,[("NHC2H4NH",0.98,(30,15,60,24),(0.97,)*8)])
    Chem.SanitizeMol(mol)
    assert Chem.MolToSmiles(mol) == "CNCCNC"
    assert len(atoms) == mol.GetNumAtoms() and len(bonds) == mol.GetNumBonds()


def test_projection_ink_evidence():
    from PIL import Image, ImageDraw, ImageFont
    from ocsr_geometry import projected_crossing_layers
    from ocsr_projection import _printed_label_readings, discard_isolated_punctuation

    candidate = {"atoms": [{"x_px":x,"y_px":y} for x,y in
                           [(20,70),(120,70),(70,20),(70,120)]],
                 "bonds": [{"begin":a,"end":b,"order":order,"stereo":0}
                           for a,b,order in [(0,1,1),(2,3,1),(0,2,2),(1,3,2)]]}
    for gap in (0,12):
        paper = Image.new("RGB",(144,144),"white")
        ink = ImageDraw.Draw(paper)
        ink.line((20,70,120,70),fill="black",width=3)
        ink.line((70,20,70,70-gap),fill="black",width=3)
        ink.line((70,70+gap,70,120),fill="black",width=3)
        assert projected_crossing_layers(paper,candidate) == ([((0,1),(2,3))] if gap else [])
    paper = Image.new("RGB",(150,58),"white")
    try:
        font = ImageFont.truetype("times.ttf",29)
    except OSError:
        font = ImageFont.truetype("DejaVuSerif.ttf",29)
    ink = ImageDraw.Draw(paper)
    ink.text((25,4),"MgBr",font=font,fill="black")
    assert any(text=="MgBr" and confidence>.72 for text,confidence,*_ in _printed_label_readings(paper))
    from ocsr_projection import _branch_formula
    assert _branch_formula("Me") == "C"
    assert _branch_formula("OR4") == _branch_formula("R4O") == "O[4*]"
    assert _branch_formula("OR0") is None
    butyl_tin = Chem.MolFromSmiles(_branch_formula("Bu3Sn"))
    assert butyl_tin.GetAtomWithIdx(0).GetSymbol() == "Sn"
    assert not any(a.IsInRing() or (a.GetAtomicNum()==6 and a.GetDegree()>2) for a in butyl_tin.GetAtoms())
    # A visible trialkyltin abbreviation may replace three decoded alkyl arms.
    # Branching, rings and isotope-labelled arms prevent that replacement.
    from ocsr_projection import _linear_alkyl_branch
    mixed = Chem.MolFromSmiles("CCCC[Sn](C(C)C)(C1CC1)C[13CH3]")
    center = next(a for a in mixed.GetAtoms() if a.GetAtomicNum()==50)
    assert sorted(len(_linear_alkyl_branch(center,n)) for n in center.GetNeighbors()) == [0,0,0,4]

    # A salt counterion or numbered R group must survive punctuation removal.
    mol = Chem.MolFromSmiles("CCl.[Na+].[2*]")
    tokens = [{"atom_symbol":a.GetSymbol()} for a in mol.GetAtoms()]
    raw = {"molfile":Chem.MolToMolBlock(mol),"atoms":tokens,"bonds":[{"endpoint_atoms":[0,1]}]}
    assert discard_isolated_punctuation(raw) is raw


def test_model_wedge_over_printed_wave():
    from PIL import Image, ImageDraw
    from rdkit.Chem import rdDepictor
    from ocsr_service import crop_white_box
    from ocsr_projection import restore_source_waves
    import numpy as np

    mol = Chem.MolFromSmiles("F[C@H](Cl)Br")
    rdDepictor.Compute2DCoords(mol)
    block = Chem.MolToMolBlock(mol)
    xy = mol.GetConformer().GetPositions()[:,:2] * [40,-40] + [100,100]
    bonds = []
    for line in block.splitlines()[4+mol.GetNumAtoms():4+mol.GetNumAtoms()+mol.GetNumBonds()]:
        i,j = int(line[:3])-1,int(line[3:6])-1
        kind = {"1":"solid wedge","6":"dashed wedge"}.get(line[9:12].strip(),"single")
        bonds.append(dict(endpoint_atoms=[i,j],bond_type=kind))
    for wave in (False, True):
        paper = Image.new("RGB",(205,205),"white")
        draw = ImageDraw.Draw(paper)
        for bond in bonds:
            i,j=bond["endpoint_atoms"]
            vec=xy[j]-xy[i]
            t=np.linspace(0,1,101)
            line=xy[i]+t[:,None]*vec
            if wave and bond["bond_type"]!="single":
                line+=(.06*np.sin(2*np.pi*4*t))[:,None]*np.array([-vec[1],vec[0]])
            draw.line([tuple(p) for p in line],fill="black",width=2)
        l,t,r,b=crop_white_box(paper)
        atoms=[dict(atom_symbol=a.GetSymbol(), x=(x-l+5)/(r-l+10),y=(y-t+5)/(b-t+10))
               for a,(x,y) in zip(mol.GetAtoms(),xy)]
        raw=dict(atoms=atoms,bonds=bonds,molfile=block)
        repaired=restore_source_waves(raw,paper)
        if wave:
            assert len(repaired.get("_wavy_pairs",()))==1
            assert Chem.MolToSmiles(Chem.MolFromMolBlock(repaired["molfile"]))=="FC(Cl)Br"
        else:
            assert repaired is raw



def test_verified_wavy_review_selection():
    """The current projection endpoint uses the geometry worker directly."""
    import tempfile
    from unittest.mock import patch
    from PIL import Image, ImageDraw
    import ocsr_geometry as g

    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        path = folder / "wave.png"
        image = Image.new("RGB", (220, 120), "white")
        ImageDraw.Draw(image).line([(30, 80), (110, 32), (190, 80)], "black", 2)
        image.save(path)
        request = ET.Element("request", op="recognize", backend="projection",
                             page_image=str(path), crop_w="220", crop_h="120")
        for review, verified in ((g.WAVE_REVIEW, True), ("extra ambiguity", False)):
            edges = g.Bonds([(0, 1, 1), (1, 2, 1)], {})
            edges.review = review
            graph = ([("C", 36, 86), ("C", 116, 38), ("C", 196, 86)], edges, 93.)
            with patch.object(g, "graph_with_coordination", return_value=graph), \
                 patch.object(g, "wavy_single_bonds", return_value=[(0, 1)]):
                reply = dispatch(None, request, folder, folder / "records")
            assert (reply.get("verified_wave") == "1") == verified
            assert reply.get("insertable") == "0"
            assert 'Display="Wavy"' in Path(reply.get("cdxml")).read_text(encoding="utf8")


def test_raster_and_contrast():
    import numpy as np
    from PIL import Image, ImageDraw
    import ocsr_geometry as g

    for paper, stroke in [(35, 242), (166, 27), (237, 160), (255, 181)]:
        image = Image.new("RGB", (210, 138), (paper,) * 3)
        ImageDraw.Draw(image).line((25, 97, 166, 42), fill=(stroke,) * 3, width=3)
        source = np.asarray(image).copy()
        balanced = g.normalize_paper(image)
        assert np.array_equal(np.asarray(balanced)[:, :, 0] < 128, source[:, :, 0] == stroke)
        assert np.array_equal(source, np.asarray(image))
    white = Image.new("RGB", (1400, 800), "white")
    ImageDraw.Draw(white).line((22, 50, 1350, 50), fill="black")
    assert g.normalize_paper(white) is white
    for bg in ("black", "white", "gray"):
        blank = Image.new("RGB", (70, 50), bg)
        assert g.normalize_paper(blank) is blank
    noisy = np.random.default_rng(41).integers(0, 256, (69, 105, 3), dtype=np.uint8)
    im = Image.fromarray(noisy)
    assert g.normalize_paper(im) is im
    token = g._raster.set(())
    try:
        gray = g._min_channel(im)
        assert np.array_equal(gray, noisy.min(axis=2))
        assert g._min_channel(im) is gray and not gray.flags.writeable
        assert g._min_channel(white).shape == (800, 1400)
    finally:
        g._raster.reset(token)
    im.putpixel((0, 0), (5, 6, 7))
    assert g._min_channel(im)[0, 0] == 5


def test_small_label_checks():
    from ocsr_geometry import Bonds, _label_upgrade
    import numpy as np

    old = [("C", 5, 10), ("C", 25, 10), ("N", 45, 10)]
    edges = Bonds([(0, 1, 1), (1, 2, 1)], {})
    scale = np.array([2.5, 2.5])
    scaled = [(s, (x+.5)*2.5-.5, (y+.5)*2.5-.5) for s, x, y in old]
    scaled[0] = ("O", *scaled[0][1:])
    def check(pts, bonds):
        return _label_upgrade((old, edges, 20), (pts, bonds, 50), scale)
    assert check(scaled, edges)
    assert not check(scaled, Bonds([(0, 1, 1), (0, 2, 1)], {}))
    assert not check([scaled[0], scaled[0], scaled[2]], edges)
    assert not check([*scaled[:2], ("C", *scaled[2][1:])], edges)


def test_straight_ring_links():
    from PIL import Image, ImageDraw
    from ocsr_geometry import Bonds, straight_ring_spans
    import math

    for bend, gap in ((0, False), (15, False), (0, True)):
        image = Image.new("RGB", (360, 180), "white")
        draw = ImageDraw.Draw(image)
        nodes, edges = [], Bonds([], {})
        for start, x, sign in [(0, 80, 1), (6, 280, -1)]:
            for k in range(6):
                angle = math.pi*k/3
                nodes.append(("C", x+sign*50*math.cos(angle), 90+50*math.sin(angle)))
                edges.append((start+k, start+(k+1)%6, 2 if k%2 == 0 else 1))
        nodes.append(("C", 162, 90+bend))
        edges.extend([(0, 12, 1), (6, 12, 1)])
        for i, j, _ in edges:
            draw.line((nodes[i][1:], nodes[j][1:]), fill="black", width=2)
        if gap:
            draw.rectangle((160, 85, 170, 95), fill="white")
        straight_ring_spans(image, (nodes, edges, 50))
        assert ((0, 6, 1) in edges) == (not gap and not bend)


def test_compressed_carbonyl():
    from PIL import Image, ImageDraw
    from ocsr_geometry import Bonds, compressed_carbonyl
    for rails, oxygen in ((2, True), (1, True), (2, False)):
        im = Image.new("RGB", (160, 160), "white")
        draw = ImageDraw.Draw(im)
        draw.line([(34, 30), (80, 62), (123, 55)], "black", 3)
        for x in ([76, 84] if rails == 2 else [80]):
            draw.line([(x, 62), (x, 73)], "red", 3)
        if oxygen:
            draw.ellipse((69, 76, 91, 101), outline="red", width=3)
        nodes = [("C", 34, 30), ("C", 80, 62), ("N", 123, 55)]
        nodes.extend(("C", 12*k, 150) for k in range(9))
        edges = Bonds([(0, 1, 1), (1, 2, 1)], {})
        compressed_carbonyl(im, (nodes, edges, 60.))
        assert ((1, 12, 2) in edges) == (rails == 2 and oxygen)


def test_directed_coordination_export():
    from ocsr_service import build_candidate, build_cdxml, parse_molblock, retain_chelate_geometry
    from ocsr_projection import merge_overlapping_predictions
    from PIL import Image
    from ocsr_service import _atom_compatible
    from xml.etree import ElementTree as ET

    # A printed Y stored as an alias is a generic site. Element 39 in the
    # connection table is real yttrium, even when the label looks identical.
    variable = {"element":0, "alias":"Y"}
    assert _atom_compatible({"atom_symbol":"[Y]"}, variable)
    assert not _atom_compatible({"atom_symbol":"[V]"}, variable)
    assert _atom_compatible({"atom_symbol":"[Y]"}, {"element":39})
    def labelled_element(element, alias):
        return {"element":element, "alias":alias, "model_symbol":"[Y]",
                "x_px":10., "y_px":10., "isotope":0, "charge":0}
    for element,alias in ((0,"Y"),(39,"")):
        encoded = build_cdxml({"atoms":[labelled_element(element,alias)],"bonds":[]})
        node = ET.fromstring(encoded).find(".//n")
        if alias:
            assert node.get("Element") is None and node.findtext("t/s") == alias
        mol, = Chem.MolsFromCDXML(encoded)
        assert mol.GetAtomWithIdx(0).GetAtomicNum() == element

    mol = Chem.MolFromSmiles("N->[Cu+2]<-N")
    block = Chem.MolToMolBlock(mol, forceV3000=True)
    parsed = parse_molblock(block)
    assert [(b["begin"], b["end"], b["order"]) for b in parsed["bonds"]] == [(0, 1, 9), (2, 1, 9)]
    atoms = [dict(atom_symbol=a.GetSymbol(), x=0.2 + a.GetIdx()*0.3, y=0.5) for a in mol.GetAtoms()]
    mapping = {"model_to_molfile": list(range(3)), "molfile_to_model": list(range(3))}
    candidate = build_candidate(parsed, atoms, [], (120, 60), (5, 5, 115, 55), mapping)
    xml = build_cdxml(candidate)
    back, = Chem.MolsFromCDXML(xml)
    assert Chem.MolToSmiles(back) == Chem.MolToSmiles(mol)
    for b in back.GetBonds():
        assert b.GetEndAtom().GetSymbol() == "Cu" and b.GetBondType() == Chem.BondType.DATIVE

    substituent = Chem.MolFromSmiles("[3*]CN->[Cu+]")
    numbered = parse_molblock(Chem.MolToMolBlock(substituent,forceV3000=True))
    assert numbered["atoms"][0]["element"] == 0 and numbered["atoms"][0]["isotope"] == 3
    unresolved = Chem.MolFromSmiles("*CN->[Cu+]")
    try:
        parse_molblock(Chem.MolToMolBlock(unresolved,forceV3000=True))
    except ValueError:
        pass
    else:
        raise AssertionError("An unlabelled V3000 query must remain unresolved")

    block = Chem.MolToMolBlock(unresolved, forceV3000=True)
    source = Chem.MolFromMolBlock(block,sanitize=False,removeHs=False)
    xy = source.GetConformer().GetPositions()
    prediction = dict(atoms=[dict(atom_symbol="[Y]" if not a.GetAtomicNum() else a.GetSymbol(),
                                  x=xy[i,0]/10, y=-xy[i,1]/10, confidence=.95)
                             for i,a in enumerate(source.GetAtoms())],
                      bonds=[dict(endpoint_atoms=[b.GetBeginAtomIdx(),b.GetEndAtomIdx()])
                             for b in source.GetBonds()])
    restored = parse_molblock(block, prediction=prediction)
    assert restored["atoms"][0]["alias"]=="Y" and restored["atoms"][0]["element"]==0
    prediction["atoms"][0]["x"] += .1
    try:
        parse_molblock(block, prediction=prediction)
    except ValueError:
        pass
    else:
        raise AssertionError("Mismatched token positions cannot assign an alias")


    external_alkene = Chem.MolToMolBlock(Chem.MolFromSmiles("C/C=C/CN->[Cu+]"), forceV3000=True)
    assert retain_chelate_geometry(external_alkene) == external_alkene
    from ocsr_projection import _ligand_signature
    # A small chelate fixes its internal double bond. An external alkene
    # retains its separately specified geometry during ligand expansion.
    chelate = "CC(C)(C)c1cc2c(c(C(C)(C)C)c1)O[Co]13(I)<-N(=C2)c2ccccc2/N->1=C/c1cc(C(C)(C)C)cc(C(C)(C)C)c1O3"
    free = chelate.replace("/N->1=C/", "N->1=C")
    assert _ligand_signature(Chem.MolFromSmiles(chelate)) == _ligand_signature(Chem.MolFromSmiles(free))
    assert _ligand_signature(Chem.MolFromSmiles(chelate+".F/C=C/F")) != _ligand_signature(Chem.MolFromSmiles(free+r".F/C=C\F"))

    # A valid organic projection with coincident screen positions stays intact.
    organic = Chem.MolFromSmiles("C1CC2CCC1C2")
    raw = {"molfile": Chem.MolToMolBlock(organic), "atoms": [
        {"x": 0.5, "y": 0.5, "atom_symbol": "C"} for a in organic.GetAtoms()]}
    assert merge_overlapping_predictions(raw, Image.new("RGB",(100,100))) is raw


def test_repeated_fragment_positions():
    from ocsr_projection import discard_repeated_fragment
    mol = Chem.MolFromSmiles("CCO.CCO")
    tokens = [{"atom_symbol": a.GetSymbol(), "x": .2 + .1 * (a.GetIdx() % 3), "y": .5}
              for a in mol.GetAtoms()]
    raw = {"molfile": Chem.MolToMolBlock(mol), "atoms": tokens,
           "bonds": [{"endpoint_atoms": [b.GetBeginAtomIdx(), b.GetEndAtomIdx()],
                      "bond_type": "single"} for b in mol.GetBonds()]}
    assert discard_repeated_fragment(raw)["smiles"] == "CCO"
    # Two genuinely separate molecules can have the same chemistry.
    placed = dict(raw, atoms=[dict(a, y=a["y"] + (.2 if i >= 3 else 0))
                              for i, a in enumerate(tokens)])
    assert discard_repeated_fragment(placed) is placed


def test_closed_margin_and_crossed_rails():
    import numpy as np
    from PIL import Image, ImageDraw
    from ocsr_geometry import cut_edges
    from ocsr_projection import crossed_rails
    image = Image.new("RGB", (145, 84), "white")
    draw = ImageDraw.Draw(image)
    nodes, edges = [], []
    for x in (35, 106):
        ring = [(x, 6), (x+18, 24), (x, 42), (x-18, 24)]
        j = len(nodes)
        nodes.extend(("C", a, b) for a,b in ring)
        edges.extend((j+k, j+(k+1)%4, 1) for k in range(4))
        draw.line(ring+[ring[0]], fill="black", width=2)
    assert cut_edges(image, 25.)
    assert not cut_edges(image, 25., nodes, edges)
    draw.line((71, 6, 71, 32), fill="black", width=2)
    assert cut_edges(image, 25., nodes, edges)
    points = np.array([[10., 32.], [70., 32.]])
    crossed = Image.new("RGB", (80, 64), "white")
    ink = ImageDraw.Draw(crossed)
    ink.line((10, 26, 70, 38), fill="black", width=2)
    ink.line((10, 38, 70, 26), fill="black", width=2)
    assert crossed_rails(crossed, points, 0, 1)
    parallel = Image.new("RGB", crossed.size, "white")
    ink = ImageDraw.Draw(parallel)
    for y in (28, 36):
        ink.line((10, y, 70, y), fill="black", width=2)
    assert not crossed_rails(parallel, points, 0, 1)


def run(folder):
    test_raster_and_contrast()
    test_small_label_checks()
    test_straight_ring_links()
    test_compressed_carbonyl()
    test_closed_margin_and_crossed_rails()
    test_repeated_fragment_positions()
    test_directed_coordination_export()
    test_model_wedge_over_printed_wave()
    test_verified_wavy_review_selection()
    test_triangle_interior()
    test_bridge_edges_at_letters_and_margins()
    test_counted_coordination_bracket()
    test_printed_coordination_groups()
    test_projection_ink_evidence()
    test_projected_cage_and_coordination()
    test_printed_depiction()
    test_terminal_marks_and_wavy_bonds()
    test_stacked_hydrogen_and_r_subscript()
    test_extended_silicon_oxygen_stroke()
    test_bonds_ending_before_printed_nitrogen()
    test_overlapping_bond_strokes()
    test_printed_terminal_and_bridged_bond()
    test_overlapping_bond_endpoints()
    test_optical_evidence()
    test_topology_evidence()
    test_stroke_repairs()
    test_iodine_and_wedge()
    test_chain_repeats()
    test_printed_endpoints()
    test_print_and_stereo()
    test_small_print()
    test_large_drawing_details()
    test_stroke_recovery()
    folder.mkdir(exist_ok=True)
    cases=['C'*112,'C'+'Oc1ccc(CC(=O)OCC)cc1'*9,'C'+'CC(C)C(=O)NCCO'*16,
        'C'+'c1ccc(-c2ccccc2)cc1'*10,'C'+'CC(Cl)CC(F)CC(Br)O'*12,
        'C'+'CC(C#N)CC(=O)O'*17,'C'+'Cc1ccc2ccccc2c1O'*10,
        'C'+'CC(S)C(=O)NCC(O)C'*12,
        Chem.MolToSmiles(Chem.MolFromSequence('AGVLFMSQETNYDFKAW'),isomericSmiles=False)]
    failures=[]
    for i,sm in enumerate(cases):
        m=Chem.MolFromSmiles(sm)
        expected=Chem.MolToSmiles(m,isomericSmiles=False)
        Chem.Kekulize(m,clearAromaticFlags=True)
        w,h=5400,1250
        if i==8:rdCoordGen.AddCoords(m);w,h=3600,2200
        d=rdMolDraw2D.MolDraw2DCairo(w,h);d.drawOptions().bondLineWidth=2.4
        d.DrawMolecule(m);d.FinishDrawing()
        file=folder/f'{i}.png';file.write_bytes(d.GetDrawingText())
        t=time.perf_counter()
        req=ET.Element('request',op='recognize',backend='geometry',page_image=str(file),crop_w=str(w),crop_h=str(h))
        res=dispatch(None,req,folder,folder/'records')
        xml=Path(res.get('cdxml')).read_bytes();(folder/f'{i}.cdxml').write_bytes(xml)
        parsed=Chem.MolsFromCDXML(xml.decode())
        exact=len(parsed)==1 and Chem.MolToSmiles(parsed[0],isomericSmiles=False)==expected
        print(i,res.get('atoms'),res.get('bonds'),exact,round(time.perf_counter()-t,2),flush=True)
        if not exact:failures.append(i)
    assert 'torch' not in sys.modules and not failures,failures
if __name__=='__main__':run(Path(sys.argv[1]).resolve())
