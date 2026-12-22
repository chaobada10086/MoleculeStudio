"""Local contours and compact OpenCV stroke detectors for clean skeletal drawings."""
import time
from threading import Lock
from contextvars import ContextVar

_net_lock = Lock()
from functools import lru_cache
import cv2
import numpy as np
from PIL import Image,ImageFont,ImageDraw
from rdkit import Chem

# Keep only the current immutable raster during one recognition. Alternate
# scales and cleaned crops are distinct images. Never cache across requests.
_raster = ContextVar("ocsr_raster", default=None)


def _min_channel(im):
    entry = _raster.get()
    if entry and entry[0] is im:
        return entry[1]
    rgb = np.asarray(im if im.mode == "RGB" else im.convert("RGB"))
    gray = cv2.extractChannel(rgb, 0)
    for channel in (1, 2):
        cv2.min(gray, cv2.extractChannel(rgb, channel), dst=gray)
    gray.flags.writeable = False
    if entry is not None:
        _raster.set((im, gray))
    return gray


def glyph(a):
    y,x=np.nonzero(a)
    a=a[y.min():y.max()+1,x.min():x.max()+1]
    return cv2.resize(a.astype(np.float32),(24,32),interpolation=cv2.INTER_AREA),a.shape[1]/a.shape[0]

@lru_cache(None)
def templates():
    rows=[]
    for name in ('arial.ttf','arialbd.ttf','calibri.ttf','times.ttf','DejaVuSans.ttf'):
        try:font=ImageFont.truetype(name,64)
        except OSError:continue
        for ch in 'ONHSCFPBr':
            im=Image.new('L',(96,96));ImageDraw.Draw(im).text((2,0),ch,font=font,fill=255)
            a,r=glyph(np.array(im)>100);rows.append((ch,a,r))
    return rows

def margin_text(stats, shape, L):
    """Exclude long, detached caption rows at the top or bottom of a drawing."""
    out = np.zeros(len(stats),bool)
    if L<28 or len(stats)<50:
        return out
    x,y,w,h,_ = stats.T
    for at_margin in (y+h<1.1*L,y>shape[0]-1.1*L):
        ids = np.flatnonzero(at_margin & (h>.15*L)&(h<.65*L)&(w<.63*L))
        ids = ids[np.argsort(x[ids])]
        if len(ids)<9:
            continue
        breaks = np.where(x[ids[1:]]-(x+w)[ids[:-1]]>.34*L)[0]+1
        for run in np.split(ids,breaks):
            if len(run)<9 or np.ptp((y+h*.5)[run])>.24*L:
                continue
            left,right = x[run].min(),(x+w)[run].max()
            top,bottom = y[run].min(),(y+h)[run].max()
            if right-left<2.65*L:
                continue
            inside = (x>=left)&(x+w<=right)&(y>=top-.14*L)&(y+h<=bottom+.14*L)
            near = (x+w>left-.32*L)&(x<right+.32*L)&(y+h>top-.32*L)&(y<bottom+.32*L)
            if not (near & ~inside)[1:].any():
                out |= inside
    return out

def review_geometry(nodes, edges, labels, live, gray, L):
    """Keep a preview but flag strong evidence of a broken or incomplete drawing."""
    if len(nodes)<8:
        return ''
    pos = np.asarray([n[1:] for n in nodes])
    lengths = np.array([np.linalg.norm(pos[i]-pos[j]) for i,j,_ in edges])
    median = np.median(lengths)
    if np.median(abs(lengths-median))<.12*median:
        if lengths.min()<.49*median:
            return '存在明显短于同图其他键的键线，可能把交叉线或文字识别成了原子。'
    for i,(p,ch,h,score) in enumerate(labels):
        if i in live or not .21*median<h<.72*median:
            continue
        distance = np.linalg.norm(pos-p,axis=1).min()
        if score>=.75 and ch in ('N','O','F','Cl','Br','S','P','I') and .64*median<distance<1.45*median:
            return '检测到未能连接到结构的元素标记 '+ch+'，可能遗漏了一个原子。'
        # A disconnected letter with a superscript minus may be a counterion.
        if distance>1.5*median:
            x,y = p.astype(int)
            ink = gray[max(0,y-int(h)):max(0,y-int(.24*h)),x+int(.46*h):x+int(1.28*h)]<175
            if ink.size and ink.any():
                _,_,w,d = cv2.boundingRect(ink.astype('uint8'))
                if .30*h<w<.77*h and d<.19*h and ink.sum()>.74*w*d:
                    return '选区中存在疑似未识别的独立带电组分。'
    return ''



def letters(mask,L):
    n,cc,stats,_=cv2.connectedComponentsWithStats(mask)
    thin_r=[]
    labels=[];removed=margin_text(stats,mask.shape,L)
    for i,(x,y,w,h,area) in enumerate(stats[1:],1):
        if removed[i]:continue
        if .13*L<h<.84*L and 1.40*h<w<2.65*h:
            # Serif N and H sometimes touch at a single pixel.
            tile=cc[y:y+h,x:x+w]==i
            cut=min(range(int(w*.39),int(w*.61)+1),key=lambda k:tile[:,k].sum()+.1*abs(k-w/2))
            pair=[]
            for start,end in ((0,cut),(cut,w)):
                if not tile[:,start:end].any():break
                a,r=glyph(tile[:,start:end])
                scores=[(np.minimum(a,b).sum()/np.maximum(a,b).sum()-.1*abs(r-q),ch) for ch,b,q in templates()]
                if not scores:break
                score,ch=max(scores)
                if score<.34:break
                pair.append([np.array([x+(start+end)*.5,y+h*.5]),ch,h,score])
            if len(pair)==2 and 'H' in [p[1] for p in pair] and any(p[1] in 'NOS' for p in pair):
                removed[i]=True;labels.extend(pair);continue
        if not (.11*L<h<1.24*L and .22*h<w<1.35*h and .10*w*h<area<.82*w*h):continue
        tile=cc[y:y+h,x:x+w]==i
        # Serif iodine: a centered upright between two full-width caps.
        if .24*L<h<.72*L and .25*h<w<.58*h and h>=10:
            rows = tile.sum(axis=1)
            if (rows[0]>.72*w and rows[-1]>.72*w and
                    rows[h//4:-h//4].max()<=.53*w and tile[:,w//2].all()):
                removed[i]=True
                labels.append([np.array([x+w*.5,y+h*.5]),'I',h,.9])
                continue

        a,r=glyph(tile)
        scores=[(np.minimum(a,b).sum()/np.maximum(a,b).sum()-.12*abs(r-q),ch) for ch,b,q in templates()]
        if not scores:continue
        score,ch=max(scores)
        # Thin serif O often has a poor template overlap. Require a
        # single centered hole and rounded corners before accepting it.
        if score<.60 and .62<r<1.17 and .15*L<h<.76*L:
            tile=(cc[y:y+h,x:x+w]==i).astype('uint8')
            shapes,hierarchy=cv2.findContours(tile,cv2.RETR_CCOMP,cv2.CHAIN_APPROX_SIMPLE)
            if len(shapes)==2 and hierarchy[0,1,3]==0 and cv2.contourArea(shapes[1])>.17*w*h:
                cx,cy,cw,chh=cv2.boundingRect(shapes[1])
                if abs(cx+cw/2-w/2)<.10*w and abs(cy+chh/2-h/2)<.10*h and a[:5,:4].mean()<.28:
                    ch='O';score=.65
        if score<.48:continue
        if h<.32*L and area>=3:
            # A diagonal hatch has almost all its variance along one axis.
            minor,major=np.linalg.eigvalsh(np.cov(np.nonzero(tile)))
            if minor < .13*major:
                if ch=='r':
                    thin_r.append((i,np.array([x+w*.5,y+h*.5]),h))
                continue
        removed[i]=True
        labels.append([np.array([x+w*.5,y+h*.5]),ch,h,score])
    # A slender lowercase r is meaningful only next to a matching B.
    for i,p,h in thin_r:
        for row in labels:
            if row[1]=='B' and .5*row[2]<h<row[2] and 0<p[0]-row[0][0]<1.5*h and abs(p[1]-row[0][1])<.5*h:
                row[1]='Br'
                removed[i]=True
                break
    # A lowered digit after H (e.g. H3C) can resemble a small serif S.
    hydrogens = [(p,h) for p,ch,h,_ in labels if ch=='H']
    labels = [item for item in labels if not (
        item[1] in ('S','B','O') and any(
            .38*h < item[2] < .81*h and .35*h < item[0][0]-p[0] < 1.15*h
            and .28*h < item[0][1]-p[1] < .84*h for p,h in hydrogens))]

    for p,ch,h,_ in labels:
        if ch=='r':
            for item in labels:
                if item[1]=='B' and 0<p[0]-item[0][0]<h*1.5 and abs(p[1]-item[0][1])<h*.5:item[1]='Br'
        if ch=='C':
            for j,(x,y,w,height,area) in enumerate(stats[1:],1):
                if .7*h<height<1.3*h and w<.39*h and .3*h<x-p[0]<.85*h and abs(y+height*.5-p[1])<.2*h:
                    removed[j]=True
                    for item in labels:
                        if item[0] is p:item[1]='Cl'
    return [a for a in labels if a[1] not in ('H','r')],removed[cc]

def touching_letters(gray, height, labels, removed):
    """Recover Cl and N from upright strokes when a bond touches a glyph."""
    ink = (gray<135).astype('uint8')
    vertical = cv2.morphologyEx(ink,cv2.MORPH_OPEN,
                                np.ones((int(.73*height)|1,1),np.uint8))
    _,_,stats,_ = cv2.connectedComponentsWithStats(vertical)
    stems = stats[(stats[:,3]>.78*height)&(stats[:,3]<1.23*height)
                  &(stats[:,2]<.27*height)]
    if len(stems)>1500:
        return
    for row in labels:
        p,ch,h,score=row
        if ch!='C' or score<.65:
            continue
        for x,y,w,d,_ in stems:
            if .4*h<x-p[0]<.79*h and abs(y+d/2-p[1])<.14*h and .88*h<d<1.18*h:
                if not any(np.linalg.norm(q-[x,y+d/2])<.53*h for q,*_ in labels if q is not p):
                    row[1]='Cl'
                    removed[y:y+d,x:x+w]=True
                    break
    for x,y,w,h,_ in stems:
        candidates = stems[(abs(stems[:,1]-y)<.14*h)&(abs(stems[:,3]-h)<.15*h)
                           &(stems[:,0]-x>.42*h)&(stems[:,0]-x<.81*h)]
        for a,b,c,d,_ in candidates:
            top,bottom = min(y,b),max(y+h,b+d)
            p = np.array([(x+a+c)*.5,(top+bottom)*.5])
            if any(np.linalg.norm(q-p)<.46*h for q,*_ in labels):
                continue
            tile,ratio = glyph(ink[top:bottom,x:a+c])
            scores = [(np.minimum(tile,g).sum()/np.maximum(tile,g).sum()-.1*abs(r-ratio),s)
                      for s,g,r in templates()]
            score,ch = max(scores)
            if ch=='N' and score>.72:
                labels.append([p,ch,bottom-top,score])
                removed[max(0,top-1):bottom+1,max(0,x-1):a+c+1]=True


def repair_nitriles(coords, symbols, edges, mask, L):
    """Resolve a continuous C-C-N axis only if the outer two rails start halfway."""
    pos = np.asarray(coords)
    for j,symbol in enumerate(symbols):
        if symbol!='N' or any(j in pair and order==3 for pair,order in edges.items()):
            continue
        delta = pos-pos[j]
        dist = np.linalg.norm(delta,axis=1)
        for i in np.flatnonzero((dist>1.65*L)&(dist<2.85*L)):
            if symbols[i]!='C':
                continue
            d = delta[i]
            unit = d/dist[i]
            normal = np.array([-unit[1],unit[0]])
            spacing = dist[i]/2
            proj = delta@unit/dist[i]
            inner = set(np.flatnonzero((proj>.29)&(proj<.66)&(abs(delta@normal)<.27*spacing)))
            if any(symbols[k]!='C' for k in inner):
                continue
            group = inner|{j}
            pieces = [k for k in edges if group.intersection(k)]
            if not pieces or any(not (group|{i}).issuperset(k) for k in pieces):
                continue
            t = np.r_[np.linspace(.23,.43,12),np.linspace(.60,.88,12)]
            axis = pos[j]+t[:,None]*d
            offsets = np.arange(-.27*spacing,.27*spacing,.5)
            xy = np.rint(axis[:,None,:]+offsets[:,None]*normal).astype(int)
            ink = mask[xy[:,:,1].clip(0,mask.shape[0]-1),xy[:,:,0].clip(0,mask.shape[1]-1)]
            runs = np.count_nonzero(np.diff(ink.astype(int),axis=1)==1,axis=1)
            if ink[:,[0,-1]].any() or (runs[:12]==3).sum()<11 or (runs[12:]==1).sum()<11:
                continue
            if np.max(abs(ink@offsets)/np.maximum(1,ink.sum(axis=1)))>.075*spacing:
                continue
            for pair in pieces:
                del edges[pair]
            mid = pos[j]+.5*d
            if inner:
                center = min(inner)
                coords[center] = pos[center] = mid
            else:
                center = len(coords)
                coords.append(mid)
                symbols.append('C')
            edges[tuple(sorted((center,j)))]=3
            edges[tuple(sorted((center,int(i))))]=1
            break


def recover_letters(gray, L, labels, removed):
    """Separate antialiased bond/letter contacts using the darker ink cores."""
    reliable = [h for _,s,h,q in labels if q>.68 and .22*L<h<.85*L]
    if len(reliable)<4:
        return labels,removed
    height = np.median(reliable)
    if height<10:
        return labels,removed
    # Oblique bars in a hashed wedge may individually resemble tiny letters.
    labels = [row for row in labels if row[2]>.58*height or row[3]>.72]
    low, cores = letters((gray<90).astype('uint8'),L)
    for p,ch,h,score in low:
        if score<.62 or not .74*height<h<1.24*height:
            continue
        close = [row for row in labels if np.linalg.norm(row[0]-p)<.48*h]
        if close:
            if (ch,close[0][1]) in (('Cl','C'),('Br','B')):
                close[0][1]=ch
            else:
                continue
        else:
            labels.append([p,ch,h,score])
        x,y = p.astype(int)
        box = np.s_[max(0,y-h):y+h+1,max(0,x-h):x+h+1]
        removed[box] |= cv2.dilate(cores[box].astype('uint8'),np.ones((3,3),np.uint8)).astype(bool)
    touching_letters(gray,height,labels,removed)
    return labels,removed

def restore_ring_rails(coords, symbols, edges, stereo, mask, L):
    """Look for a missed thin second rail only along a five/six-membered ring."""
    adj = [set() for _ in coords]
    val = np.zeros(len(coords),int)
    for (a,b),o in edges.items():
        adj[a].add(b)
        adj[b].add(a)
        val[a]+=o
        val[b]+=o
    ink = mask*255
    for key,o in edges.items():
        if o!=1 or key in stereo or any(symbols[k]!='C' or val[k]!=len(adj[k])
                                         or not 2<=val[k]<=3 for k in key):
            continue
        i,j = key
        visited = {i}
        front = adj[i]-{j}
        for steps in range(2,6):
            visited.update(front)
            front = set().union(*(adj[k] for k in front))-visited
            if j in front:
                break
        if j not in front or steps<4:
            continue
        d = coords[j]-coords[i]
        length = np.linalg.norm(d)
        if not .73*L<length<1.45*L:
            continue
        normal = np.array([-d[1],d[0]])/length
        axis = coords[i]+np.linspace(.24,.76,32)[:,None]*d
        offsets = np.arange(-.23*length,.23*length,.5)
        xy = (axis[:,None,:]+offsets[:,None]*normal).astype('float32')
        profile = cv2.remap(ink,xy,None,cv2.INTER_LINEAR)>55
        starts = np.diff(profile.astype(int),axis=1)==1
        good = (starts.sum(axis=1)==2)&~profile[:,[0,-1]].any(axis=1)
        if good.sum()<29:
            continue
        locations = offsets[np.where(starts[good])[1]].reshape(-1,2)
        sep = locations[:,1]-locations[:,0]
        if (.066*length<np.median(sep)<.205*length and sep.std()<.021*length
                and locations.std(axis=0).max()<.045*length):
            edges[key]=2
            val[i]+=1
            val[j]+=1


def recover_tapers(coords, symbols, edges, stereo, gray, L):
    """Measure a solid wedge's ink mass where rounding hid the narrow tip."""
    degree = np.bincount([k for pair in edges for k in pair],minlength=len(coords))
    for key,order in edges.items():
        if order!=1 or key in stereo:
            continue
        for a,b in (key,key[::-1]):
            if symbols[a]!='C' or degree[a]<3:
                continue
            d = coords[b]-coords[a]
            length = np.linalg.norm(d)
            if not .74*L<length<1.58*L:
                continue
            normal = np.array([-d[1],d[0]])/length
            steps = np.linspace(.18,.78 if symbols[b]=='C' else .56,28)
            axis = coords[a]+steps[:,None]*d
            off = np.arange(-.23*length,.23*length,.5)
            xy = (axis[:,None,:]+off[:,None]*normal).astype('float32')
            ink = 1.-cv2.remap(gray,xy,None,cv2.INTER_LINEAR,borderMode=cv2.BORDER_CONSTANT,borderValue=255)/255.
            width = ink.sum(axis=1)*.5
            if width.min()<.38 or ink[:,[0,-1]].max()>.20:
                continue
            start,end = width[:4].mean(),width[-4:].mean()
            if end<max(3,.074*length,1.85*start) or end-start<max(1.7,.043*length):
                continue
            if np.corrcoef(steps,width)[0,1]<.94:
                continue
            if (np.count_nonzero(np.diff((ink>.28).astype(int),axis=1)==1,axis=1)>1).any():
                continue
            if np.max(abs(ink@off)/(2*width))>.12*length:
                continue
            stereo[key]=(a,1)
            break


def trim_hash_artifacts(coords, symbols, edges, stereo, L):
    """Discard a spurious short spur inside an independently detected dashed wedge."""
    degree = np.bincount([a for k in edges for a in k],minlength=len(coords))
    for (a,b),(_,code) in list(stereo.items()):
        if code!=6 or (a,b) not in edges:
            continue
        for i,j in ((a,b),(b,a)):
            d = coords[j]-coords[i]
            for pair in list(edges):
                if i not in pair or j in pair:
                    continue
                k = sum(pair)-i
                if degree[k]!=1 or symbols[k]!='C':
                    continue
                delta = coords[k]-coords[i]
                t = delta@d/(d@d)
                if .20<t<.89 and np.linalg.norm(delta-t*d)<.13*L:
                    del edges[pair]
                    stereo.pop(pair,None)


class Bonds(list):
    def __init__(self,items,stereo):
        super().__init__(items)
        self.stereo=stereo
        self.drawn=set()

def terminal_hashes(coords,symbols,edges,mask,L,stereo):
    """Find isolated transverse bars ending at an implicit methyl carbon."""
    if L<25 or not coords:return
    _,_,stats,mid=cv2.connectedComponentsWithStats(mask)
    size=stats[:,2:4].max(axis=1)
    keep=(size>=1)&(size<.32*L)&(stats[:,4]<.035*L*L)
    pts=mid[keep];width=size[keep]
    if len(pts)<4:return
    pos=np.array(coords)
    adj=[[] for _ in coords]
    for a,b in edges:adj[a].append(b);adj[b].append(a)
    for i,p in enumerate(pos):
        if symbols[i]!='C' or len(adj[i]) not in (2,3):continue
        if any(edges[tuple(sorted((i,j)))]!=1 for j in adj[i]):continue
        delta=pts-p;dist=np.linalg.norm(delta,axis=1)
        for k in np.where((dist>.72*L)&(dist<1.43*L)&(width>=.085*L))[0]:
            u=delta[k]/dist[k];v=np.array([-u[1],u[0]])
            proj=delta@u
            ids=np.where((proj>.05*L)&(proj<1.48*L)&(abs(delta@v)<.055*L))[0]
            if len(ids)<4:continue
            ids=ids[np.argsort(proj[ids])]
            t=proj[ids];w=width[ids]
            if t[0]>.37*L or t[-1]-t[0]<.53*L or w[-1]-w[0]<.054*L:continue
            if np.std(np.diff(t))>.25*np.mean(np.diff(t)) or np.corrcoef(w,t)[0,1]<.88:continue
            d=pos-p
            if np.any((d@u>.20*L)&(d@u<t[-1]+.47*L)&(abs(d@v)<.33*L)):continue
            j=len(coords);coords.append(pts[ids[-1]]);symbols.append('C')
            edges[i,j]=1;stereo[i,j]=(i,6);break

def bridge_hashes(coords, symbols, edges, mask, L, stereo):
    """Recover missed dashed wedges from whole bars (no axial sampling aliasing)."""
    if L < 24 or not coords:
        return
    _, _, stats, centers = cv2.connectedComponentsWithStats(mask)
    size = stats[:,2:4].max(axis=1)
    keep = (size < .34*L) & (stats[:,4] < .04*L*L)
    bars, width = centers[keep], size[keep]
    if len(bars) < 4:
        return
    pos = np.asarray(coords)
    val = np.zeros(len(pos), int)
    for (a,b), order in edges.items():
        val[a] += order
        val[b] += order
    limits = {'C':4, 'N':3, 'O':2, 'F':1, 'Cl':1, 'Br':1}
    for i,p in enumerate(pos):
        if symbols[i]!='C' or val[i] not in (1,2,3) or any(i in k and o>1 for k,o in edges.items()):
            continue
        delta = bars-p
        nearby = np.linalg.norm(delta,axis=1)<1.65*L
        if nearby.sum()<4:
            continue
        d = pos-p
        lengths = np.linalg.norm(d,axis=1)
        for j in np.flatnonzero((lengths>.72*L)&(lengths<1.68*L)):
            key = tuple(sorted((i,int(j))))
            if key in edges or val[j]>=limits.get(symbols[j],0):
                continue
            u = d[j]/lengths[j]
            t = delta[nearby]@u / lengths[j]
            side = delta[nearby]@np.array([-u[1],u[0]]) / L
            ids = np.flatnonzero((t>.02)&(t<.98)&(abs(side)<.095))
            if len(ids)<4:
                continue
            ids = ids[np.argsort(t[ids])]
            x,y = t[ids],width[nearby][ids]/L
            if x[0]>.32 or x[-1]<(.68 if symbols[j]=='C' else .48) or x[-1]-x[0]<.35:
                continue
            if y[-1]-y[0]<.045 or np.corrcoef(x,y)[0,1]<.85:
                continue
            gaps = np.diff(x)
            if gaps.std()>.27*gaps.mean() or np.ptp(side[ids])>.105:
                continue
            edges[key]=1
            if val[i]>=2:
                stereo[key]=(i,6)
            val[i]+=1
            val[j]+=1
            break


def stereobonds(coords,symbols,edges,mask,L):
    """Recognize taper of continuous wedges or repeated transverse bars."""
    stereo={}
    if L<18:return stereo
    pos=np.array(coords)
    degree=np.zeros(len(pos),int)
    for a,b in edges:degree[a]+=1;degree[b]+=1
    visited=set()
    for i,p in enumerate(pos):
        if degree[i]<2 or symbols[i] not in ('C','S','P'):continue
        d=pos-p;norm=np.linalg.norm(d,axis=1)
        for j in np.where((norm>.67*L)&(norm<1.58*L))[0]:
            j=int(j);key=tuple(sorted((i,j)))
            if key in visited or edges.get(key,1)>2:continue
            visited.add(key)
            # A narrow end must have enough neighbours to encode chirality.
            if key in edges and max(degree[i],degree[j])<3:continue
            u=d[j]/norm[j];v=np.array([-u[1],u[0]])
            t=np.linspace(.15 if symbols[i]=='C' else .31,.85 if symbols[j]=='C' else .69,64)
            span=max(5,int(.155*norm[j]))
            axis=p+t[:,None]*d[j]
            offsets=np.arange(-span,span+1)
            xy=np.rint(axis[:,None,:]+offsets[:,None]*v).astype(int)
            ink=mask[xy[:,:,1].clip(0,mask.shape[0]-1),xy[:,:,0].clip(0,mask.shape[1]-1)]
            widths=ink.sum(axis=1).astype(float)
            if np.max(widths)<max(3,.065*norm[j]):continue
            on=widths>=max(1,.012*norm[j])
            starts=np.flatnonzero(np.diff(np.r_[False,on].astype(int))==1)
            stops=np.flatnonzero(np.diff(np.r_[on,False].astype(int))==-1)+1
            dashed=len(starts)>=3 and .16<on.mean()<.92
            if edges.get(key)==2 and not dashed:continue
            if dashed:
                xx=np.array([(a+b-1)/2 for a,b in zip(starts,stops)])
                yy=np.array([widths[a:b].max() for a,b in zip(starts,stops)])
                if xx[-1]-xx[0]<30 or np.std(np.diff(xx))>.40*np.mean(np.diff(xx)):continue
            else:
                if on.mean()<.82 or len(starts)>2:continue
                xx=np.flatnonzero(on);yy=widths[on]
            if np.std(yy)<.65:continue
            trend=np.corrcoef(xx,yy)[0,1]
            if abs(trend)<(.72 if dashed else .80):continue
            if np.ptp(yy)<max(2,.042*norm[j]):continue
            # Reject parallel rails, crossings, off-axis ink and broad labels.
            if (ink[:,0]|ink[:,-1]).mean()>.12:continue
            if not dashed and np.mean(np.count_nonzero(np.diff(ink.astype(int),axis=1)==1,axis=1)>1)>.15:continue
            if abs((ink@offsets).sum()/max(1,ink.sum()))>.065*norm[j]:continue
            narrow=i if trend>0 else j
            if degree[narrow]+(key not in edges)<3:continue
            if key not in edges:
                edges[key]=1;degree[i]+=1;degree[j]+=1
            # A strongly tapered train of bars can alias to two parallel
            # contours. A true double bond has no repeated axial gaps.
            edges[key]=1
            stereo[key]=(narrow,6 if dashed else 1)
    return stereo

def block(nodes,edges,L):
    mol=Chem.RWMol();conf=Chem.Conformer(len(nodes));conf.Set3D(False)
    for i,(symbol,x,y) in enumerate(nodes):
        atom=Chem.Atom(symbol)
        q,iso=getattr(edges,"props",{}).get(i,(0,0))
        atom.SetFormalCharge(q);atom.SetIsotope(iso)
        mol.AddAtom(atom);conf.SetAtomPosition(i,(x*1.5/L,-y*1.5/L,0.))
    for a,b,o in edges:mol.AddBond(int(a),int(b),[None,Chem.BondType.SINGLE,Chem.BondType.DOUBLE,Chem.BondType.TRIPLE][o])
    mol.AddConformer(conf);mol.UpdatePropertyCache(strict=False)
    lines=Chem.MolToMolBlock(mol,kekulize=False).splitlines()
    for j,(a,b,o) in enumerate(edges):
        if o==2 and (a,b) in getattr(edges,'drawn',()):
            k=4+len(nodes)+j
            if lines[k][9:12]=='  3':
                lines[k]=lines[k][:9]+'  0'+lines[k][12:]
        if (a,b) not in edges.stereo:continue
        narrow,code=edges.stereo[a,b]
        k=4+len(nodes)+j
        lines[k]=f'{narrow+1:3d}{a+b-narrow+1:3d}  1{code:3d}'+lines[k][12:]
    return '\n'.join(lines)+'\n'

def contour_graph(im):
    if max(im.size)<=400:
        try:
            fine = fine_graph(im)
            if fine is not None and 10<fine[2]<21:
                return fine
        except (ValueError, RuntimeError, cv2.error):
            pass
    if max(im.size)<=340:
        gray=_min_channel(im)
        x,y,w,h=cv2.boundingRect((gray<215).astype("uint8"))
        if w and h:
            a=cv2.copyMakeBorder(gray[y:y+h,x:x+w],4,4,4,4,cv2.BORDER_CONSTANT,value=255)
            a=cv2.resize(a,None,fx=3,fy=3,interpolation=cv2.INTER_CUBIC)
            # Normalize faint antialiased strokes without enlarging white margins.
            peak=cv2.dilate(255-a,np.ones((9,9),np.uint8))
            a=255-((255-a).astype(np.float32)*255/np.maximum(peak,75)).astype(np.uint8)
            nodes,edges,L=_graph(Image.fromarray(a))
            return [(s,px/3+x-4,py/3+y-4) for s,px,py in nodes],edges,L/3
    base = _graph(im)
    if len(base[0]) < 60 or base[2] > 36 or im.width * im.height > 900000:
        return base
    return resolution_vote(im, base)

def resolution_vote(im, base):
    """Require repeated agreement on a sanitized graph, including stereo."""
    votes = {}
    def record(result):
        mol = Chem.MolFromMolBlock(block(*result))
        if mol is None:
            return
        key = Chem.MolToSmiles(mol)
        votes.setdefault(key, []).append(result)

    record(base)
    # Tight framing keeps the line detector independent of page margins.
    gray = _min_channel(im)
    x,y,w,h = cv2.boundingRect((gray < 215).astype("uint8"))
    tile = cv2.copyMakeBorder(gray[y:y+h,x:x+w],5,5,5,5,cv2.BORDER_CONSTANT,value=255)
    for scale in (1.25, 1.5, 1.6, 2.0):
        try:
            enlarged = cv2.resize(tile,None,fx=scale,fy=scale,interpolation=cv2.INTER_CUBIC)
            nodes,edges,length = _graph(Image.fromarray(enlarged))
            mapped = [(s,(px+.5)/scale+x-5.5,(py+.5)/scale+y-5.5) for s,px,py in nodes]
            record((mapped,edges,length/scale))
        except (ValueError, RuntimeError, cv2.error):
            continue
    ranked = sorted(votes.values(),key=len,reverse=True)
    if ranked and len(ranked[0]) >= 2 and (len(ranked)==1 or len(ranked[0])>len(ranked[1])):
        return ranked[0][0]
    return base

def join_contours(lines, length, L):
    from ocsr_native import native_join
    result = native_join(lines, length, L)
    if result is None:
        return _python_join_contours(lines, length, L)
    return result


def _python_join_contours(lines, length, L):
    """Reconnect same-side stroke contours interrupted at a crossing."""
    ids = np.flatnonzero((length>.14*L)&(length<.94*L))
    if len(ids)>3000 or not len(ids):
        return lines,length
    unit = (lines[:,1]-lines[:,0])/length[:,None]
    active = np.ones(len(lines), bool)
    for i in ids:
        if not active[i]:
            continue
        u = unit[i]
        v = np.array([-u[1],u[0]])
        p = lines[i,1]
        gap = lines[ids,0]-p
        t = gap@u
        total = length[i]+length[ids]+t
        hits = ids[active[ids] & (unit[ids]@u>.996) & (t>0) & (t<.34*L)
                   & (abs(gap@v)<max(1.4,.027*L)) & (total>.75*L) & (total<1.35*L)]
        if len(hits)!=1:
            continue
        j = hits[0]
        # The gap must straddle a transverse stroke extending to both sides.
        delta = lines-(p+lines[j,0])/2
        side = delta@v
        cross = np.flatnonzero((side.min(axis=1)<-.10*L)&(side.max(axis=1)>.10*L)
                               & (abs(unit@v)>.40))
        if not len(cross):
            continue
        x = delta[cross,0]@u-side[cross,0]*(unit[cross]@u)/(unit[cross]@v)
        if min(abs(x))>.09*L:
            continue
        lines[i,1] = lines[j,1]
        length[i] = np.linalg.norm(lines[i,1]-lines[i,0])
        unit[i] = (lines[i,1]-lines[i,0])/length[i]
        active[j] = False
    return lines[active],length[active]


def drawn_alkenes(nodes, edges, mask, L):
    """Allow coordinate stereo for clear alkenes and imines."""
    pos = np.array([row[1:] for row in nodes])
    adj = [[] for _ in nodes]
    for i,j,o in edges:
        adj[i].append((j,o))
        adj[j].append((i,o))

    def rails(i,j,count):
        d = pos[j]-pos[i]
        length = np.linalg.norm(d)
        if not .72*L < length < 1.48*L:
            return False
        normal = np.array([-d[1],d[0]])/length
        lo = .23 if nodes[i][0]=='C' else .42
        hi = .77 if nodes[j][0]=='C' else .58
        axis = pos[i]+np.linspace(lo,hi,25)[:,None]*d
        span=(.25 if count==2 else .135)*length
        offsets = np.arange(-span,span,.5)
        xy = np.rint(axis[:,None,:]+offsets[:,None]*normal).astype(int)
        ink = mask[xy[:,:,1].clip(0,mask.shape[0]-1),xy[:,:,0].clip(0,mask.shape[1]-1)]
        starts = np.diff(ink.astype(int),axis=1)==1
        reliable=(starts.sum(axis=1)==count)&~ink[:,[0,-1]].any(axis=1)
        if reliable.mean()<.79 or not reliable[10:15].any():
            return False
        starts=starts[reliable]
        # Wavy and crossed strokes must remain unspecified.
        return np.ptp(offsets[np.where(starts)[1]].reshape(-1,count),axis=0).max()<max(3.1,.079*length)

    clear = set()
    for i,j,o in edges:
        if o!=2 or any(nodes[k][0] not in ('C','N') or len(adj[k]) not in (2,3) for k in (i,j)):
            continue
        # A two-coordinate imine carbon can carry an unstated H.
        # Leave ambiguous configurations unspecified.
        if any(nodes[a][0]=='N' and nodes[b][0]=='C' and len(adj[b])<3
               for a,b in ((i,j),(j,i))):
            continue
        if not rails(i,j,2):
            continue
        valid=True
        for a,b in ((i,j),(j,i)):
            sides=[]
            for c,order in adj[a]:
                if c==b:continue
                if order!=1 or (not rails(a,c,1) and tuple(sorted((a,c))) not in getattr(edges,'stereo',{})):
                    valid=False
                    break
                u,v = pos[b]-pos[a],pos[c]-pos[a]
                if not -.91 < u@v/(np.linalg.norm(u)*np.linalg.norm(v)) < -.05:
                    valid=False
                    break
                sides.append(u[0]*v[1]-u[1]*v[0])
            if len(sides)==2 and sides[0]*sides[1]>=0:
                valid=False
        if valid:clear.add((i,j))
    return clear


@lru_cache(32)
def fine_templates(height, fontname):
    """Simulate the blur of small printed glyphs after pixel sampling."""
    try:
        font = ImageFont.truetype(fontname,96)
    except OSError:
        return ()
    out=[]
    cap=font.getbbox('N')
    scale=height/(cap[3]-cap[1])
    for symbol in ('O','N','H','C','S','F','Cl','Br','P','B'):
        img=Image.new('L',(180,150))
        ImageDraw.Draw(img).text((2,0),symbol,fill=255,font=font)
        a=np.asarray(img.crop(img.getbbox()))
        a=cv2.resize(a,None,fx=scale,fy=scale,interpolation=cv2.INTER_AREA)
        a=cv2.copyMakeBorder(a,2,2,2,2,cv2.BORDER_CONSTANT)
        out.append((symbol,cv2.GaussianBlur(a,(7,7),1.25)))
    return out

def fine_matches(ink,height,fontname):
    hits=[]
    for ch,tile in fine_templates(height,fontname):
        h,w=tile.shape
        if h>=ink.shape[0] or w>=ink.shape[1]:continue
        score=cv2.matchTemplate(ink,tile,cv2.TM_CCOEFF_NORMED)
        peaks=(score>.62)&(score==cv2.dilate(score,np.ones((7,7),np.uint8)))
        if np.count_nonzero(peaks)>500:return []
        for y,x in zip(*np.nonzero(peaks)):
            roi=ink[y:y+h,x:x+w]
            peak=roi.max()
            if peak<26:continue
            if (roi[:,3:-3].max(axis=0)>.21*peak).mean()<.76:continue
            if min(roi[0,2:-2].max(),roi[-1,2:-2].max())>.63*peak:continue
            hits.append((float(score[y,x])+(.045 if ch=='Cl' else 0),ch,int(x),int(y),w,h))
    if len(hits)>600:return []
    chosen=[]
    for row in sorted(hits,reverse=True):
        _,ch,x,y,w,h=row
        if any(abs(x+w/2-a-u/2)<.35*(w+u) and abs(y+h/2-b-v/2)<.35*(h+v)
               for _,_,a,b,u,v in chosen):continue
        chosen.append(row)
    return chosen


def recover_fine_orders(coords,symbols,edges,gray,L):
    """Integrate ink along parallel rails to avoid aliasing at any one station."""
    val=np.zeros(len(coords),int)
    for (a,b),o in edges.items():
        val[a]+=o;val[b]+=o
    limits={'C':4,'N':3,'O':2,'S':6,'P':5}
    for key,o in edges.items():
        if any(val[k]>=limits.get(symbols[k],0) for k in key):continue
        a,b=key
        d=coords[b]-coords[a];length=np.linalg.norm(d)
        if not .76*L<length<1.52*L:continue
        offset=np.linspace(-.25,.25,61)
        p=coords[a]+np.linspace(.32,.68,19)[:,None]*d
        xy=(p[:,None,:]+offset[:,None]*[-d[1],d[0]]).astype('float32')
        values=255.-cv2.remap(gray,xy,None,cv2.INTER_LINEAR,borderMode=cv2.BORDER_CONSTANT,borderValue=255)
        profile=values.mean(axis=0)
        peaks=np.flatnonzero((profile[1:-1]>profile[:-2])&(profile[1:-1]>=profile[2:]))+1
        peaks=peaks[profile[peaks]>.48*profile.max()]
        if not o<len(peaks)<=3:continue
        if any(not .071<offset[j]-offset[i]<.20 or
               profile[i:j].min()>.78*min(profile[i],profile[j]) for i,j in zip(peaks,peaks[1:])):
            continue
        inc=len(peaks)-o
        if any(val[k]+inc>limits[symbols[k]] for k in key):continue
        edges[key]+=inc
        val[a]+=inc;val[b]+=inc


def fine_graph(im, level=158):
    gray=_min_channel(im)
    x0,y0,w,h=cv2.boundingRect((gray<237).astype('uint8'))
    if w*h==0 or w*h>100000:return
    src=cv2.copyMakeBorder(255-gray[y0:y0+h,x0:x0+w],4,4,4,4,cv2.BORDER_CONSTANT)
    ink=cv2.resize(src,None,fx=3,fy=3,interpolation=cv2.INTER_CUBIC)
    matches=[]
    for height in (14,15):
        matches.extend(fine_matches(ink,height,'times.ttf'))
    labels=[]
    keep=[]
    for q,ch,x,y,w,h in sorted(matches,reverse=True):
        if q<{'O':.70,'N':.78,'H':.77,'S':.79,'Cl':.77,'C':.78,'F':.86}.get(ch,.86):continue
        p=np.array([x+w*.5,y+h*.5])
        if any(abs(p[0]-a[0])<.34*(w+u) and abs(p[1]-a[1])<.34*(h+v) for a,u,v in keep):
            continue
        keep.append((p,w,h))
        if ch!='H':labels.append([p,ch,h-4,q])
    if not labels or max(row[3] for row in labels)<.86:return
    clean=ink.copy()
    for p,w,h in keep:
        x,y=(p-[.5*w,.5*h]).astype(int)
        clean[y:y+h,x:x+w]=0
    peak=np.percentile(src[src>12],90)
    norm=255-np.minimum(clean.astype(float)*level/peak,255).astype('uint8')
    n,e,L=_graph(Image.fromarray(norm),labels)
    return [(s,(x+.5)/3+x0-4.5,(y+.5)/3+y0-4.5) for s,x,y in n],e,L/3


_ALPHABET = 'O N H C Cl Br S F P I B Me R Si Na K D 2 3 4 5 + t Bu Et Ph Ac U Li Ts Bn Boc Cbz TBS TMS Ms Tf iPr Zn Cu Al Mg Ru Pt Se Sn 6 0 1 7 8 9'.split()

@lru_cache(1)
def glyph_net():
    from pathlib import Path
    path=Path(__file__).with_name('ocsr_glyphs.onnx')
    if not path.is_file():return None
    # readNetFromONNX filename handling is not Unicode-safe in older OpenCV.
    return cv2.dnn.readNetFromONNX(np.frombuffer(path.read_bytes(),np.uint8))

def type_size(ink):
    """Estimate cap height from repeated small disconnected printed shapes."""
    stats=cv2.connectedComponentsWithStats((ink>63).astype('uint8'))[2][1:]
    if not len(stats):return 0
    x,y,w,h,area=stats.T
    eligible=(h>=4)&(h<.27*max(ink.shape))&(w>.36*h)&(w<1.24*h)&(area>.16*h*w)&(area<.83*h*w)
    hs=h[eligible]
    if not len(hs):return 0
    # Vote in overlapping log-scale bins. Suppress single large bond clusters.
    bins=np.geomspace(max(hs.min(),4),max(hs.max(),4),40)
    count=np.array([np.sum((hs>=v*.87)&(hs<=v*1.13)) for v in bins])
    v=bins[np.argmax(count)]
    return float(np.median(hs[(hs>=v*.87)&(hs<=v*1.13)]))

def detect_glyphs(ink,height,minimum=.33):
    net=glyph_net()
    if not net or height<=0:return []
    fac=15./height
    if ink.size*fac**2>2600000:return []
    raster=cv2.resize(ink,None,fx=fac,fy=fac,interpolation=cv2.INTER_AREA if fac<1 else cv2.INTER_CUBIC)
    pad=24
    raster=cv2.copyMakeBorder(raster,pad,pad,pad,pad,cv2.BORDER_CONSTANT)
    found=[]
    for y in range(0,raster.shape[0]-2*pad,400):
        for x in range(0,raster.shape[1]-2*pad,400):
            window=raster[y:y+448,x:x+448]
            a,b,w,h=cv2.boundingRect(window)
            if not w:continue
            ox=max(0,(a-32)//2*2);oy=max(0,(b-32)//2*2)
            view=window[oy:b+h+32,ox:a+w+32]
            with _net_lock:
                net.setInput(view.astype('float32')[None,None,:,:]/255.)
                out=net.forward()[0]
            score=1/(1+np.exp(-out[0].clip(-30,30)))
            mask=(score>minimum)&(cv2.dilate(score,np.ones((3,3),np.uint8))==score)
            for j,i in zip(*np.where(mask)):
                dx,dy,w,h=out[1:5,j,i]
                u,v=ox+i*2+.5+3*dx-pad,oy+j*2+.5+3*dy-pad
                if not (0<=u<min(400,window.shape[1]-2*pad) and 0<=v<min(400,window.shape[0]-2*pad)):continue
                logits=out[5:,j,i]
                k=int(logits.argmax())
                confidence=1/np.exp(logits-logits[k]).sum()
                found.append((_ALPHABET[k],(u+x)/fac,(v+y)/fac,w*16/fac,h*16/fac,
                              float(score[j,i]),float(confidence)))
    return found

def prepare_ink(im):
    a=255-_min_channel(im)
    x,y,w,h=cv2.boundingRect((a>16).astype('uint8'))
    if not w or not h:raise ValueError('未找到清晰笔画')
    src=cv2.copyMakeBorder(a[y:y+h,x:x+w],6,6,6,6,cv2.BORDER_CONSTANT)
    level=max(32,np.percentile(src[src>16],96))
    return np.minimum(src.astype('float32')*(255./level),255).astype('uint8'),x-6,y-6



def ink_labels(im):
    ink,x0,y0=prepare_ink(im)
    height=type_size(ink)
    if not height:height=max(5,min(18,max(ink.shape)/22))
    matches=detect_glyphs(ink,height)
    if height>=9 and not any(r[0] in ('N','O','Cl','F','C') and r[-2]*r[-1]>.7 for r in matches):
        small=detect_glyphs(ink,height/2)
        if sum(r[-2]*r[-1]>.64 for r in small)>sum(r[-2]*r[-1]>.64 for r in matches):
            matches=small
    matches=[r for r in matches if r[-1]*r[-2]>(.29 if r[0] in ('2','3','4') else .43) and min(r[3:5])>0]
    # Closely spaced double rails under a serif O may resemble a narrow H.
    matches=[r for r in matches if not (r[0]=='H' and r[-2]*r[-1]<.69 and r[3]<.68*r[4] and any(
        t[0]=='O' and abs(t[1]-r[1])<.20*r[4] and .78*r[4]<abs(t[2]-r[2])<1.55*r[4] for t in matches))]
    caps=[r[4] for r in matches if r[0] in ('C','N','O','H','F','S','P','Cl','Br') and r[-1]*r[-2]>.56]
    if len(caps)<=2 and height:
        # Short dash trains may outnumber genuine element labels. Retry
        # at the size of larger, compact isolated letters before guessing.
        stats=cv2.connectedComponentsWithStats((ink>70).astype('uint8'))[2][1:]
        big=[h for _,_,w,h,a in stats if 1.42*height<h<3.45*height and .43*h<w<1.15*h and .15*w*h<a<.78*w*h]
        if len(big)>1:
            more=detect_glyphs(ink,float(np.median(big)))
            other=[r[4] for r in more if r[0] in ('C','N','O','H','F','S','P','Cl','Br') and r[-1]*r[-2]>.70]
            if len(other)>=max(2,len(caps)+1):
                matches=[r for r in more if min(r[3:5])>0 and r[-1]*r[-2]>.43]
                caps=other
    if not caps:return ink,x0,y0,0.,Glyphs([])
    height=float(np.median(caps))
    symbols={'N','C','O','H','S','F','P','Cl','Br','Si','B','D','Na','K','I','U','Li','R','Bn','Boc','Cbz','Ts','Ms','Tf','TBS','TMS','iPr','Zn','Cu','Al','Mg','Ru','Pt','Se','Sn','Me','Et','Ph','Ac','t','Bu'}
    keep=[]
    for row in sorted(matches,key=lambda r:-r[-1]*r[-2]):
        ch,x,y,w,h,q,conf=row
        if height<9 and ((ch=='N' and q*conf<.48) or (ch=='S' and q*conf<.56)):continue
        if ch=='N' and height<9 and q*conf<.64:
            x1=max(0,int(x-.53*w));y1=max(0,int(y-.57*h))
            roi=ink[y1:int(y+.57*h+1),x1:int(x+.53*w+1)]
            if roi.size and (roi>.20*max(int(roi.max()),32)).mean()<.38:continue
        if ch=='H':
            if h<.82*height and q*conf<.79:
                aligned=[b-y for t,a,b,*_ in matches if t in ('O','N') and
                         abs(x-a)<.20*height and .76*height<abs(b-y)<1.33*height]
                if aligned and min(aligned)<0<max(aligned):continue
            # Parallel double-bond rails have no horizontal crossbar.
            patch=ink[max(0,int(y-.22*h)):int(y+.22*h+1),
                      max(0,int(x-.17*w)):int(x+.17*w+1)]
            if not patch.size or patch.max()<42:continue
        if ch in ('Na','Zn','Cu','Al','Mg','Ru','Pt','Se','Sn') and q*conf<.82:continue
        if ch=='R' and q*conf<.65:continue
        if ch=='I' and w<.27*h and q*conf<.88:continue
        if ch in symbols:
            if not .68*height<h<1.34*height:continue
            if ch in ('K','I','Na','D','U','Li','Si','Me','B') and q*conf<.63:continue
        elif ch not in tuple('0123456789+'):
            continue
        if any(abs(x-a)<.34*(w+ww) and abs(y-b)<.34*(h+hh) for _,a,b,ww,hh,*_ in keep):
            continue
        keep.append(row)
    selected=[]
    for row in keep:
        ch,x,y,w,h,q,conf=row
        if ch in tuple('0123456789+') and not any(
            s in symbols and .20*height<abs(y-b)<1.08*height and abs(x-a)<1.25*height for s,a,b,*_ in keep):
            continue
        selected.append(row)
    return ink,x0,y0,height,mark_charges(ink,height,selected)

def text_graph(features,level=180):
    ink,x0,y0,height,selected=features
    if not height:raise ValueError('没有可靠文字')
    fac=min(22/height,(2e6/ink.size)**.5)
    tile=cv2.resize(ink,None,fx=fac,fy=fac,interpolation=cv2.INTER_AREA if fac<1 else cv2.INTER_CUBIC)
    labels=[]
    tokens=read_words(features)
    for j,(ch,x,y,w,h,q,conf) in enumerate(selected):
        x,y,w,h=x*fac,y*fac,w*fac,h*fac
        tile[max(0,round(y-h*.54-1)):round(y+h*.54+1),
             max(0,round(x-w*.54-1)):round(x+w*.54+1)]=0
        if j not in tokens:continue
        ch=tokens[j][0]
        if ch=='D':ch='H'
        if ch=='Me':ch='C'
        if ch in ('Cl','Br'):x-=.14*h
        labels.append([np.array([x,y]),ch,h,q*conf])
    norm=255-np.minimum(tile.astype('float32')*(level/255),255).astype('uint8')
    n,e,L=_graph(Image.fromarray(norm),labels,True)
    return expand_printed(([(s,(x+.5)/fac+x0-.5,(y+.5)/fac+y0-.5) for s,x,y in n],e,L/fac),features)


def _python_bonds(lines, length, L, mask, labels):
    vec=(lines[:,1]-lines[:,0])/length[:,None];mid=lines.mean(axis=1)
    used=np.zeros(len(lines),bool);segments=[]
    for i in np.argsort(-length):
        if used[i]:continue
        u=vec[i];v=np.array([-u[1],u[0]]);d=mid-mid[i]
        along=d@u;side=d@v
        ids=np.where(~used & (np.abs(vec@u)>.992) & (abs(side)<.32*L) &
                     (abs(along)<.5*length[i]-.04*length))[0]
        # Two edges of a solid wedge diverge. Treat them as one stroke
        # if they share a tip and have similar lengths.
        options=np.where(~used & (abs(vec@u)>.92)&(abs(vec@u)<=.992)&
                         (abs(side)<.19*L)&(abs(along)<.15*L)&(length>length[i]*.69))[0]
        for k in options:
            ends=lines[k] if vec[k]@u>0 else lines[k,::-1]
            gaps=np.linalg.norm(ends-lines[i],axis=1)
            if gaps.min()<.14*L and gaps.max()<.4*L:
                ids=np.append(ids,k)
                v0=(ends[1]-ends[0])/length[k]+u
                u=v0/np.linalg.norm(v0);v=np.array([-u[1],u[0]])
                along=d@u;side=d@v
                break
        used[ids]=True
        if len(ids)<2 and length[i]<.55*L:continue
        # Count separate ink runs perpendicular to the bond at three stations.
        t=np.arange(side[ids].min()-.045*L,side[ids].max()+.045*L+.5,.5)
        runs=[]
        for f in (-.13,0,.13):
            xy=np.rint(mid[i]+f*length[i]*u+t[:,None]*v).astype(int)
            ink=mask[xy[:,1].clip(0,mask.shape[0]-1),xy[:,0].clip(0,mask.shape[1]-1)]
            runs.append(int(np.count_nonzero(np.diff(np.r_[0,ink,0])==1)))
        order=int(np.median(runs))
        if not 1<=order<=3:continue
        main=ids[length[ids]>=length[i]*.90]
        offset=(side[main].min()+side[main].max())/2
        a=mid[i]+offset*v+np.min(along[main]-length[main]/2)*u
        b=mid[i]+offset*v+np.max(along[main]+length[main]/2)*u
        segments.append((a,b,order))
    if not segments:raise ValueError('未找到可识别的化学键')
    coords=[x[0] for x in labels];symbols=[x[1] for x in labels]
    evidence=[[] for _ in coords];edges={}
    def endpoint(p,q):
        direction=(p-q)/np.linalg.norm(p-q)
        choices=[]
        for j,(center,ch,h,score) in enumerate(labels):
            delta=center-p;forward=delta@direction
            if ch in ('Cl','Br') and p[0]>center[0]:
                # The incoming stroke may stop at the second printed letter.
                right=delta+np.array([.54*h,0.])
                if -.06*L<right@direction<.46*L and abs(right[0]*direction[1]-right[1]*direction[0])<.19*L:
                    choices.append((np.linalg.norm(right)+.1*h,j))
            if (abs(delta[0])<.42*h and abs(delta[1])<.52*h) or -.10*L<forward<.57*L and abs(delta[0]*direction[1]-delta[1]*direction[0])<.21*L:
                choices.append((np.linalg.norm(delta),j))
        if choices:return min(choices)[1]
        if len(coords)>len(labels):
            dist=np.linalg.norm(np.array(coords[len(labels):])-p,axis=1)
            j=dist.argmin()
            if dist[j]<.32*L:
                j+=len(labels);evidence[j].append(p);coords[j]=np.mean(evidence[j],axis=0);return j
        coords.append(p);symbols.append('C');evidence.append([p]);return len(coords)-1
    for a,b,order in segments:
        x,y=endpoint(a,b),endpoint(b,a)
        if x!=y:
            pair=tuple(sorted([x,y]));edges[pair]=max(order,edges.get(pair,0))
    return coords, symbols, edges


def _extract_bonds(lines, length, L, mask, labels):
    from ocsr_native import native_bonds
    result = native_bonds(lines, length, L, mask, labels)
    if result is None:
        return _python_bonds(lines, length, L, mask, labels)
    return result


def _graph(im, fine=None, typed=False):
    # Process at original scale. LSD sees the two edges of each stroke.
    if im.width*im.height>32000000:raise ValueError('选区超过 3200 万像素，请缩小选区')
    gray=_min_channel(im)
    mask=(gray<175).astype('uint8')
    raw=cv2.createLineSegmentDetector(cv2.LSD_REFINE_STD).detect(gray)[0]
    if raw is None:raise ValueError('未找到清晰的键线')
    lines=raw.reshape(-1,2,2).astype(float)
    length=np.linalg.norm(lines[:,1]-lines[:,0],axis=1)
    # Length-weighted median suppresses numerous short glyph strokes.
    idx=np.argsort(length)
    L=float(length[idx[np.searchsorted(np.cumsum(length[idx]),(.78 if typed else .60)*length.sum())]])
    if L<12:raise ValueError('键线过短，请使用更清晰的原图')
    labels,removed=letters(mask,L) if fine is None else (fine,np.zeros(mask.shape,bool))
    if fine is None and L>=28 and len(lines)>32:
        labels,removed=recover_letters(gray,L,labels,removed)
    if labels:
        typical=np.median([x[2] for x in labels])
        L=max(L,1.42*typical)
        if fine is None and len(lines)<400 and L<1.95*typical:
            # In large type, short letter strokes dominate the length median.
            full=length[idx[np.searchsorted(np.cumsum(length[idx]),.85*length.sum())]]
            L=max(L,min(full,1.91*typical))
    mask[removed]=0
    near=cv2.dilate(removed.astype('uint8'),np.ones((5,5),np.uint8))
    if L>=32 and 40<len(lines)<8000:
        lines,length=join_contours(lines,length,L)
    centers=lines.mean(axis=1).astype(int)
    keep=(length>L*.31)&(length<L*1.75)&(near[centers[:,1],centers[:,0]]==0)
    long_lines=lines[(length>=1.75*L)&(length<2.65*L)]
    lines=lines[keep];length=length[keep]
    if not len(lines) or len(lines)>8000:raise ValueError('未找到可处理的键线，请单独框选分子')
    coords,symbols,edges=_extract_bonds(lines,length,L,mask,labels)
    # An elongated connector must terminate at two independently
    # detected atoms, with no intervening vertex on its centerline.
    if coords:
        pos=np.array(coords)
        for start,end in long_lines:
            a,b=[int(np.argmin(np.linalg.norm(pos-pt,axis=1))) for pt in (start,end)]
            if a==b or max(np.linalg.norm(pos[a]-start),np.linalg.norm(pos[b]-end))>.19*L:continue
            u=pos[b]-pos[a];norm=np.linalg.norm(u);u/=norm
            delta=pos-pos[a];t=delta@u
            if np.any((t>.23*L)&(t<norm-.23*L)&(abs(delta[:,0]*u[1]-delta[:,1]*u[0])<.20*L)):continue
            edges.setdefault(tuple(sorted((a,b))),1)
    # Short isolated bonds between two printed elements can be shorter than
    # a glyph. Measure distinct ink strokes only in their inter-label corridor.
    centers=np.array([row[0] for row in labels])
    for i,(p,_,_,_) in enumerate(labels):
        distances=np.linalg.norm(centers-p,axis=1)
        for j in np.where((distances>.40*L)&(distances<1.39*L))[0]:
            if j<=i or (i,j) in edges:continue
            delta=centers[j]-p;u=delta/distances[j];v=np.array([-u[1],u[0]])
            axis=p+np.linspace(.43,.57,9)[:,None]*delta
            ts=np.arange(-.19*L,.19*L,.5)
            xy=np.rint(axis[:,None,:]+ts[:,None]*v).astype(int)
            ink=mask[xy[:,:,1].clip(0,im.height-1),xy[:,:,0].clip(0,im.width-1)]
            profile=ink.mean(axis=0)>.65
            count=np.count_nonzero(np.diff(np.r_[0,profile,0])==1)
            if 1<=count<=3 and abs(ts[profile].mean())<.10*L and not profile[0] and not profile[-1]:
                if distances[j]<.68*L and (count!=2 or {symbols[i],symbols[j]} not in ({'S','O'},{'P','O'})):
                    continue
                edges[i,int(j)]=int(count)
    if len(coords)>4:
        repair_nitriles(coords,symbols,edges,mask,L)
    # The center stroke of a nitrile continues through the adjacent single
    # bond. Restore it only with collinearity AND continuous pixel evidence.
    for (a,b),order in list(edges.items()):
        if order!=3:continue
        for i,j in ((a,b),(b,a)):
            if symbols[i]!='C' or sum(i in pair for pair in edges)!=1:continue
            axis=coords[i]-coords[j];axis/=np.linalg.norm(axis)
            delta=np.array(coords)-coords[i]
            along=delta@axis
            perp=np.abs(delta[:,0]*axis[1]-delta[:,1]*axis[0])
            options=np.where((along>.72*L)&(along<1.33*L)&(perp<.19*L))[0]
            if len(options)!=1:continue
            k=int(options[0])
            samples=coords[i]+np.linspace(.08,.92,35)[:,None]*delta[k]
            normal=np.array([-axis[1],axis[0]])
            xy=np.rint(samples[:,None,:]+np.arange(-.075*L,.075*L+1)[:,None]*normal).astype(int)
            ink=mask[xy[:,:,1].clip(0,im.height-1),xy[:,:,0].clip(0,im.width-1)]
            if ink.max(axis=1).mean()>.96:edges[tuple(sorted((i,k)))]=1
    # Crossing of two full-length bonds: four short collinear half-strokes.
    # Do not collapse a tetra-substituted carbon with normal length bonds.
    neighbors=[[] for _ in coords]
    for a,b in edges:neighbors[a].append(b);neighbors[b].append(a)
    for i,near in enumerate(neighbors):
        if i<len(labels) or len(near)!=4:continue
        keys=[tuple(sorted((i,j))) for j in near]
        if any(edges.get(k)!=1 for k in keys):continue
        v=np.array([coords[j]-coords[i] for j in near])
        lengths=np.linalg.norm(v,axis=1)
        if min(lengths)<.20*L or max(lengths)>.98*L:continue
        unit=v/lengths[:,None]
        for j in (1,2,3):
            pairs=[(0,j),tuple(k for k in (1,2,3) if k!=j)]
            if all(unit[a]@unit[b]<(-.938 if min(lengths)>.30*L and max(lengths)<.73*L else -.988) and .82*L<lengths[a]+lengths[b]<1.58*L for a,b in pairs):
                for k in keys:del edges[k]
                for a,b in pairs:edges[tuple(sorted((near[a],near[b])))]=1
                break
    # A short detached C-C stroke beside a large drawing is often
    # punctuation. Never prune full-length bonds or labelled fragments.
    if len(edges)>40:
        degree=np.zeros(len(coords),int)
        for a,b in edges:degree[a]+=1;degree[b]+=1
        for a,b in list(edges):
            if degree[a]==degree[b]==1 and symbols[a]==symbols[b]=='C' and np.linalg.norm(coords[a]-coords[b])<.68*L:
                del edges[a,b]
    if fine is not None:
        recover_fine_orders(coords,symbols,edges,gray,L)
    stereo=stereobonds(coords,symbols,edges,mask,L)
    bridge_hashes(coords,symbols,edges,mask,L,stereo)
    terminal_hashes(coords,symbols,edges,mask,L,stereo)
    if len(coords)>4 and L>=28 and max(gray.shape)<32767:
        dark = (mask & (gray<112)).astype('uint8')
        bridge_hashes(coords,symbols,edges,dark,L,stereo)
        restore_ring_rails(coords,symbols,edges,stereo,mask,L)
        recover_tapers(coords,symbols,edges,stereo,gray,L)
    trim_hash_artifacts(coords,symbols,edges,stereo,L)
    # A terminal hash can point toward an unrelated ring. Require a
    # full-width blank interval longer than normal dash spacing.
    for pair,(a,code) in list(stereo.items()):
        b=sum(pair)-a
        delta=coords[b]-coords[a]
        length=np.linalg.norm(delta)/L
        if code!=6 or length<1.24 or symbols[b]!='C' or sum(b in k for k in edges)<3:
            continue
        u=delta/length
        t=np.arange(.22,length-.11,.008)
        axis=coords[a]+t[:,None]*u
        xy=np.rint(axis[:,None,:]+np.linspace(-.10,.10,29)[:,None]*[-u[1],u[0]]).astype(int)
        occupied=mask[xy[:,:,1].clip(0,im.height-1),xy[:,:,0].clip(0,im.width-1)].any(axis=1)
        if occupied.any() and np.count_nonzero(occupied[1:] & ~occupied[:-1])>=3:
            end=t[occupied][-1]
            if .7<end<1.10 and length-end>.31:
                k=len(coords)
                coords.append(coords[a]+end*u)
                symbols.append('C')
                edges[a,k]=edges.pop(pair)
                stereo[a,k]=stereo.pop(pair)
    live=sorted({i for pair in edges for i in pair})
    if not 2<=len(live)<=999 or len(edges)>999:raise ValueError('图结构为空或超过 V2000 容量')
    remap={j:i for i,j in enumerate(live)}
    nodes = [(symbols[i],*coords[i]) for i in live]
    bonds = Bonds([(remap[a],remap[b],o) for (a,b),o in edges.items()],{(remap[a],remap[b]):(remap[n],c) for (a,b),(n,c) in stereo.items()})
    bonds.review = review_geometry(nodes,bonds,labels,remap,gray,L)
    bonds.drawn = drawn_alkenes(nodes,bonds,mask,L)
    return nodes,bonds,L

def crossed_cage(im):
    """Trace plain single-bond cages with visible gaps where bonds pass behind others."""
    if max(im.size) > 950 or min(im.size) < 34:
        return
    gray = _min_channel(im)
    mask = (gray < 150).astype(np.uint8)
    x, y, w, h = cv2.boundingRect(mask)
    if min(w, h) < 30 or w*h > 380000:
        return
    gray = gray[y:y+h, x:x+w]
    mask = np.pad(mask[y:y+h, x:x+w], 5)
    # Letters, halftones and multiple components rarely have only long straight contours.
    count, _, stats, _ = cv2.connectedComponentsWithStats(mask)
    if count > 17 or np.any(stats[1:, cv2.CC_STAT_AREA] < 12):
        return
    width = max(1.0, 2 * np.percentile(cv2.distanceTransform(mask, cv2.DIST_L2, 3)[mask>0], 92) - .7)
    scale = min(w,h)
    if not 0.8 <= width <= .07*scale:
        return
    detected = cv2.createLineSegmentDetector().detect(np.pad(gray, 5, constant_values=255))[0]
    if detected is None or not 14 <= len(detected) <= 95:
        return
    segments = detected.reshape(-1,2,2).astype(float)
    lengths = np.linalg.norm(segments[:,1]-segments[:,0],axis=1)
    groups = []
    def cross(u,v):
        return u[0]*v[1]-u[1]*v[0]
    for k in np.argsort(-lengths):
        if lengths[k] < max(3.2*width, .075*scale):
            continue
        a,b = segments[k]
        unit = (b-a)/lengths[k]
        for origin,axis,runs in groups:
            if abs(cross(unit,axis)) >= .085 or max(abs(cross(z-origin,axis)) for z in (a,b)) >= 2.12*width:
                continue
            left,right = sorted(((a-origin)@axis,(b-origin)@axis))
            intervals = (sorted(((m-origin)@axis,(n-origin)@axis)) for m,n in runs)
            if any(max(lo-right,left-hi) < max(6*width,.12*scale) for lo,hi in intervals):
                runs.append((a,b))
                break
        else:
            groups.append(((a+b)*.5,unit,[(a,b)]))
    if not 7 <= len(groups) <= 32:
        return
    lines = []
    for origin,axis,runs in groups:
        if len(runs)<2:
            return
        pts = np.asarray(runs).reshape(-1,2)
        normal = np.array([-axis[1],axis[0]])
        offsets = (pts-origin)@normal
        if not .50*width < np.ptp(offsets) < 2.45*width:
            return
        origin = origin + normal*(offsets.min()+offsets.max())*.5
        stops = (pts-origin)@axis
        lines.append((origin,axis,stops.min(),stops.max()))
    tips = [[[],[]] for _ in lines]
    front_to_back = []
    for i,(p,u,a,b) in enumerate(lines):
        for j,(q,v,c,d) in enumerate(lines[:i]):
            det = cross(u,v)
            if abs(det)<.22:
                continue
            s,t = cross(q-p,v)/det,cross(q-p,u)/det
            tolerance = min(.20*min(b-a,d-c), max(3.4*width,.068*scale))
            if not a-tolerance <= s <= b+tolerance or not c-tolerance <= t <= d+tolerance:
                continue
            si,tj = int(abs(s-b)<abs(s-a)),int(abs(t-d)<abs(t-c))
            near_s,near_t = abs(s-(a,b)[si])<tolerance, abs(t-(c,d)[tj])<tolerance
            hit = p+u*s
            if near_s and near_t:
                tips[i][si].append(hit)
                tips[j][tj].append(hit)
            elif near_s or near_t:
                return
            else:
                if not (a<s<b and c<t<d):
                    return
                # A back bond must visibly stop and restart. Test both axes
                # so a shared four-valent junction cannot become an overpass.
                clear = []
                for axis in (u,v):
                    probe = np.linspace(.68*width,max(1.7*width,.065*scale),15)
                    xy = hit + probe[None,:,None]*np.array([-1,1])[:,None,None]*axis
                    pix = cv2.remap(mask.astype('float32'),xy.astype('float32'),None,cv2.INTER_LINEAR)
                    clear.append((pix.min(axis=1)<.24).all())
                if sum(clear)!=1:
                    return
                front_to_back.append((j,i) if clear[0] else (i,j))
    if not front_to_back:
        return
    points,edges = [],[]
    for ends in tips:
        pair = []
        for hits in ends:
            if not hits or np.max(np.linalg.norm(hits-np.mean(hits,axis=0),axis=1))>1.4*width:
                return
            pt = np.mean(hits,axis=0)
            index = next((k for k,other in enumerate(points) if np.linalg.norm(pt-other)<1.8*width),len(points))
            if index==len(points):
                points.append(pt)
            pair.append(index)
        if pair[0]==pair[1]:
            return
        edges.append((*sorted(pair),1))
    if len(set(edges))!=len(edges):
        return
    degrees = np.bincount(np.asarray(edges)[:,:2].ravel())
    if min(degrees)<2 or max(degrees)>4 or np.sum(degrees>=3)<2:
        return
    expected = np.zeros_like(mask)
    for a,b,_ in edges:
        pa,pb = points[a],points[b]
        probe = pa + np.linspace(.04,.96,65)[:,None]*(pb-pa)
        samples = cv2.remap(mask.astype('float32'), probe[:,None,:].astype('float32'),None,cv2.INTER_LINEAR)
        if np.mean(samples>.35)<.78:
            return
        cv2.line(expected,tuple(np.rint(pa).astype(int)),tuple(np.rint(pb).astype(int)),1,max(2,round(1.65*width)))
    if np.sum(mask & (1-expected))>max(2,.0025*mask.sum()):
        return
    # Emit back strokes first so overlapping bonds retain their stacking order.
    from graphlib import TopologicalSorter, CycleError
    stacking = {k:set() for k in range(len(edges))}
    for front,back in front_to_back:
        stacking[front].add(back)
    try:
        bonds = Bonds([edges[k] for k in TopologicalSorter(stacking).static_order()],{})
    except CycleError:
        return
    bonds.bridge_layers = [(edges[front][:2],edges[back][:2]) for front,back in front_to_back]
    bonds.review = ''
    nodes = [('C',float(px+x-5),float(py+y-5)) for px,py in points]
    return nodes,bonds,float(np.median([np.linalg.norm(points[a]-points[b]) for a,b,_ in edges]))


def projected_crossing_layers(image, candidate):
    """Read the gap at a crossing of two independently recognized single bonds."""
    bonds = candidate["bonds"]
    if len(bonds) > 220 or len(bonds) < len(candidate["atoms"]):
        return []
    pos = np.asarray([(a["x_px"], a["y_px"]) for a in candidate["atoms"]], float)
    pairs = [(b["begin"], b["end"]) for b in bonds if b["order"] == 1 and not b["stereo"]]
    if len(pairs) < 2:
        return []
    endpoints = np.asarray(pairs)
    starts = pos[endpoints[:, 0]]
    axes = pos[endpoints[:, 1]] - starts
    lengths = np.linalg.norm(axes, axis=1)
    scale = float(np.median(lengths))
    if scale < 12:
        return []
    ink = None
    layers = []

    def cross(a, b):
        return a[..., 0]*b[..., 1] - a[..., 1]*b[..., 0]

    distances = np.linspace(-.34, .34, 61)
    def profile(cut, unit):
        half = max(.7, .031*scale)
        coords = (cut + distances[:, None, None]*scale*unit +
                  np.linspace(-half, half, 5)[None, :, None]*np.array([-unit[1], unit[0]]))
        return cv2.remap(ink, coords.astype("float32"), None, cv2.INTER_LINEAR).max(axis=1)

    for i, axis in enumerate(axes):
        if lengths[i] < .6*scale:
            continue
        delta = starts[:i] - starts[i]
        det = cross(axis, axes[:i])
        valid = abs(det) > .44*lengths[i]*lengths[:i]
        t = np.divide(cross(delta, axes[:i]), det, out=np.zeros(i), where=valid)
        u = np.divide(cross(delta, axis), det, out=np.zeros(i), where=valid)
        for j in np.flatnonzero(valid & (t>.23) & (t<.77) & (u>.23) & (u<.77)):
            if ink is None:
                ink = 255 - np.asarray(image.convert("RGB")).min(axis=2)
            cut = starts[i] + t[j]*axis
            profiles = [profile(cut, axes[k]/lengths[k]) for k in (i, j)]
            for front, back, line, broken in ((i,j,*profiles), (j,i,*profiles[::-1])):
                baseline = np.median(line)
                if baseline < 75 or np.percentile(line, 12) < .63*baseline:
                    continue
                for side in (-1,1):
                    distance = distances*side
                    near = broken[(distance>.04) & (distance<.20)]
                    far = broken[(distance>.22) & (distance<.34)]
                    if np.median(far) < .5*baseline or np.percentile(near,20) > .42*np.median(far):
                        break
                else:
                    layers.append((pairs[front], pairs[back]))
    return layers


def recover_visible_bridge(im, result):
    """Restore a continuous foreground bond across an interrupted ring edge."""
    nodes,bonds,length = result
    if not (6<=len(nodes)<=180 and len(bonds)>=len(nodes) and length>=10):
        return
    pos = np.asarray([n[1:] for n in nodes],float)
    adj = [dict() for _ in nodes]
    for a,b,o in bonds:
        adj[a][b] = adj[b][a] = o
    ends = [i for i,n in enumerate(nodes) if n[0]=='C' and 2<=len(adj[i])<=3 and max(adj[i].values())==1]
    if len(ends)<2:
        return
    starts,stops = np.asarray([(a,b) for a,b,_ in bonds]).T
    stroke = pos[stops]-pos[starts]
    def cross(a,b):
        return a[...,0]*b[...,1]-a[...,1]*b[...,0]
    ink = None
    for ii,i in enumerate(ends):
        for j in ends[:ii]:
            ray = pos[j]-pos[i]
            span = np.linalg.norm(ray)
            if j in adj[i] or not 1.48*length<span<2.65*length:
                continue
            unit = ray/span
            rel = pos-pos[i]
            along = rel@unit
            if np.any((along>.11*span)&(along<.89*span)&(abs(cross(rel,unit))<.15*length)):
                continue
            if any(np.dot(pos[k]-pos[t],direct)>.86*np.linalg.norm(pos[k]-pos[t])
                   for t,direct in ((i,unit),(j,-unit)) for k in adj[t]):
                continue
            det = cross(ray,stroke)
            valid = np.abs(det)>.31*span*length
            delta = pos[starts]-pos[i]
            t = np.divide(cross(delta,stroke),det,out=np.zeros_like(det),where=valid)
            u = np.divide(cross(delta,ray),det,out=np.zeros_like(det),where=valid)
            hits = np.flatnonzero(valid & (t>.12)&(t<.88)&(u>.11)&(u<.89))
            if len(hits)!=1:
                continue
            k = hits[0]
            a,b,o = bonds[k]
            if o!=1 or (a,b) in bonds.stereo or nodes[a][0]!='C' or nodes[b][0]!='C':
                continue
            reachable = {i}
            for _ in range(7):
                reachable |= {v for z in reachable for v in adj[z]}
                if j in reachable:
                    break
            if j not in reachable:
                continue
            if ink is None:
                ink = 255-_min_channel(im)
            def profile(start,vec,positions,half):
                v = vec/np.linalg.norm(vec)
                xy = start+positions[:,None,None]*vec + np.linspace(-half,half,9)[None,:,None]*np.array([-v[1],v[0]])
                return cv2.remap(ink,xy.astype('float32'),None,cv2.INTER_LINEAR).max(axis=1)
            # The complete crossing line must be present, including its centre.
            line = profile(pos[i],ray,np.linspace(.045,.955,71),max(.70,.05*length))
            dark = np.median(line)
            if dark<72 or np.quantile(line,.04)<.58*dark:
                continue
            # Both sides of the background stroke must fade immediately at
            # the intersection and recover farther away on that same stroke.
            frac = np.linspace(-.45,.45,129)
            cut = t[k]*ray+pos[i]
            back = profile(cut,stroke[k],frac*length/np.linalg.norm(stroke[k]),max(.40,.026*length))
            for sign in (-1,1):
                side = sign*frac
                near = back[(side>.028)&(side<.21)]
                far = back[(side>.23)&(side<.42)]
                if np.median(far)<.47*dark or np.min(near)>.62*np.median(far):
                    break
            else:
                bonds.append((*sorted((i,j)),1))
                bonds.bridge_layers = getattr(bonds,'bridge_layers',[]) + [((i,j),(a,b))]
                return



@lru_cache(16)
def coordination_typefaces(height):
    # Compare against the common lookalikes as well as the missing metal names.
    words = 'Pd Ni Co Rh Ir Os Mn Mo Cr Cd Ru Ti Sc Zr CoO CO NO Cu Cl Br Hg Mg Na Si Sn Pt Fe Ph Pr Me Ac NC Cy OH NH CH CI CIH'.split()
    rows = []
    for face in ('arial.ttf','times.ttf','calibri.ttf','DejaVuSans.ttf'):
        try:
            font = ImageFont.truetype(face,max(8,round(height*1.38)))
        except OSError:
            continue
        for word in words:
            canvas = Image.new('L',(height*6,height*3))
            ImageDraw.Draw(canvas).text((1,0),word,fill=255,font=font)
            ink = np.asarray(canvas)
            x,y,w,h = cv2.boundingRect((ink>100).astype('uint8'))
            if w and h:
                rows.append((word,w/h,cv2.resize(ink[y:y+h,x:x+w],(30,24),interpolation=cv2.INTER_AREA)))
    return rows


def coordination_labels(im):
    """Read uncommon two-letter metals only at an optically supported bond junction."""
    if max(im.size)>1700 or im.width*im.height>1250000:
        return []
    gray = _min_channel(im)
    ink = (gray < 150).astype('uint8')
    count,_,stats,_ = cv2.connectedComponentsWithStats(ink)
    if count>380:
        return []
    parts = [(x,y,w,h) for x,y,w,h,n in stats[1:] if 4<=h<=50 and 1<=w<1.9*h and n>=4]
    hits = []
    binary = ink.astype('float32')
    for x,y,w,h in parts:
        if not 8<=h<=50 or not .23*h<w<1.1*h:
            continue
        followers = [(a,b,c,d) for a,b,c,d in parts if x+w<=a<=x+w+.34*h
                     and abs(b+d-y-h)<=.22*h and .55*h<d<1.13*h]
        if len(followers)!=1:
            continue
        a,b,c,d = followers[0]
        x1,y1,x2,y2 = x,min(y,b),a+c,max(y+h,b+d)
        box = (x1,y1,x2,y2)
        if any(x1>=u and y1>=v and x2<=r and y2<=s for u,v,r,s,*_ in hits):
            continue
        height,ratio = y2-y1,(x2-x1)/(y2-y1)
        if not .69<ratio<2.35:
            continue
        # Two extended bond strokes must approach this word from different directions.
        cx,cy = (x2+x1-1)*.5,(y2+y1-1)*.5
        angles = np.linspace(0,2*np.pi,120,endpoint=False)
        uv = np.column_stack((np.cos(angles),np.sin(angles)))
        border = np.minimum((x2-x1)*.5/np.maximum(abs(uv[:,0]),.001),height*.5/np.maximum(abs(uv[:,1]),.001))
        distances = border[:,None]+height*np.linspace(.39,1.32,14)
        xy = np.array([cx,cy])+uv[:,None,:]*distances[:,:,None]
        support = cv2.remap(binary,xy.astype('float32'),None,cv2.INTER_LINEAR)
        rays = angles[(support>.30).mean(axis=1)>.84]
        if len(rays)<2 or np.cos(rays-rays[0]).min()>.47:
            continue
        patch = cv2.resize(255-gray[y1:y2,x1:x2],(30,24),interpolation=cv2.INTER_AREA).astype('float32')/255
        second = ink[b:b+d,a:a+c]
        contours,hierarchy = cv2.findContours(second,cv2.RETR_CCOMP,cv2.CHAIN_APPROX_SIMPLE)
        enclosed = hierarchy is not None and any(link[3]>=0 and cv2.contourArea(contour)>1
                        for contour,link in zip(contours,hierarchy[0]))
        scores = {}
        for word,aspect,template in coordination_typefaces(height):
            if len(word)==2 and b-y>.24*h and word[1] in 'ABCDEFGHIJKLMNOPQRSTUVWXYZbdhlk':
                continue
            if enclosed and len(word)==2 and word[1] in 'uirscnv':
                continue
            if abs(np.log(aspect/ratio))>.25:
                continue
            distance = np.mean(abs(patch-template.astype('float32')/255))+.24*abs(np.log(aspect/ratio))
            scores[word] = min(scores.get(word,1.),distance)
        ranks = sorted(scores,key=scores.get)
        if len(ranks)<2 or ranks[0] not in ('Pd','Ni','Co','Rh','Ir','Os','Mn','Mo','Cr','Cd','Ru','Ti','Sc','Zr'):
            continue
        if scores[ranks[0]]<.165 and scores[ranks[1]]-scores[ranks[0]]>.042:
            hits.append((*box,ranks[0]))
    return hits


def graph_with_coordination(im):
    labels = coordination_labels(im)
    if labels:
        # A recognized surrogate lets the usual graph detector attach the
        # neighboring strokes before we restore the exact printed element.
        marked = im.convert('RGB').copy()
        pen = ImageDraw.Draw(marked)
        for x,y,r,b,word in labels:
            pen.rectangle((x,y,r-1,b-1),fill='white')
            glyph_im = Image.new('L',(100,64))
            try:
                font = ImageFont.truetype('arial.ttf',42)
            except OSError:
                font = ImageFont.load_default()
            ImageDraw.Draw(glyph_im).text((0,0),'Zn',font=font,fill=255)
            glyph_im = glyph_im.crop(glyph_im.getbbox()).resize((r-x,b-y),Image.Resampling.LANCZOS)
            marked.paste((0,0,0),(x,y,r,b),glyph_im)
        try:
            nodes,edges,length = graph(marked)
            assigned = {}
            for x,y,r,b,word in labels:
                matches = [i for i,(s,px,py) in enumerate(nodes) if s=='Zn' and x-2<=px<=r+2 and y-2<=py<=b+2
                           and sum(i in (a,c) for a,c,_ in edges)>=2]
                if len(matches)!=1 or matches[0] in assigned:
                    break
                assigned[matches[0]] = word
            else:
                for i,word in assigned.items():
                    nodes[i] = (word,*nodes[i][1:])
                return nodes,edges,length
        except (ValueError,RuntimeError,cv2.error):
            pass
    return graph(im)


def printed_metal_halides(im, nodes, edges, length):
    """Re-read touching ZnBr/MgCl-like terminal labels with the formula classifier."""
    if not 10<=length<=160:
        return
    adj = [dict() for _ in nodes]
    for a,b,o in edges:
        adj[a][b] = adj[b][a] = o
    ink = None
    for i,(halogen,hx,hy) in enumerate(nodes):
        if halogen not in ('Cl','Br') or list(adj[i].values())!=[1]:
            continue
        j = next(iter(adj[i]))
        elem,mx,my = nodes[j]
        if elem!='C' or sorted(adj[j].values())!=[1,1] or abs(hy-my)>.35*length:
            continue
        if not .23*length < abs(hx-mx)<1.35*length:
            continue
        if ink is None:
            ink = 255-_min_channel(im)
        x = max(0,int(min(mx,hx)-.68*length))
        y = max(0,int(hy-.52*length))
        roi = ink[y:int(hy+.52*length)+1,x:int(max(mx,hx)+.68*length)+1]
        if not roi.size:
            continue
        _,_,stats,_ = cv2.connectedComponentsWithStats((roi>96).astype('uint8'))
        parts = [(x+a,y+b,c,d) for a,b,c,d,n in stats[1:] if n>=3 and .095*length<=d<=.78*length and c<=.86*length]
        boxes = list(parts)
        for a,b,c,d in parts:
            for e,f,g,h in parts:
                if not 0<=e-a-c<=.30*max(d,h) or abs(f+h-b-d)>.31*max(d,h):
                    continue
                boxes.append((a,min(b,f),e+g-a,max(b+d,f+h)-min(b,f)))
        if not boxes or formula_net() is None:
            continue
        labels = classify_formulas(ink,boxes,formula_net())
        for metal,q,(a,b,c,d) in labels:
            if metal not in ('Zn','Mg','Cu','Hg','Fe','Sn') or q<.988 or not a-.25*d<=mx<=a+c+.25*d or abs(my-b-.5*d)>.60*d:
                continue
            for halogen_word,conf,(e,f,g,h) in labels:
                if halogen_word!=halogen or conf<.97 or not e-.2*h<=hx<=e+g+.2*h or abs(hy-f-.5*h)>.44*h:
                    continue
                gap = max(e-a-c,a-e-g)
                if not -.04*d<=gap<=.40*d or abs(b+d-f-h)>.27*d:
                    continue
                nodes[j] = (metal,mx,my)
                text = metal+halogen if a<e else halogen+metal
                edges.printed_groups = getattr(edges,'printed_groups',[]) + [(text,(nodes[j],nodes[i]),[(0,1,1)])]
                break
            if nodes[j][0]==metal:
                break



def normalize_paper(image):
    """Normalize uniform tinted, dim or dark paper while keeping ink coordinates unchanged."""
    rgb = image.convert('RGB') if image.mode != 'RGB' else image
    grid = np.asarray(rgb.resize((64, 64), Image.Resampling.NEAREST)).astype(np.int16)
    paper = np.rint(np.median(grid.reshape(-1, 3), axis=0)).astype(int)
    similar = np.abs(grid - paper).max(axis=2) <= 15
    margins = (similar[:12], similar[-12:], similar[:, :12], similar[:, -12:])
    if similar.mean() <= .52 or any(side.mean() <= .43 for side in margins):
        return image
    # A nearly uniform dark canvas can turn a white bond into a gap.
    # Check the contrast direction before stretching the stroke levels.
    values = np.arange(256)
    if paper.max() < 105:
        rise = (grid - paper).max(axis=2)
        peak = float(np.percentile(rise, 99.8))
        if peak < 55 or (rise > 36).sum() < 3 * ((paper - grid).max(axis=2) > 36).sum():
            return image
        # The brightest channel also captures saturated labels on dark slides.
        lut = np.clip((values - paper[:, None]) * (255 / peak), 0, 255)
        light = rgb.point(np.rint(lut).astype(np.uint8).ravel().tolist())
        channels = light.split()
        from PIL import ImageChops
        ink = ImageChops.lighter(ImageChops.lighter(*channels[:2]), channels[2])
        return ImageChops.invert(ink).convert("RGB")
    if np.ptp(paper) < 20:
        fall = (paper - grid).max(axis=2)
        peak = float(np.percentile(fall, 99.8))
        # The coarse grid may miss hairlines on a large white page. Check
        # the original before treating a sparse black drawing as faint.
        if paper.min() >= 242 and peak < 150:
            peak = max(p - low for p, (low, _) in zip(paper, rgb.getextrema()))
        if peak < 45 or (paper.min() >= 242 and peak >= 150):
            return image
        if (fall > 32).sum() < 3 * ((grid - paper).max(axis=2) > 32).sum():
            return image
        lut = np.clip(255 - (paper[:, None] - values) * (255 / peak), 0, 255)
        return rgb.point(np.rint(lut).astype(np.uint8).ravel().tolist())
    if paper.min() < 65 or paper.max() < 170:
        return image
    lut = np.rint(np.minimum(255, 255 * values / paper[:, None])).astype(np.uint8)
    return rgb.point(lut.ravel().tolist())


class Geometry:
    normalize_paper = staticmethod(normalize_paper)
    model_path=None
    device_name='CPU'
    model_source='vector-geometry'
    load_seconds=0
    max_len=0
    input_size=0
    def status(self,**kw):return {}
    def recognize(self,path,return_atoms=True):
        start=time.perf_counter()
        from ocsr_service import crop_white_box
        with Image.open(path) as im:
            l,t,r,b=crop_white_box(im)
            nodes,edges,L=graph_with_coordination(im)
            printed_metal_halides(im, nodes, edges, L)
            recover_visible_bridge(im,(nodes,edges,L))
            marginal_strokes(im,(nodes,edges,L))
            remove_label_bridge(im, nodes, edges, L)
            labeled_span = recover_span_beside_label(im, nodes, edges, L)
            bold = uniform_bold_bonds(im, nodes, edges, L)
            waves = wavy_single_bonds(im, (nodes, edges, L), collect=True)
            standardize_n_oxides(nodes,edges)
            if cut_edges(im,L,nodes,edges):
                edges.review='多条笔画抵达选区边缘，结构可能被裁切，请重新框选或核对原图。'
            self.input_size=max(im.size)
        atoms=[dict(atom_symbol=symbol,x=(x-l+5)/(r-l+10),y=(y-t+5)/(b-t+10)) for symbol,x,y in nodes]
        node_ids = {id(node): i for i, node in enumerate(nodes)}
        groups = []
        for label, members, links in getattr(edges, 'printed_groups', ()):
            if not all(id(n) in node_ids for n in members):
                continue
            indices = [node_ids[id(n)] for n in members]
            local = {idx: k for k, idx in enumerate(indices)}
            actual = sorted((*sorted((local[i], local[j])), o) for i,j,o in edges
                            if i in local and j in local)
            if actual == links:
                groups.append((label, indices))
        for node in getattr(edges, 'printed_carbons', ()):
            if id(node) in node_ids:
                atoms[node_ids[id(node)]]['printed_carbon'] = True
        bonds=[]
        for a,end,o in edges:
            kind=['','single','double','triple'][o]
            if (a,end) in edges.stereo:
                narrow,code=edges.stereo[a,end]
                a,end=narrow,a+end-narrow
                kind="solid wedge" if code==1 else "dashed wedge"
            bonds.append(dict(endpoint_atoms=[int(a),int(end)],bond_type=kind))
        return dict(atoms=atoms,bonds=bonds,molfile=block(nodes,edges,L),
                    smiles='',_bridge_layers=getattr(edges,'bridge_layers',()),_printed_groups=groups,_wavy_pairs=waves,_bold_pairs=bold,_labeled_cage_span=labeled_span,_label_size=getattr(edges, 'label_size', 10),_geometry_review=edges.review,_wave_review_only=bool(waves) and edges.review==WAVE_REVIEW,_bond_length=L,_seconds=time.perf_counter()-start,_device='CPU')
@lru_cache(1)
def junction_net():
    from pathlib import Path
    path=Path(__file__).with_name('ocsr_junctions.onnx')
    if not path.is_file():return None
    return cv2.dnn.readNetFromONNX(np.frombuffer(path.read_bytes(),np.uint8))

def geometric_scale(features, baseline):
    ink,x0,y0,h,labels=features
    if baseline is not None:
        nodes,edges,L=baseline
        lengths=np.array([np.linalg.norm(np.subtract(nodes[i][1:],nodes[j][1:])) for i,j,_ in edges])
        good=lengths[(lengths>.82*L)&(lengths<1.48*L)]
        if len(good)>2 and ((not h and L>8) or 1.20*h<np.median(good)<10*h):return float(np.median(good))
        if h*.94<L<5*h:return L*1.12
    segments=cv2.createLineSegmentDetector(cv2.LSD_REFINE_NONE).detect(ink)[0]
    if segments is not None:
        ends=segments.reshape(-1,4)
        lengths=np.linalg.norm(ends[:,:2]-ends[:,2:],axis=1)
        lengths=lengths[(lengths>max(8,h*1.16)) & (lengths<max(ink.shape)*.69)]
        if lengths.size>5:
            return float(np.percentile(lengths,75)*1.04)
    return h*2.6 if h else 20.

def key_input(features,L,size=31):
    ink,x0,y0,h,letters=features
    fac=size/L
    if ink.size*fac*fac>3000000:raise ValueError("局部图过大")
    if min(ink.shape)*fac<3:raise ValueError('选区过窄')
    tile=cv2.resize(ink,None,fx=fac,fy=fac,interpolation=cv2.INTER_AREA if fac<1 else cv2.INTER_CUBIC)
    marks=np.zeros_like(tile)
    anchors=[]
    tokens=read_words(features)
    for index,(ch,x,y,w,h,q,c) in enumerate(letters):
        x,y,w,h=x*fac,y*fac,w*fac,h*fac
        tile[max(0,round(y-h*.56-.56)):round(y+h*.56+.56),
             max(0,round(x-w*.56-.56)):round(x+w*.56+.56)]=0
        if index not in tokens:continue
        ch=tokens[index][0]
        if ch in ('Cl','Br'):x-=.14*h
        anchors.append((ch,x,y,h,q*c))
        cv2.circle(marks,(round(x),round(y)),4,255,-1,cv2.LINE_AA)
    marks=cv2.GaussianBlur(marks,(7,7),1.45)
    return tile,marks,anchors,fac

def keys_from_raster(tile,marks,net):
    pad=40
    raster=np.stack([cv2.copyMakeBorder(z,pad,pad,pad,pad,cv2.BORDER_CONSTANT) for z in (tile,marks)])
    peaks=[[],[]]
    for y in range(0,tile.shape[0],320):
        for x in range(0,tile.shape[1],320):
            piece=raster[:,y:y+400,x:x+400]
            # Ignore empty margins. Preserve the full receptive field and
            # stride-2 sampling phase around every nonempty location.
            u,v,w,h=cv2.boundingRect(cv2.bitwise_or(piece[0],piece[1]))
            if not w:continue
            ox=max(0,(u-42)//2*2);oy=max(0,(v-42)//2*2)
            piece=piece[:,oy:v+h+42,ox:u+w+42]
            with _net_lock:
                net.setInput(piece.astype('float32')[None]/255.)
                out=net.forward()[0]
            for k in (0,1):
                score=1/(1+np.exp(-out[k].clip(-30,30)))
                mask=(score>.205)&(cv2.dilate(score,np.ones((5,5),np.uint8))==score)
                for j,i in zip(*np.where(mask)):
                    vec=out[:,j,i]
                    a=ox+i*2+.5+2*vec[2+2*k]-pad
                    b=oy+j*2+.5+2*vec[3+2*k]-pad
                    if not (0<=a<min(320,tile.shape[1]-x) and 0<=b<min(320,tile.shape[0]-y)):continue
                    pt=np.array([a+x,b+y],float)
                    logits=vec[10:15] if k else vec[6:10]
                    probs=np.exp(logits-logits.max());probs/=probs.sum()
                    peaks[k].append((pt,float(score[j,i]),probs,vec[15:].copy()))
    return peaks

def build_keys(features,L,size=31):
    from math import atan2,cos,sin
    tile,marks,anchors,fac=key_input(features,L,size)
    points,centers=keys_from_raster(tile,marks,junction_net())
    if not points or len(points)>1200:raise ValueError('未找到可靠节点')
    coords=[np.array([x,y],float) for _,x,y,*_ in anchors]
    symbols=[s for s,*_ in anchors]
    conf=[q for *_,q in anchors]
    for p,score,prob,_ in sorted(points,key=lambda r:-r[1]):
        if coords and np.linalg.norm(np.asarray(coords)-p,axis=1).min()<size*.35:continue
        coords.append(p);symbols.append('C');conf.append(score)
    if len(coords)<2:raise ValueError('未检测出完整分子')
    pos=np.asarray(coords)
    edges={}
    stereo={}
    weight={}
    for p,score,prob,vec in sorted(centers,key=lambda r:-r[1]):
        angle=.5*atan2(vec[1],vec[0])
        u=np.array([cos(angle),sin(angle)])
        delta=u*np.clip(vec[2]*15.5,.36*size,.66*size)
        pair=[]
        gap=[]
        for target in (p-delta,p+delta):
            distances=np.linalg.norm(pos-target,axis=1)
            k=int(distances.argmin())
            pair.append(k);gap.append(distances[k]/size)
        if max(gap)>.38 or sum(gap)>.52 or pair[0]==pair[1]:continue
        i,j=sorted(pair)
        key=i,j
        if key in edges:continue
        kind=prob.argmax()
        edges[key]=int(kind+1) if kind<3 else 1
        weight[key]=score*float(prob[kind])
        if kind>=3:
            narrow=i if (pos[j]-pos[i])@vec[3:]>0 else j
            stereo[key]=narrow,1 if kind==3 else 6
    reconcile_lines(coords,symbols,edges,stereo,weight,tile,size,len(anchors))
    printed_links(coords,symbols,edges,stereo,weight,tile,size,len(anchors))
    if getattr(features[-1],'joins',[]):link_anchors(features,coords,edges,weight,stereo)
    ionic_strokes(features,coords,symbols,edges,stereo,weight,fac,size)
    if not edges:raise ValueError('未检测出可靠键线')
    live=sorted({i for pair in edges for i in pair})
    remap={j:i for i,j in enumerate(live)}
    nodes=[(symbols[i],*coords[i]) for i in live]
    bonds=Bonds([(remap[i],remap[j],o) for (i,j),o in edges.items()],
                {(remap[i],remap[j]):(remap[k],o) for (i,j),(k,o) in stereo.items()})
    bonds.review=''
    bonds.drawn=drawn_alkenes(nodes,bonds,(tile>72).astype('uint8'),size)
    raw=([(s,x/fac+features[1],y/fac+features[2]) for s,x,y in nodes],bonds,L)
    return expand_printed(raw,features)


# Exact printed abbreviations only. The first atom is the attachment atom.
_GROUPS = {
    'Boc':('Boc','C(=O)OC(C)(C)C'), 'OBoc':('O','OC(=O)OC(C)(C)C'),
    'NHBoc':('N','NC(=O)OC(C)(C)C'), 'BocHN':('N','NC(=O)OC(C)(C)C'),
    'Bn':('Bn','CC1=CC=CC=C1'), 'OBn':('O','OCC1=CC=CC=C1'), 'BnO':('O','OCC1=CC=CC=C1'),
    'Cbz':('Cbz','C(=O)OCC1=CC=CC=C1'), 'iPr':('iPr','C(C)C'),
    'Ts':('Ts','S(=O)(=O)c1ccc(C)cc1'), 'OTs':('O','OS(=O)(=O)c1ccc(C)cc1'),
    'Ms':('Ms','S(C)(=O)=O'), 'OMs':('O','OS(C)(=O)=O'),
    'Tf':('Tf','S(=O)(=O)C(F)(F)F'), 'OTf':('O','OS(=O)(=O)C(F)(F)F'),
    'TBS':('TBS','[Si](C)(C)C(C)(C)C'), 'TMS':('TMS','[Si](C)(C)C'),
    'CN':('C','C#N'), 'NC':('C','C#N'),
    'CH2CH3':('C','CC'), 'H3CH2C':('C','CC'),
    'AcHN':('N','NC(C)=O'), 'NHAc':('N','NC(C)=O'),
    'CO2Et':('C','C(=O)OCC'), 'EtO2C':('C','C(=O)OCC'),
    'NMe':('N','NC'), 'MeN':('N','NC'),
    'OH2C':('C','CO'), 'CH2OH':('C','CO'), 'HOCH2':('C','CO'),
    'CF3':('C','C(F)(F)F'), 'F3C':('C','C(F)(F)F'),
    'CCl3':('C','C(Cl)(Cl)Cl'), 'Cl3C':('C','C(Cl)(Cl)Cl'),
    'CO2H':('C','C(=O)O'), 'HO2C':('C','C(=O)O'), 'COOH':('C','C(=O)O'),
    'CO2Me':('C','C(=O)OC'), 'MeO2C':('C','C(=O)OC'),
    'CO2CH3':('C','C(=O)OC'), 'H3CO2C':('C','C(=O)OC'),
    'OMe':('O','OC'), 'MeO':('O','OC'), 'OCH3':('O','OC'), 'H3CO':('O','OC'),
    'NO2':('N','[N+](=O)[O-]'), 'O2N':('N','[N+](=O)[O-]'),
    'NMe2':('N','N(C)C'), 'Me2N':('N','N(C)C'),
    'NHMe':('N','NC'), 'MeHN':('N','NC'),
    'SMe':('S','SC'), 'MeS':('S','SC'),
    'OEt':('O','OCC'), 'EtO':('O','OCC'), 'Et':('Et','CC'),
    'Ph':('Ph','C1=CC=CC=C1'), 'tBu':('Bu','C(C)(C)C'),
    'OAc':('O','OC(=O)C'), 'AcO':('O','OC(=O)C'),
    'BF3':('B','[B-](F)(F)F')
}

def read_words(features, printed_names=None):
    ink,x0,y0,h,rows=features
    tokens=getattr(rows,'words',{}).copy()
    todo={i for i,row in enumerate(rows) if i not in tokens and row[0]!='_'}
    while todo:
        i=min(todo);todo.remove(i)
        group=[i]
        for k in group:
            s,x,y,w,z,*_=rows[k]
            for j in sorted(todo):
                t,a,b,u,v,*_=rows[j]
                if abs(y-b)>(.73 if t.isdigit() or s.isdigit() else .21)*h:continue
                if not .23*h<abs(x-a)<.5*(w+u)+.34*h:continue
                todo.remove(j);group.append(j)
        group.sort(key=lambda j:rows[j][1])
        word=''.join(rows[j][0] for j in group)
        if word in _GROUPS:
            symbol,motif=_GROUPS[word]
            order=group[::-1] if word in ('H3CO2C','MeO2C','HO2C','H3CH2C') else group
            anchor=next(j for j in order if rows[j][0]==symbol)
            element='Si' if motif.startswith('[Si]') else motif.lstrip('[')[0]
            tokens[anchor]=(element,motif)
            if printed_names is not None:
                printed_names[anchor] = word
        else:
            for j in group:
                ch,x,y,w,z,q,c=rows[j]
                if ch.isdigit() or ch in ('+','t','Bu','Ac','Bn','Boc','Cbz','Ts','Ms','Tf','TBS','TMS','iPr'):continue
                if ch=='R':ch='*'
                if ch=='H' and (len(group)>1 or any(
                    r[0] in ('N','C','B','O','S','P','Si') and np.hypot(x-r[1],y-r[2])<1.63*h
                    for r in rows)):continue
                if ch in ('D','Me','Ph','Et'):ch={'D':'H','Me':'C','Ph':'C','Et':'C'}[ch]
                tokens[j]=(ch,'')
    return tokens

def expand_printed(result,features):
    """Expand only explicit condensed groups, with a rigid rotation into the drawing."""
    from rdkit.Chem import rdDepictor
    nodes,bonds,L=result
    ink,x0,y0,h,rows=features
    printed_names = dict(getattr(rows, 'names', {}))
    tokens=read_words(features, printed_names)
    props={}
    cap_ratios = []
    pos=np.array([r[1:] for r in nodes])
    for j,(symbol,motif) in tokens.items():
        name,x,y,w,z,q,c=rows[j]
        p=np.array([x+x0,y+y0])
        dist=np.linalg.norm(pos-p,axis=1)
        i=int(dist.argmin())
        if dist[i]>.33*h or nodes[i][0]!=symbol:continue
        if j in getattr(rows,'isotopes',{}):props[i]=(0,rows.isotopes[j])
        if name in ('O', 'N', 'S', 'F', 'P') and name == symbol and q*c > .85 and L > 0:
            cap_ratios.append(z / L)
        if name=='D':props[i]=(0,2)
        if name=='R':
            digits=[int(d) for d,a,b,w2,h2,*_ in rows if d.isdigit()
                    and .14*h<b-y+.97*h<1.90*h and .27*h<a-x<1.21*h]
            if len(digits)==1:props[i]=(0,digits[0])
        if not motif:
            methyl = printed_names.get(j, name)
            if symbol == 'C' and methyl in ('Me', 'CH3', 'H3C') and q*c > .85:
                bonds.printed_groups = getattr(bonds, 'printed_groups', []) + [(methyl, (nodes[i],), [])]
            if symbol == name == 'C' and printed_names.get(j, 'C') == 'C' and q*c > .90:
                bonds.printed_carbons = getattr(bonds, 'printed_carbons', []) + [nodes[i]]
            q=getattr(rows,'charges',{}).get(j)
            if q:props[i]=(q,2 if name=='D' else 0)
            continue
        nbr=[a+b-i for a,b,_ in bonds if i in (a,b)]
        side_branch=len(nbr)==2 and getattr(rows,'names',{}).get(j) in (
            'NPh','PhN','NTs','TsN','NAc','AcN','NCbz','CbzN','NBn','BnN','NMe','MeN','NBoc','BocN','SO2','O2S','carbonyl','NCH2COCH3','NCH2CH3','NCH2Ph')
        if len(nbr)!=1 and not side_branch:continue
        m=Chem.MolFromSmiles('*'+motif)
        if not m:continue
        Chem.Kekulize(m)
        rdDepictor.Compute2DCoords(m)
        xy=m.GetConformer().GetPositions()[:,:2]
        xy-=xy[1].copy()
        ref=xy[0]/np.linalg.norm(xy[0])
        u=pos[nbr[0]]-pos[i]
        if side_branch:
            u=u/np.linalg.norm(u).clip(.01)
            v=pos[nbr[1]]-pos[i];u=u+v/np.linalg.norm(v).clip(.01)
            if np.linalg.norm(u)<.03:u=np.array([-v[1],v[0]])
        u/=max(1e-6,np.linalg.norm(u))
        along=xy@ref
        across=xy@np.array([-ref[1],ref[0]])
        side=np.array([-u[1],u[0]])
        candidates=[pos[i]+L/1.5*(along[:,None]*u+sign*across[:,None]*side) for sign in (1,-1)]
        new=max(candidates,key=lambda a:np.linalg.norm(a[2:,None,:]-pos,axis=2).min())
        idx={1:i}
        for k in range(1,m.GetNumAtoms()):
            atom=m.GetAtomWithIdx(k)
            if k>1:
                idx[k]=len(nodes);nodes.append((atom.GetSymbol(),*new[k]))
            if atom.GetFormalCharge() or atom.GetIsotope():props[idx[k]]=(atom.GetFormalCharge(),atom.GetIsotope())
        label = printed_names.get(j)
        if label and not side_branch and label not in ('carbonyl',):
            # Keep the actual node objects so a later repair that renumbers or
            # replaces atoms cannot attach this word to a different branch.
            group = tuple(nodes[idx[k]] for k in range(1, m.GetNumAtoms()))
            links = sorted((min(b.GetBeginAtomIdx(), b.GetEndAtomIdx())-1,
                            max(b.GetBeginAtomIdx(), b.GetEndAtomIdx())-1,
                            int(b.GetBondTypeAsDouble())) for b in m.GetBonds()
                           if b.GetBeginAtomIdx() and b.GetEndAtomIdx())
            bonds.printed_groups = getattr(bonds, 'printed_groups', []) + [(label, group, links)]
        for b in m.GetBonds():
            a,c=b.GetBeginAtomIdx(),b.GetEndAtomIdx()
            if a and c:bonds.append((idx[a],idx[c],int(b.GetBondTypeAsDouble())))
    # A conventional nitro group with one single and one double
    # terminal N-O stroke has a charge-separated Lewis form.
    val=[{} for _ in nodes]
    for a,b,o in bonds:val[a][b]=val[b][a]=o
    for i,(symbol,*_) in enumerate(nodes):
        if symbol!='N' or len(val[i])!=3 or sum(val[i].values())!=4:continue
        oxygen={o:j for j,o in val[i].items() if nodes[j][0]=='O' and len(val[j])==1}
        if (set(oxygen)=={1,2} or (1 in oxygen and props.get(oxygen[1],(0,))[0]==-1)) and props.get(i,(0,))[0] in (0,1):
            props.setdefault(i,(1,0))
            props.setdefault(oxygen[1],(-1,0))
    # Charge-separated representation of a drawn tetrahedral difluoroborate
    # with exactly one overvalent oxygen or nitrogen donor.
    for i,(symbol,*_) in enumerate(nodes):
        if symbol!='B' or len(val[i])!=4 or sum(val[i].values())!=4:continue
        if sum(nodes[k][0]=='F' for k in val[i])!=2:continue
        donor=[k for k in val[i] if (nodes[k][0],sum(val[k].values())) in (('O',3),('N',4))]
        if len(donor)==1:
            props.setdefault(i,(-1,0));props.setdefault(donor[0],(1,0))
    bonds.props=props
    if len(cap_ratios) >= 2:
        bonds.label_size = round(float(np.clip(np.median(cap_ratios)*30/.72, 6, 22)), 2)
    return nodes,bonds,L

def reconcile_lines(coords,symbols,edges,stereo,weights,tile,size,nlabels):
    """Require actual foreground between proposed endpoints. Resolve spare rails."""
    mask=tile>60
    for a,b in list(edges):
        key=(a,b)
        d=coords[b]-coords[a]
        norm=np.linalg.norm(d)
        if norm<.36*size:
            del edges[key];stereo.pop(key,None)
            continue
        v=np.array([-d[1],d[0]])/norm
        ts=np.arange(-.22*size,.22*size,.5)
        axis=coords[a]+np.linspace(.35,.65,13)[:,None]*d
        xy=(axis[:,None,:]+ts[:,None]*v).astype('float32')
        pixel=cv2.remap(tile,xy,None,cv2.INTER_LINEAR)
        central=(pixel.max(axis=1)>44).mean()
        if central<.13 or (central<.37 and key not in stereo and weights[key]<.54):
            del edges[key];stereo.pop(key,None)
            continue
        if symbols[a] in ('F','Cl','Br','H','I') or symbols[b] in ('F','Cl','Br','H','I'):
            edges[key]=1
        if key in stereo:continue
        ave=pixel.mean(axis=0)
        peaks=np.flatnonzero((ave[1:-1]>ave[:-2])&(ave[1:-1]>=ave[2:]))+1
        peaks=peaks[ave[peaks]>.53*max(ave.max(),38)]
        if len(peaks) in (2,3) and all(
                .074*size<ts[j]-ts[i]<.21*size and ave[i:j].min()<.73*min(ave[i],ave[j])
                for i,j in zip(peaks,peaks[1:])):
            if central>.76 and abs(ts[peaks].mean())<.115*size:
                edges[key]=len(peaks)
    # Isolated under-sized dashes outside the drawing commonly belong to text.
    degree=np.bincount([k for pair in edges for k in pair],minlength=len(coords))
    for a,b in list(edges):
        key=a,b
        if (degree[a]==degree[b]==1 and min(a,b)>=nlabels and len(edges)>7
                and np.linalg.norm(coords[a]-coords[b])<.77*size):
            del edges[key];stereo.pop(key,None)
    # If an implicit endpoint stops at a multiletter label, attach to that
    # label instead of inserting a spurious terminal methyl group.
    for i in range(nlabels):
        if degree[i] or symbols[i] not in ('Cl','Br','N','O','F','S','P'):continue
        for j in range(nlabels,len(coords)):
            if degree[j]!=1 or np.linalg.norm(coords[j]-coords[i])>.62*size:continue
            key=next((k for k in edges if j in k),None)
            if key is None:continue
            k=sum(key)-j
            d=coords[j]-coords[k]
            t=coords[i]-coords[j]
            if d@t<-.09*size**2 or not .68*size<np.linalg.norm(coords[k]-coords[i])<1.34*size:
                continue
            pair=tuple(sorted((k,i)))
            edges[pair]=edges.pop(key)
            weights[pair]=weights.pop(key)
            if key in stereo:
                head,code=stereo.pop(key)
                stereo[pair]=i if head==j else head,code
            degree[i]=1;degree[j]=0
            break

def candidate_stats(result,features):
    nodes,bonds,L=result
    if not 2<=len(nodes)<=999 or len(bonds)>999:return None
    mol=Chem.MolFromMolBlock(block(*result))
    if mol is None:return None
    smiles=Chem.MolToSmiles(mol)
    pos=np.array([r[1:] for r in nodes])
    lengths=np.array([np.linalg.norm(pos[i]-pos[j]) for i,j,o in bonds])
    if not lengths.size:return None
    med=max(np.median(lengths),1.)
    # Compare each candidate to independently located printed atoms.
    ink,x0,y0,height,rows=features
    tokens=read_words(features)
    missed=0
    for j,(ch,motif) in tokens.items():
        sign=getattr(rows,'charges',{}).get(j)
        if sign:
            idx=int(np.linalg.norm(pos-[rows[j][1]+x0,rows[j][2]+y0],axis=1).argmin())
            if getattr(bonds,'props',{}).get(idx,(0,0))[0]!=sign:missed+=1
        if motif:
            idx=int(np.linalg.norm(pos-[rows[j][1]+x0,rows[j][2]+y0],axis=1).argmin())
            if sum(idx in (a,b) for a,b,_ in bonds)<2 and not motif.startswith('[O-].'):missed+=2
            elif j in getattr(rows,'names',{}) and rows[j][-1]>.96 and len(nodes)==mol.GetNumAtoms()<=50:
                q=group_query(motif)
                if q is not None and q.GetNumAtoms()>2 and not any(
                    match[0]==idx for match in mol.GetSubstructMatches(q,uniquify=False,maxMatches=512)):
                    missed+=2
        if (ch=='C' and j not in getattr(rows,'words',{})) or rows[j][-1]*rows[j][-2]<.64:continue
        pt=np.array([rows[j][1]+x0,rows[j][2]+y0])
        dist=np.linalg.norm(pos-pt,axis=1)
        if not any(nodes[k][0]==ch for k in np.flatnonzero(dist<.43*med)):
            missed+=2 if j in getattr(rows,'words',{}) else 1
    frags=len(Chem.GetMolFrags(mol))
    outliers=bond_outliers(nodes,bonds,pos,lengths,med)
    stereo=sum(a.GetChiralTag()!=Chem.ChiralType.CHI_UNSPECIFIED for a in mol.GetAtoms())
    db=sum(b.GetStereo() in (Chem.BondStereo.STEREOE,Chem.BondStereo.STEREOZ) for b in mol.GetBonds())
    aromatic=sum(a.GetIsAromatic() for a in mol.GetAtoms())
    return smiles,frags,missed,int(outliers),int(stereo+db),aromatic,mol.GetNumHeavyAtoms()

def alternate_graphs(im,base):
    original=ink_labels(im)
    features=formula_labels(original)
    if not features[3] and base is not None and base[2]>22:
        stats=candidate_stats(base,features)
        if stats and stats[1]==1 and stats[3]==0:
            return [('base',stats,base)]
    L=geometric_scale(features,base)
    candidates=[]
    raw=[]
    def record(name,result):
        result=uncross_terminals(recover_counterions(extend_cut_wedges(result),features),features)
        result=bridge_printed_nh(attach_past_hydrogens(result,features),original)
        result=detached_species(original,restore_printed_h(result,original))
        result=check_lactam(missing_amides(worn_carbonyls(result,original),original),original)
        result=restore_spelled_terminals(retain_unbound(features,result),original)
        hydrogen_letter_ends(original,result)
        result=four_coordinate_nitrogen(result,original)
        raw.append((name,result))
        stats=candidate_stats(result,features)
        if stats is None:
            revised=conflicting_labels(im,result)
            if revised:
                fresh=candidate_stats(revised,features)
                if fresh:result,stats=revised,fresh
        if any(t.startswith('(CH2)') for t in getattr(features[-1],'names',{}).values()):
            result[1].review='缩写含链长下标，请核对数字与连接位置。'
        if stats:candidates.append((name,stats,result))
    if base is not None:record('base',base)
    for name in ('key','text','alternate'):
        try:
            if name=='text':
                result=text_graph(features)
            else:
                result=build_keys(features,L,31 if name=='key' else 35)
            record(name,result)
            # Stop on identical, connected, well-supported canonical graphs.
            if name=='key' and len(candidates)==2 and not base[1].review:
                a,b=[entry[1] for entry in candidates]
                if a[0]==b[0] and a[1:4]==b[1:4]==(1,0,0):
                    return candidates
        except (ValueError,RuntimeError,cv2.error):
            pass
    if len(candidates)==0 or all(st[1]>1 or st[2]+st[3]>1 for _,st,_ in candidates):
        for size in (36,28):
            try:record('scale'+str(size),build_keys(features,L,size))
            except (ValueError,RuntimeError,cv2.error):pass
    if len(raw)>=3:
        try:record('fused',fuse_graphs(raw,features,L))
        except (ValueError,RuntimeError,cv2.error):pass
    # Obtain one independent scale when competing complete graphs disagree.
    if L<82 and len({st[0] for _,st,_ in candidates if st[1]==1 and st[-1]<=50})>=2:
        try:record('scale29',build_keys(features,L,29))
        except (ValueError,RuntimeError,cv2.error):pass
    if features is not original and (not candidates or pick_candidate(candidates)[1][2]):
        # A condensed group may be drawn aligned to the far end of its
        # printed label. Retain independent, per-glyph stroke evidence.
        for size in (31,35):
            try:record('glyph'+str(size),build_keys(original,L,size))
            except (ValueError,RuntimeError,cv2.error):pass
    return candidates

def pick_candidate(candidates):
    from collections import Counter
    votes=Counter(c[1][0] for c in candidates)
    small=(np.median([st[-1] for _,st,_ in candidates])<=50 and np.median([r[2] for _,_,r in candidates])<82) if candidates else False
    def rank(c):
        method,(key,parts,missed,short,stereo,aromatic,n),_=c
        # A correctly printed counterion is a legitimate component.
        # A list of arbitrary disconnected fragments still incurs a penalty.
        if parts>1 and ('+' in key and '-' in key):
            parts=max(1,parts-sum(t in ('[Na+]','[K+]','[Li+]','[Cl-]','[Br-]','[I-]') for t in key.split('.')))
        return (min(votes[key],4 if small else 3)+((2.0 if small else 2.55 if n<80 else 3.6) if method=='base' else .23 if method=='fused' else 0)
                -(5.15 if small else 4.75)*(parts-1)-1.56*missed-1.1*short+(1.16*stereo+.59*aromatic+.09*n if small else .54*stereo+.31*aromatic))
    return max(candidates,key=rank) if candidates else None

def fuse_graphs(graphs,features,L):
    """Local voting lets different resolutions repair different parts of one drawing."""
    from collections import defaultdict,Counter
    vertices=[]
    pairs=defaultdict(list)
    allpos=np.empty((sum(len(res[0]) for _,res in graphs),2))
    for method,(nodes,bonds,_) in graphs:
        matched={}
        used=set()
        for j,(s,x,y) in enumerate(nodes):
            p=np.array([x,y])
            k=len(vertices)
            if vertices:
                distances=np.linalg.norm(allpos[:k]-p,axis=1)
                for candidate in np.argsort(distances)[:2]:
                    if distances[candidate]<.38*L and candidate not in used:
                        k=int(candidate);break
            if k==len(vertices):
                vertices.append([])
                allpos[k]=p
            vertices[k].append((s,p,getattr(bonds,'props',{}).get(j,(0,0)),method))
            matched[j]=k;used.add(k)
        for a,b,o in bonds:
            key=tuple(sorted((matched[a],matched[b])))
            stereo=bonds.stereo.get((a,b))
            st=(matched[stereo[0]],stereo[1]) if stereo else None
            pairs[key].append((method,o,st,(a,b) in getattr(bonds,'drawn',())))
    points=[];props={}
    for i,items in enumerate(vertices):
        names=Counter(s for s,*_ in items)
        name=max(names,key=lambda s:(names[s],s!='C'))
        points.append((name,*np.median([p for s,p,*_ in items if s==name],axis=0)))
        charges=[q for s,p,q,m in items if s==name and any(q)]
        if charges:props[i]=Counter(charges).most_common(1)[0][0]
    support=max(2,(len(graphs)+1)//2)
    selected=[]
    stereo={}
    drawn=set()
    for (a,b),items in pairs.items():
        if len(items)<support:continue
        order=Counter(o for _,o,_,_ in items).most_common(1)[0][0]
        marked=Counter(st for m,o,st,db in items if st)
        if order==1 and marked:
            (st,n),=marked.most_common(1)
            if n>=2 or any(st==x and m in ('base','text') for m,_,x,_ in items):
                stereo[a,b]=st
        if order==2 and any(db for _,_,_,db in items):drawn.add((a,b))
        selected.append((a,b,order))
    ions={k for k,p in props.items() if points[k][0] in ('Na','K','Li') and p[0]==1
          and sum(charge==p for _,_,charge,_ in vertices[k])>=support}
    live=sorted(ions|{k for a,b,_ in selected for k in (a,b)})
    if not 2<=len(live)<=999:raise ValueError('不同分辨率的结果不一致')
    ids={k:i for i,k in enumerate(live)}
    edges=Bonds([(ids[a],ids[b],o) for a,b,o in selected],
                {(ids[a],ids[b]):(ids[k],c) for (a,b),(k,c) in stereo.items()})
    edges.drawn={(ids[a],ids[b]) for a,b in drawn}
    edges.props={ids[i]:p for i,p in props.items() if i in ids}
    edges.review=''
    return [points[k] for k in live],edges,L

class Glyphs(list):
    def __init__(self,items):
        super().__init__(items)
        self.charges={}

def mark_charges(ink,height,selected):
    """Read isolated superscript strokes, never infer their sign from valence."""
    selected=Glyphs(selected)
    n,cc,stats,_=cv2.connectedComponentsWithStats((ink>70).astype('uint8'))
    # A detached deuteride can be printed as a superscript 2, H and
    # superscript minus. Do not confuse it with a subscript in H2O.
    if height>=8 and formula_net() is not None:
        for j,(s,cx,cy,width,cap,q,c) in enumerate(selected):
            if s!='H' or q*c<.74:continue
            x,y,w,h,area=stats[1:].T
            minus=(x>cx+.35*cap)&(x<cx+.77*cap)&(y<cy-.18*cap)&(y>cy-.59*cap)&(w>.22*cap)&(w<.66*cap)&(h<.4*w)
            if not minus.any():continue
            superscript=(x+w<cx-.38*cap)&(x+w>cx-.82*cap)&(y+h<cy+.12*cap)&(y+h>cy-.33*cap)&(h>.45*cap)&(h<.84*cap)
            if np.count_nonzero(superscript)!=1:continue
            box=tuple(stats[1:][superscript][0,:4])
            if any(t=='2' and p>.98 for t,p,_ in classify_formulas(ink,[box],formula_net())):
                selected[j]=('D',cx,cy,width,cap,q,c)
                selected.charges[j]=-1
    for k,(x,y,w,h,area) in enumerate(stats[1:],1):
        if not .26*height<=w<=.83*height or h>.80*height:continue
        if h<.39*w and area>.72*w*h:
            charge=-1
        elif .70*w<=h<=1.35*w and .13*w*h<area<.66*w*h:
            mask=cc[y:y+h,x:x+w]==k
            if min(mask[h//2].mean(),mask[:,w//2].mean())<.81:continue
            charge=1
        else:continue
        a,b=x+w/2,y+h/2
        near=[]
        for j,(ch,u,v,ww,hh,*_) in enumerate(selected):
            if ch not in ('N','O','S','P','B','Na','K','Cl','Br','D','Li'):continue
            if ww/2+.02*hh<abs(u-a)<ww/2+.68*hh and -.83*hh<b-v<-.14*hh:
                if charge<0 and ch not in ('O','N','B','S','Cl','Br','D'):continue
                near.append((abs(a-u)+abs(b-v),j))
        if not near:continue
        j=min(near)[1]
        selected.charges[j]=charge
        if not any(ch=='+' and abs(u-a)+abs(v-b)<.4*height for ch,u,v,*_ in selected):
            selected.append(('+',a,b,w,h,1.,1.))
    # On a small scan the arms of a superscript + can fall below the
    # component threshold. Require a darker centre and four light corners.
    if 3.7<height<9:
        for j,(ch,x,y,w,h,*_) in enumerate(selected):
            if ch!='N' or j in selected.charges:continue
            for sy in range(max(1,round(y-.82*h)),min(ink.shape[0]-1,round(y-.18*h))):
                for sx in range(max(1,round(x+.42*w)),min(ink.shape[1]-1,round(x+.55*w+.67*h))):
                    a=ink[sy-1:sy+2,sx-1:sx+2]
                    center=int(a[1,1])
                    if center<73:continue
                    arms=(a[0,1],a[2,1],a[1,0],a[1,2])
                    if min(arms)<max(22,.24*center) or max(arms)>.98*center:continue
                    if a[::2,::2].max()>.45*min(arms):continue
                    selected.charges[j]=1


    return circled_signs(ink,height,selected)

def printed_links(coords,symbols,edges,stereo,weights,tile,size,nlabels):
    """Short strokes between two printed atoms can be only a few pixels long."""
    pos=np.array(coords[:nlabels])
    offsets=np.linspace(-.21,.21,45)*size
    for i,p in enumerate(pos):
        lengths=np.linalg.norm(pos-p,axis=1)
        for j in np.flatnonzero((lengths>.76*size)&(lengths<1.31*size)):
            if j<=i or (i,j) in stereo:continue
            if symbols[i] in ('F','Cl','Br') and symbols[j] in ('F','Cl','Br'):continue
            d=pos[j]-p
            normal=np.array([-d[1],d[0]])/lengths[j]
            axis=p+np.linspace(.39,.61,13)[:,None]*d
            xy=(axis[:,None,:]+offsets[:,None]*normal).astype('float32')
            ink=cv2.remap(tile,xy,None,cv2.INTER_LINEAR)
            profile=ink.mean(axis=0)
            if profile.max()<45:continue
            on=profile>.45*profile.max()
            runs=np.count_nonzero(np.diff(np.r_[0,on,0])==1)
            if on[0] or on[-1] or not 1<=runs<=3 or abs(offsets[on].mean())>.11*size:
                continue
            if (ink[:,on].max(axis=1)>43).sum()<5:continue
            if (i,j) in edges:
                edges[i,j]=max(edges[i,j],int(runs))
            else:
                edges[i,int(j)]=int(runs)
                weights[i,int(j)]=.65

def ionic_strokes(features,coords,symbols,edges,stereo,weights,fac,size):
    """Disambiguate short N–O and N–N links when both formal charges are printed."""
    ink,_,_,_,rows=features
    labels=read_words(features)
    charges=[getattr(rows,'charges',{}).get(j,0) for j in sorted(labels)]
    local=np.asarray(coords[:len(charges)])
    def trace(i,j):
        d=local[j]-local[i]
        axis=local[i]+np.linspace(.41,.59,13)[:,None]*d
        v=np.array([-d[1],d[0]])
        xy=((axis[:,None,:]+np.linspace(-.18,.18,35)[:,None]*v)/fac).astype('float32')
        data=cv2.remap(ink,xy,None,cv2.INTER_LINEAR)
        return (data.max(axis=1)>56).sum()>=4
    for i,sign in enumerate(charges):
        if sign!=1 or symbols[i] not in ('N','S'):continue
        nearby=[int(j) for j in range(len(charges))
                if .72*size<np.linalg.norm(local[i]-local[j])<1.28*size and trace(i,j)]
        negative=[j for j in nearby if charges[j]==-1 and symbols[j] in ('O','N')]
        if len(negative)!=1:continue
        a=negative[0]
        targets={a:1}
        if symbols[i]=='N':
            other=[j for j in nearby if charges[j]==0 and symbols[j]==symbols[a]]
            if len(other)==1:
                b=other[0]
                if (local[a]-local[i])@(local[b]-local[i])<-.16*size**2:
                    targets[b]=2
                    if symbols[a]=='N':targets[a]=2
        for j,order in targets.items():
            k=tuple(sorted((i,j)))
            if symbols[j]=='O' and any(j in e and i not in e for e in edges):continue
            edges[k]=order
            weights[k]=.88
            stereo.pop(k,None)

def recover_counterions(result,features):
    nodes,bonds,L=result
    ink,x0,y0,height,rows=features
    for idx,charge in getattr(rows,'charges',{}).items():
        ch,x,y,_,_,q,c=rows[idx]
        if (ch,charge) not in {('D',-1),('Cl',-1),('Br',-1),('Na',1),('K',1),('Li',1)}:
            continue
        if q*c<.69:continue
        p=np.array([x+x0,y+y0])
        if min(np.linalg.norm(p-r[1:]) for r in nodes)<max(1.1*height,.49*L):continue
        if not hasattr(bonds,'props'):bonds.props={}
        bonds.props[len(nodes)]=(charge,2 if ch=='D' else 0)
        nodes.append(('H' if ch=='D' else ch,*p))
    return result

def extend_cut_wedges(result):
    """Join a short wedge ending just before a printed heteroatom (e.g. HN)."""
    nodes,edges,L=result
    if not edges.stereo:return result
    coords=np.asarray([r[1:] for r in nodes])
    val=np.zeros(len(nodes),int)
    for a,b,o in edges:
        val[a]+=o;val[b]+=o
    replace={}
    pairs={tuple(sorted((a,b))) for a,b,_ in edges}
    for pair,(a,kind) in edges.stereo.items():
        b=sum(pair)-a
        if nodes[b][0]!='C' or val[b]!=1:continue
        d=coords[b]-coords[a];n=np.linalg.norm(d)
        if not .35*L<n<.76*L:continue
        delta=coords-coords[a]
        t=delta@(d/n)
        off=abs(delta@np.array([-d[1],d[0]]))/n
        choices=[int(j) for j in np.flatnonzero((t>.86*L)&(t<1.52*L)&(off<.17*L))
                 if val[j]<{'N':3,'O':2}.get(nodes[j][0],0)
                 and tuple(sorted((a,j))) not in pairs]
        if len(choices)==1:
            j=choices[0]
            replace[b]=j;val[j]+=1;pairs.add(tuple(sorted((a,j))))
    if not replace:return result
    idx={a:j for j,a in enumerate(i for i in range(len(nodes)) if i not in replace)}
    out=[nodes[k] for k in idx]
    idx.update({i:idx[j] for i,j in replace.items()})
    result=Bonds([(idx[i],idx[j],o) for i,j,o in edges],
                 {(idx[i],idx[j]):(idx[k],v) for (i,j),(k,v) in edges.stereo.items()})
    result.drawn={(idx[i],idx[j]) for i,j in edges.drawn}
    result.props={idx[i]:v for i,v in getattr(edges,'props',{}).items()}
    result.review=edges.review
    return out,result,L

def recognize_strokes(im):
    """Use local stroke votes when the glyph and junction detectors are present."""
    if im.width*im.height>32000000:
        raise ValueError('选区超过 3200 万像素，请缩小选区')
    try:
        base=contour_graph(im)
    except (ValueError,RuntimeError,cv2.error):
        base=None
    try:
        if glyph_net() is not None and junction_net() is not None:
            candidates=alternate_graphs(im,base)
            chosen=verified_enlargement(im,candidates,pick_candidate(candidates))
            if chosen:
                method,stats,result=chosen
                nodes,edges,L=result
                edges.method=method
                if method!='base' and len(nodes)>75:
                    # The desktop adds exactly six white pixels before recognition.
                    # Several strokes cut by one edge are strong truncation evidence.
                    mask=_min_channel(im)<135
                    if min(mask.shape)>12 and not mask[:6].any() and not mask[:,:6].any():
                        if any(np.count_nonzero(np.diff(np.r_[False,line,False]))>=4
                               for line in (mask[6],mask[-7],mask[:,6],mask[:,-7])):
                            edges.review='选区边界截断了多处笔画，可能遗漏分子片段。'
                if not edges.review and method!='base':
                    if len(nodes)>75 and stats[3]>=max(4,len(nodes)*.04):
                        edges.review='多处键长异常，可能存在错连，请核对结构。'
                    elif stats[2]>=2:
                        edges.review='有多个元素或基团未能确认，请对照图中标记。'
                    elif any(np.linalg.norm(np.subtract(nodes[i][1:],nodes[j][1:]))<.46*L for i,j,_ in edges):
                        edges.review='存在异常短键，可能有重叠或断裂。'
                return result
    except (ValueError,RuntimeError,cv2.error,OSError):
        pass
    if base is None:
        raise ValueError('未找到可识别的键线，请框选一张清晰的结构图。')
    return base


def uncross_terminals(result,features):
    """Distinguish long straight bridges from nearby unconnected terminal strokes."""
    nodes,b,L=result
    if len(nodes)<8 or L<26:return result
    ink,x,y,*_=features
    pos=np.array([row[1:] for row in nodes])
    adj=[{} for _ in nodes]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    ar=np.array([i for i,(s,*_) in enumerate(nodes)
                 if s=='C' and len(adj[i]) in (2,3) and 2 in adj[i].values()],int)
    if len(ar)<6:return result
    def strip(i,j,start=0,end=1):
        d=pos[j]-pos[i]
        cross=np.array([-d[1],d[0]])/np.linalg.norm(d)
        axis=pos[i]-[x,y]+np.linspace(start,end,151)[:,None]*d
        pts=(axis[:,None]+np.arange(-.092*L,.092*L+.25,.5)[:,None]*cross).astype('float32')
        return cv2.remap(ink,pts,None,cv2.INTER_LINEAR).max(axis=1)
    removed=set()
    additions=[]
    points=list(nodes)
    # Terminal methyl carbons attached to a quaternary branch can end
    # just short of an unrelated ring vertex. Demand a clean white gap.
    for a,(symbol,*_) in enumerate(nodes):
        if symbol!='C' or len(adj[a])!=3:continue
        for j,o in adj[a].items():
            if o!=1 or tuple(sorted((a,j))) in b.stereo:continue
            if nodes[j][0]=='C':
                if a not in ar or len(adj[j])!=4 or sum(adj[j].values())!=4:continue
                if not any(len(adj[k])==1 for k in adj[j]):continue
            elif nodes[j][0]=='N':
                if len(adj[j])!=2 or sum(adj[j].values())!=2 or sum(adj[a].values())!=3:continue
            else:continue
            length=np.linalg.norm(pos[j]-pos[a])
            if not .82*L<length<1.31*L:continue
            # Test connectivity in the original pixels, independent of
            # the averaged vertex coordinates from multiple candidates.
            near=[k for k in adj[a] if k!=j]
            pt=pos[a]-[x,y]
            origin=np.maximum(0,np.floor(pt-.60*L)).astype(int)
            end=np.ceil(pt+.60*L).astype(int)
            roi=ink[origin[1]:end[1],origin[0]:end[0]]
            if roi.size==0:continue
            n,ids=cv2.connectedComponents((roi>36).astype('uint8'))
            if n<3:continue
            yy,xx=np.nonzero(ids)
            pix=np.column_stack((xx,yy))+origin+[x,y]
            def component(k):
                d=np.linalg.norm(pix-(.63*pos[a]+.37*pos[k]),axis=1)
                t=d.argmin()
                return ids[yy[t],xx[t]] if d[t]<(.15 if nodes[j][0]=='N' else .09)*L else 0
            one,two,spur=[component(k) for k in (*near,j)]
            if not spur or one!=two or not one or spur==one:continue
            pts=pix[ids[yy,xx]==spur]
            tip=pts[np.linalg.norm(pts-pos[a],axis=1).argmin()]
            if np.linalg.norm(tip-pos[a])>.21*L:continue
            removed.add(tuple(sorted((a,j))))
            additions.append((j,len(points),1))
            points.append(('C',*tip))
    for ix,a in enumerate(ar):
        if len(adj[a])!=2:continue
        delta=pos-pos[a];lengths=np.linalg.norm(delta,axis=1)
        for k in ar[ix+1:]:
            if not 1.55*L<lengths[k]<2.60*L or len(adj[k])!=2 or k in adj[a]:continue
            u=delta[k]/lengths[k]
            along=delta@u
            off=np.abs(delta@[-u[1],u[0]])
            if np.any((along>.16*L)&(along<lengths[k]-.16*L)&(off<.15*L)):continue
            if any(a in t[:2] or k in t[:2] for t in additions):continue
            if strip(a,k,.02,.98).min()>75:additions.append((int(a),int(k),1))
    # A straight single stroke has no implicit carbon at its middle.
    # Merge two dead ends only when there are no intervening junctions.
    for a in ar:
        if len(adj[a])!=3:continue
        for j,o in adj[a].items():
            if o!=1 or nodes[j][0]!='C' or len(adj[j])!=1:continue
            u=pos[j]-pos[a];length=np.linalg.norm(u)
            if not .36*L<length<1.85*L:continue
            u/=length
            d=pos-pos[a]
            along=d@u
            off=np.abs(d@np.array([-u[1],u[0]]))
            candidates=ar[(along[ar]>1.56*L)&(along[ar]<2.65*L)&(off[ar]<.13*L)]
            for k in candidates:
                if k in adj[a] or len(adj[k])!=2 or any(k in t[:2] for t in additions):continue
                between=set(np.flatnonzero((along>.22*L)&(along<along[k]-.20*L)&(off<.15*L)))
                if between!={j} or strip(a,k,.07,.93).min()<60:continue
                removed.add(tuple(sorted((a,j))));additions.append((int(a),int(k),1))
                break
    if not removed and not additions:return result
    e=[(a,c,o) for a,c,o in b if tuple(sorted((a,c))) not in removed]+additions
    excluded={i for pair in removed for i in pair}-{k for a,c,_ in e for k in (a,c)}
    idx={k:i for i,k in enumerate(j for j in range(len(points)) if j not in excluded)}
    out=Bonds([(idx[i],idx[j],o) for i,j,o in e],
        {(idx[i],idx[j]):(idx[k],t) for (i,j),(k,t) in b.stereo.items() if tuple(sorted((i,j))) not in removed})
    out.props={idx[k]:p for k,p in getattr(b,'props',{}).items() if k in idx}
    out.drawn={(idx[i],idx[j]) for i,j in b.drawn}
    out.review=b.review
    return [points[k] for k in idx],out,L


def isolate_drawing(im):
    """Remove detached lines of prose, table rules and record aromatic circles."""
    if im.width*im.height>32000000:raise ValueError("选区超过 3200 万像素")
    ink=255-_min_channel(im)
    mask=(ink>52).astype('uint8')
    h,w=mask.shape
    _,ids,stats,_=cv2.connectedComponentsWithStats(mask)
    if len(stats)>12000:return im,[]
    erase=set()
    rings=[]
    # A table rule spans almost the whole selection, with no attached bonds.
    for i,(x,y,a,b,v) in enumerate(stats[1:],1):
        if (a>.73*w and a>max(120,65*b)) or (b>.73*h and b>max(120,65*a)):
            erase.add(i)
    # Dense text runs on one baseline. Never strip condensed formulas
    # adjoining a drawn bond; require whitespace around the entire run.
    chars=[(int(x),int(y),int(a),int(b),i) for i,(x,y,a,b,v) in enumerate(stats[1:],1)
           if 3<=b<max(w,h)*.10 and .09*b<a<1.68*b and v>.10*a*b and i not in erase]
    if len(chars)>=6 and len(chars)<2000:
        cap=type_size(ink)
        chars.sort()
        used=set()
        for ix,(x,y,a,b,i) in enumerate(chars):
            if i in used:continue
            run=[i];right=x+a;top=y;bottom=y+b
            for xx,yy,aa,bb,j in chars[ix+1:]:
                if xx>right+.94*b:break
                if j in used or not .46*b<bb<1.61*b:continue
                if abs(yy+bb*.64-y-b*.64)>.41*b or xx<right-.35*b:continue
                right=xx+aa;run.append(j)
                top=min(top,yy);bottom=max(bottom,yy+bb)
            if len(run)<6 or right-x<3.6*b:continue
            # Hashed wedges look like regularly spaced short vertical bars.
            # Require actual letter-shaped components at the document cap height.
            bx,by,bw,bh,ba=stats[run].T
            if b<cap*.52 or np.count_nonzero((bw>.44*bh)&(ba<.81*bw*bh))<3:
                continue
            used.update(run)
            # Punctuation and nearby caption lines belong to the text,
            # large components and crossing bonds do not.
            nearby=set(np.unique(ids[max(top-b,0):bottom+b,max(x-b,0):right+b]))-{0}-erase-set(run)
            if any(max(stats[j,2:4])>1.87*b for j in nearby):continue
            if any(stats[j,2]>1.05*b and stats[j,3]<.3*b and
                   top<stats[j,1]<bottom for j in nearby):continue
            erase.update(run)
            erase.update(j for j in nearby if stats[j,2]<.64*b and stats[j,3]<.68*b)
    for i,ring in find_circles(ink,ids,stats,erase):
        erase.add(i);rings.append(ring)
    lifted=None
    if max(w,h)<=1120 and len(stats)<350:
        _,cc,parts,_=cv2.connectedComponentsWithStats((ink>(70 if max(w,h)<=600 else 81)).astype('uint8'))
        more=set()
        for i,(cx,cy,r) in find_circles(ink,cc,parts,set()):
            if any(np.hypot(cx-u,cy-v)<.4*t for u,v,t in rings):continue
            rings.append((cx,cy,r));more.add(i)
        if more:lifted=np.isin(cc,list(more))
    if not erase and lifted is None:return im,[]
    flag=np.zeros(len(stats),np.uint8)
    flag[list(erase)]=1
    clean=np.asarray(im.convert('RGB')).copy()
    removed=flag[ids]
    if lifted is not None:removed[lifted]=1
    clean[cv2.dilate(removed,np.ones((3,3),np.uint8)).astype(bool)]=255
    return Image.fromarray(clean),rings

def aromatic_circles(result,rings):
    """Translate printed inscribed circles into a consistent Kekulé assignment."""
    nodes,b,L=result
    mol=Chem.MolFromMolBlock(block(*result),sanitize=False,removeHs=False)
    if mol is None or mol.GetNumAtoms()!=len(nodes):return False
    pos=np.array([p[1:] for p in nodes])
    cycles=[list(r) for r in Chem.GetSymmSSSR(mol) if len(r) in (5,6)]
    for x,y,r in rings:
        cycle=next((c for c in cycles if np.linalg.norm(pos[c].mean(axis=0)-[x,y])<.32*r),None)
        if not cycle:return False
        for i,j in zip(cycle,cycle[1:]+cycle[:1]):
            bond=mol.GetBondBetweenAtoms(i,j)
            bond.SetIsAromatic(True);bond.SetBondType(Chem.BondType.AROMATIC)
            mol.GetAtomWithIdx(i).SetIsAromatic(True)
    try:
        mol.UpdatePropertyCache(False)
        Chem.Kekulize(mol,clearAromaticFlags=True)
    except (ValueError,RuntimeError):return False
    b[:]=[(i,j,int(mol.GetBondBetweenAtoms(int(i),int(j)).GetBondTypeAsDouble())) for i,j,_ in b]
    return True

def single_drawing(im):
    prepared,circles=isolate_drawing(detached_notes(strip_atom_numbers(im)))
    try:
        result=recognize_strokes(prepared)
        if max(prepared.size)<800 and 10<result[2]<44:
            ink,u,v=prepare_ink(prepared)
            pts,bonds,L=result
            if bonds:L=float(np.median([np.hypot(pts[i][1]-pts[j][1],pts[i][2]-pts[j][2]) for i,j,o in bonds]))
            waves=crossed_wave(ink,L)
            if waves:
                restored=straighten_wave(prepared,ink,u,v,waves,L)
                try:
                    proposal=recognize_strokes(restored)
                    if Chem.MolFromMolBlock(block(*proposal)) is not None:
                        result=proposal
                        result[1].review='检测到横跨支链的波浪线，暂按两个末端键解析。也可能是连接点标记，请核对。'
                except (ValueError,RuntimeError,cv2.error):pass
        result=disentangle_crossings(prepared,result)
        result=cage_projection(prepared,result)
        recover_cage(prepared,result)
        close_conjugated_loop(prepared,result)
        restore_long_rails(prepared,result)
        amide_at_h(prepared,result)
        long_ring_wedge(prepared,result)
        long_ether(prepared,result)
        overlapping_hydrogens(prepared,result)
        long_carbonyl_path(prepared,result)
        result=split_colored_crossings(prepared,result)
        result=resolve_dense_links(prepared,result)
        dense_amide_links(prepared,result)
        separate_charged_ester(prepared,result)
        recover_solid_to_letter(prepared,result)
        terminal_nitrile(prepared,result)
        extend_alkynes(prepared,result)
        missing_terminal_rail(prepared,result)
        restore_imines(prepared,result)
        distinguish_terminal_hash(prepared,result)
        check_wave_ends(prepared,result)
        suppress_wavy_stereo(prepared,result)
        inspect_projected_strokes(prepared,result)
        long_separate_strokes(prepared,result)
        shaded_chairs(prepared,result)
        adjacent_nh_ends(prepared,result)
        split_ring_contacts(prepared,result)
        duplicated_wedge_branches(prepared,result)
        projected_hatches(prepared,result)
        iminium_rings(prepared,result)
        long_amide_midpoint(prepared,result)
        oxyanion_marks(prepared,result)
        recover_terminal_h_groups(prepared,result)
        outer_ring_links(prepared,result)
        chromatic_oxygen(prepared,result)
        compressed_carbonyl(prepared, result)
        hashed_corner(prepared,result)
        reread_stacked_atom(prepared,result)
        colored_ion_marks(prepared,result)
        overlapping_hydrogens(prepared,result)
        duplicate_long_ray(prepared,result)
        valence_contact(prepared,result)
        resolve_blurred_hexagons(prepared,result)
        faint_terminal_oxygen(prepared,result)
        if len(result[0])>=60:recover_solid_to_letter(prepared,result)
        oxygen_partner(prepared,result)
        complete_heteroring(prepared,result)
        read_occluded_amines(prepared,result)
        two_crossings(prepared,result)
        crossed_rails(prepared,result)
        overlapped_fluorine(prepared,result)
        separate_close_vertices(prepared,result)
        short_colored_exit(prepared,result)
        inspect_wedge_ends(prepared,result)
        straight_ring_spans(prepared,result)
        tapered_single(prepared,result)
        faint_hash_end(prepared,result)
        secondary_imines(prepared,result)
        directed_conjugation(prepared,result)
        suppress_wavy_stereo(prepared,result)
        if circles and not aromatic_circles(result,circles):
            result[1].review='疑似环内芳香圈，未能确定键级，请核对原图。'
        return result
    except (ValueError,RuntimeError,cv2.error):
        if prepared is im:raise
        return recognize_strokes(im)


_FORMULAS = ['?', 'C', 'O', 'N', 'H', 'S', 'F', 'Cl', 'Br', 'P', 'I', 'B', 'D', 'Si', 'Na', 'K', 'Li', 'R', 'Zn', 'Cu', 'Mg', 'Al', 'U', 'Se', 'Sn', 'Hg', 'Ag', 'Ca', 'Pt', 'Fe', 'CH3', 'H3C', 'CH2', 'H2C', 'CH', 'HC', 'NH', 'HN', 'NH2', 'H2N', 'NH3', 'H3N', 'OH', 'HO', 'SH', 'HS', 'PH', 'HP', 'N+', 'O-', 'N-', 'S+', 'B-', 'Na+', 'K+', 'Cl-', 'Br-', 'D-', 'NH3+', '+H3N', 'NH2+', '+H2N', 'N+H', 'Me', 'OMe', 'MeO', 'SMe', 'MeS', 'NMe', 'MeN', 'NMe2', 'Me2N', 'NHMe', 'MeHN', 'Et', 'OEt', 'EtO', 'SEt', 'EtS', 'NEt2', 'Et2N', 'Ph', 'OPh', 'PhO', 'Bn', 'OBn', 'BnO', 'Ac', 'OAc', 'AcO', 'NHAc', 'AcHN', 'tBu', 't-Bu', 'iPr', 'i-Pr', 'nBu', 'Bu', 'Pr', 'Boc', 'OBoc', 'BocO', 'NHBoc', 'BocHN', 'NBoc', 'BocN', 'Cbz', 'TBS', 'TMS', 'Ts', 'OTs', 'TsO', 'Ms', 'OMs', 'Tf', 'OTf', 'CF3', 'F3C', 'CF2', 'CHF2', 'F2HC', 'OCF3', 'F3CO', 'CCl3', 'Cl3C', 'Br3C', 'NO2', 'O2N', 'NO', 'ON', 'CN', 'NC', 'N3', 'NCS', 'NCO', 'COOH', 'HOOC', 'CO2H', 'HO2C', 'CO2Me', 'MeO2C', 'CO2Et', 'EtO2C', 'CO2CH3', 'H3CO2C', 'CHO', 'OHC', 'OCH3', 'H3CO', 'SCH3', 'H3CS', 'NHCH3', 'H3CHN', 'NCH3', 'H3CN', 'CH2OH', 'HOCH2', 'CH2Cl', 'ClCH2', 'CH2Br', 'BrCH2', 'C2H5', 'H5C2', 'C3H7', 'C4H9', 'C6H5', 'H5C6', 'OC2H5', 'H5C2O', 'CH2CH3', 'H3CH2C', 'CH3CH2', 'CH2Ph', 'PhCH2', 'SO2', 'SO2NH2', 'H2NO2S', 'SO3H', 'HO3S', 'SO2CH3', 'H3CO2S', 'OSO2NH2', 'NHCOCH3', 'H3COCHN', 'COCH3', 'H3COC', 'COCl', 'ClOC', 'CONH2', 'H2NOC', 'B(OH)2', '(HO)2B', 'N(CH3)2', '(CH3)2N', 'R1', 'R2', 'R3', 'R4', 'R5', 'R6', 'R7', 'R8', 'R9', '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '+', '-', 'CH3O', 'CH3S', 'CH3N', 'C2H5O', 'EtOOC', 'COOEt', 'COOMe', 'MeOOC', 'COOCH3', 'H3COOC', 'CH3OOC', 'COOC2H5', 'C2H5OOC', 'C6H5O', 'OC6H5', 'COOtBu', 'tBuOOC', 'CO2tBu', 'tBuO2C', 'CO2Bn', 'BnO2C', 'CO2Ph', 'PhO2C', 'H2NOCO', 'OCONH2', 'OTBS', 'TBSO', 'OTMS', 'TMSO', 'MOM', 'OMOM', 'MOMO', 'NHCbz', 'CbzHN', 'OCbz', 'CbzO', 'TBDMS', 'OTBDMS', 'TBDMSO', 'TBDPS', 'OTBDPS', 'TBDPSO', 'NHTs', 'TsHN', 'CF2H', 'CF2CF3', 'C2F5', 'F5C2', 'F3CF2C', 'CH2F', 'CHCl2', 'CH2I', 'CF3O', 'CF3S', 'F3CS', 'SCF3', 'CH3CH2O', 'OCH2CH3', 'SO2CF3', 'CF3SO2', 'F3CO2S', 'NHSO2CH3', 'CH3SO2HN', 'SO3Na', 'NaO3S', 'CO2Na', 'NaO2C', 'COONa', 'NaOOC', 'CO2K', 'KO2C', 'COOK', 'KOOC', 'SO2Me', 'MeO2S', 'SO2Cl', 'ClO2S', 'SO2Et', 'SPh', 'PhS', 'SAc', 'AcS', 'NHPh', 'PhHN', 'NPh', 'PhN', 'PPh3', 'Ph3P', 'O2S', 'SiMe3', 'Me3Si', 'SiPh3', 'Ph3Si', 'iBu', 'n-Bu', 'sBu', 'nPr', 'n-Pr', 'iPrO', 'OiPr', 'tBuO', 'OtBu', 'tertBu', 'R10', 'R11', 'R12', 'X', 'Y', 'Z', 'M', 'Ar', 'R*', '*', 'NH+', '+NH', 'SO3-', '-O3S', 'COO-', '-OOC', 'CO', 'CH2O', 'OCH2', 'CH2N', 'NCH2', 'O2', 'H2O', 'CH4', 'HCl', 'NH4+', '+H4N', 'C5H11', 'C6H13', 'C7H15', 'C8H17', 'C9H19', 'C10H21', 'C11H23', 'C12H25', 'OC3H7', 'OC4H9', 'OC5H11', 'OC6H13', 'OC7H15', 'OC8H17', 'C3H7O', 'C4H9O', 'C5H11O', 'C6H13O', 'C7H15O', 'C8H17O', 'CF2Br', 'BrCF2', 'CF2Cl', 'ClCF2', 'SO3', 'OSO3H', 'HO3SO', 'NTs', 'TsN', 'NCbz', 'CbzN', 'NAc', 'AcN', 'NBn', 'BnN', 'NHSO2', 'SO2NH', 'CONH', 'NHCO', 'NMe3+', 'NEt3+', 'ONa', 'NaO', 'OK', 'KO', 'OLi', 'LiO', 'Bpin', 'pinB', 'COPh', 'PhOC', '(CH2)2', '(CH2)3', '(CH2)4', '(CH2)5', '(CH2)6', '(CH2)7', '(CH2)8', '(CH2)9']
@lru_cache(1)
def formula_net():
    from pathlib import Path
    p=Path(__file__).with_name('ocsr_formula.onnx')
    if not p.is_file():return None
    buf=np.frombuffer(p.read_bytes(),np.uint8)
    if hasattr(cv2.dnn,'ENGINE_CLASSIC'):
        return cv2.dnn.readNetFromONNX(buf,cv2.dnn.ENGINE_CLASSIC)
    return cv2.dnn.readNetFromONNX(buf)

def formula_boxes(ink,cap):
    # Whole words and subscripts are classified together. A component
    # longer than a label vertically is part of the skeleton, not text.
    _,ids,stats,_=cv2.connectedComponentsWithStats((ink>58).astype('uint8'))
    candidates=[]
    for i,(x,y,w,h,a) in enumerate(stats[1:],1):
        if w>11.95*cap or h>1.75*cap or max(w,h)<.27*cap:continue
        if h<.32*cap and w>.91*cap:continue
        if w*h>12 and not .106< a/(w*h) <1.01:continue
        candidates.append((int(x),int(y),int(w),int(h),i))
    if len(candidates)>2300:return []
    candidates.sort()
    words=[]
    seen=set()
    for idx,(x,y,w,h,i) in enumerate(candidates):
        if i in seen:continue
        parts=[i];left=x;right=x+w;top=y;bottom=y+h
        cy=y+h*.50
        for u,v,a,b,j in candidates[idx+1:]:
            if u>right+max(1,.43*cap):break
            if j in seen or max(v+b,bottom)-min(top,v)>1.64*cap:continue
            if abs(v+b*.50-cy)>(.74 if b<.83*cap or h<.83*cap else .40)*cap:continue
            if u<right-.30*cap and abs(v+b*.50-cy)>.44*cap:continue
            right=max(right,u+a);top=min(top,v);bottom=max(bottom,v+b)
            if b>h:cy=v+b*.50;h=b
            parts.append(j)
        seen.update(parts)
        w=right-left;h=bottom-top
        if not .61*cap<h<1.74*cap or not .25*cap<w<12.50*cap:continue
        patch=ink[top:bottom,left:right]
        if np.count_nonzero(patch>58)<.14*patch.size:continue
        words.append((left,top,w,h))
    return words

def classify_formulas(ink,boxes,net):
    found=[]
    for start in range(0,len(boxes),8):
        chunk=boxes[start:start+8]
        data=np.zeros((8,1,24,80),np.float32)
        for i,(x,y,w,h) in enumerate(chunk):
            f=min(20/h,74/w)
            a=max(1,round(w*f));b=max(1,round(h*f))
            u,v=(80-a)//2,(24-b)//2
            image=cv2.resize(ink[y:y+h,x:x+w],(a,b),interpolation=cv2.INTER_LINEAR)
            data[i,0,v:v+b,u:u+a]=image/max(1,int(image.max()))
        with _net_lock:
            net.setInput(data)
            scores=net.forward()
        for box,row in zip(chunk,scores):
            idx=int(np.argmax(row))
            conf=1./np.exp(row-row[idx]).sum()
            if 0<idx<len(_FORMULAS):found.append((_FORMULAS[idx],float(conf),box))
    return found

_EXTRA_GROUPS={
    'SO3Na':'S(=O)(=O)[O-].[Na+]','NaO3S':'S(=O)(=O)[O-].[Na+]',
    'CH3O':'OC','CH3S':'SC','CH3N':'NC','C2H5O':'OCC',
    'COOEt':'C(=O)OCC','EtOOC':'C(=O)OCC','COOMe':'C(=O)OC','MeOOC':'C(=O)OC',
    'COOCH3':'C(=O)OC','CH3OOC':'C(=O)OC','H3COOC':'C(=O)OC','COOC2H5':'C(=O)OCC','C2H5OOC':'C(=O)OCC',
    'C2H5':'CC', 'H5C2':'CC','C3H7':'CCC','C4H9':'CCCC','C6H5':'C1=CC=CC=C1','H5C6':'C1=CC=CC=C1',
    'OC2H5':'OCC','H5C2O':'OCC','CH3CH2':'CC','SEt':'SCC','EtS':'SCC','NEt2':'N(CC)CC','Et2N':'N(CC)CC',
    'OPh':'Oc1ccccc1','PhO':'Oc1ccccc1','CHO':'C=O','OHC':'C=O','HOOC':'C(=O)O',
    't-Bu':'C(C)(C)C','i-Pr':'C(C)C','Bu':'CCCC','nBu':'CCCC','Pr':'CCC',
    'SCH3':'SC','H3CS':'SC','NHCH3':'NC','H3CHN':'NC','NCH3':'NC','H3CN':'NC',
    'CH2Cl':'CCl','ClCH2':'CCl','CH2Br':'CBr','BrCH2':'CBr','CH2Ph':'Cc1ccccc1','PhCH2':'Cc1ccccc1',
    'OCF3':'OC(F)(F)F','F3CO':'OC(F)(F)F','CHF2':'C(F)F','F2HC':'C(F)F',
    'SO2NH2':'S(=O)(=O)N','H2NO2S':'S(=O)(=O)N','SO3H':'S(=O)(=O)O','HO3S':'S(=O)(=O)O',
    'SO2CH3':'S(=O)(=O)C','H3CO2S':'S(=O)(=O)C','OSO2NH2':'OS(=O)(=O)N',
    'NHCOCH3':'NC(C)=O','H3COCHN':'NC(C)=O','COCH3':'C(C)=O','H3COC':'C(C)=O','COCl':'C(=O)Cl',
    'ClOC':'C(=O)Cl','CONH2':'C(N)=O','H2NOC':'C(N)=O','B(OH)2':'B(O)O','(HO)2B':'B(O)O',
    'N(CH3)2':'N(C)C','(CH3)2N':'N(C)C','N3':'N=[N+]=[N-]','NCS':'N=C=S','NCO':'N=C=O'
}

def formula_info(tag):
    motif=_GROUPS.get(tag,('',_EXTRA_GROUPS.get(tag,'')))[1]
    sign=0;iso=0
    if motif:
        sym='Si' if motif.startswith('[Si]') else motif.lstrip('[')[0]
    elif tag.startswith('R') and (tag=='R' or tag[1:].isdigit()):
        sym='*';iso=int(tag[1:] or 0)
    elif tag in ('CH','CH2','CH3','HC','H2C','H3C','Me'):
        sym='C'
    elif tag in ('NH','NH2','HN','H2N','NH3','H3N','NH3+','+H3N','NH2+','+H2N','N+H'):
        sym='N';sign=int('+' in tag)
    elif tag in ('OH','HO','SH','HS','PH','HP'):
        sym=tag.replace('H','')
    elif tag in ('SiH3','SiH2','H3Si','H2Si'):
        sym='Si'
    elif tag.rstrip('+-') in ('C','N','O','S','F','Cl','Br','P','I','B','D','Si','Na','K','Li','Zn','Cu','Mg','Al','Se','Sn','Hg','Ag','Ca','Pt','Fe'):
        sym=tag.rstrip('+-')
        sign=int('+' in tag)-int('-' in tag)
        if sym=='D':sym='H';iso=2
    else:
        parsed=condensed_chain(tag)
        if not parsed:return None
        motif=parsed[0];sym=motif[0]
    return sym,motif,sign,iso


def formula_labels(features):
    ink,x0,y0,h,rows=features
    net=formula_net()
    if net is None:return features
    cap=h or type_size(ink)
    if cap<3:return features
    boxes=formula_boxes(ink,cap)
    simple_boxes=set(boxes)
    if cap<10:
        boxes.extend(sorted((set(grouped_boxes(ink,cap,rows))|set(subscripts_between(rows,ink,cap)))-simple_boxes))
    boxes.extend(sorted(set(label_strips(ink,cap,rows))-set(boxes)))
    spelled=sorted(spelled_formulas(rows,cap,ink),key=lambda r:-len(r[0]))
    if not boxes and not spelled:return features
    revised=Glyphs([])
    revised.words={}
    revised.names={}
    revised.joins=[]
    revised.isotopes={}
    removed=set()
    reversed_words=('H3Si H2Si NaO3S CH3O CH3S CH3N C2H5O EtOOC MeOOC CH3OOC H3COOC C2H5OOC HC H2C H3C HN H2N H3N +H3N +H2N HO HS HP MeO MeS MeN Me2N MeHN EtO EtS Et2N PhO BnO AcO AcHN '
         'BocO BocHN BocN TsO F3C F2HC F3CO Cl3C O2N NC HOOC HO2C MeO2C EtO2C H3CO2C OHC H3CO H3CS H3CHN H3CN '
         'H5C2O H3CH2C H2NO2S HO3S H3CO2S H3COCHN H3COC ClOC H2NOC (HO)2B (CH3)2N').split()
    proposals=list(sodium_sulfonates(ink,cap,rows,boxes,net))+spelled+classify_formulas(ink,boxes,net)
    if any(r[0] in ('Tf','Ts','Bn','Ms','Me','Et','Ac','Boc','Ph','TMS','TBS') for r in proposals):
        # A standalone abbreviation and its bonded oxygen sometimes
        # belong to separate connected components in a scan.
        more=[]
        for word,score,(x,y,w,z) in proposals:
            if word not in ('Tf','Ts','Bn','Ms','Me','Et','Ac','Boc','Ph','TMS','TBS') or score<.85:continue
            for symbol,a,b,u,v,q,c in rows:
                if symbol not in ('O','N','S') or q*c<.61 or abs(y+z/2-b)>.22*cap:continue
                if not .22*cap<abs(a-(x+.5*w))-.5*w<.91*cap:continue
                left=max(0,min(x,round(a-.53*u)));top=max(0,min(y,round(b-.54*v)))
                end=min(ink.shape[1],max(x+w,round(a+.53*u)))
                bottom=min(ink.shape[0],max(y+z,round(b+.54*v)))
                if end>left and bottom>top:more.append((left,top,end-left,bottom-top))
        if more:proposals.extend(classify_formulas(ink,sorted(set(more)),net))
    unbound=[]
    for t,q,(x,y,w,z) in proposals:
        if q<.97 or t not in ('CH4','H2O','HCl'):continue
        pad=max(3,round(.40*cap))
        roi=ink[max(0,y-pad):y+z+pad,max(0,x-pad):x+w+pad]
        if not roi.size or max(roi[[0,-1]].max(),roi[:,[0,-1]].max())>=44:continue
        unbound.append(({'CH4':'C','H2O':'O','HCl':'Cl'}[t],x0+x+.5*w,y0+y+.5*z))
    rows.unbound=revised.unbound=unbound
    stacked_sulfonyl(ink,cap,rows,revised,removed,proposals)
    for name,score,box in extra_readings(ink,cap,boxes,proposals):
        if name in ('H3C','CH3'):
            # Close stacked methyls can have interleaved subscripts.
            # Retain the independent glyph positions in that case.
            x,y,w,z=box
            close=[t for t,u,v,*_ in rows if x-cap<u<x+w+cap and
                   .78*cap<abs(v-y-.5*cap)<1.55*cap]
            if 'H'in close and 'C'in close:continue
        proposals.append((name,score,box))
    proposals.extend(list(methylene_labels(rows,cap,proposals)))
    # A short connector may itself be part of a longer terminal label.
    # In EtOOC, for instance, the Et strokes must not count as an exit.
    full=[q for q in proposals if q[1]>.995 and (len(q[0])>=5 or q[0]in ("HOOC","COOH")) and formula_info(q[0])is not None]
    def substring(q):
        tag,confidence,(x,y,w,h)=q
        if tag not in _LINKS or confidence<.976:return False
        return any((len(t)>=len(tag)+2 or t in ("HOOC","COOH") and tag in ("OOC","COO")) and tag in t and abs(y-b)<.49*cap and
                   x>a-.23*cap and x+w<a+u+.23*cap and u-w>.58*cap
                   for t,_,(a,b,u,z) in full)
    proposals=[q for q in proposals if not substring(q)]
    proposals.sort(key=lambda r: -(r[1]+(.035 if r[1]==1. and (r[0] in _LINKS or len(r[0])>=8) else 0)+(.022+.002*min(10,len(r[0])-3) if len(r[0])>2 else 0)))
    for tag,prob,(x,y,w,z) in proposals:
        if (x,y,w,z) not in simple_boxes and (len(tag)<2 or prob<.95):continue
        # A short piece of the incoming line can resemble a leading C
        # before OCH3. Check for ink at both cap-height margins.
        if tag in ('OHC','CHO') and w>1.74*cap:
            # Terminal OH with a short slanting bond inside the word box
            # can look like OHC. Require ink through the height of the C.
            smaller=tag.strip('C')
            right=tag[-1]=='C'
            if any(t==smaller and conf>.976 and abs(y-r)<.29*cap and
                   .38*cap<w-u<1.22*cap and
                   abs((a-x)if right else(a+u-x-w))<.25*cap
                   for t,conf,(a,r,u,v)in proposals):
                edge=max(2,round(.66*cap))
                lo=x+w-edge if right else x
                tip=ink[y:y+z,lo:lo+edge]
                if tip.size and np.sum(tip.max(axis=1)>51)<.58*cap:continue
        if tag=='COCH3' and any(t=='OCH3' and score>.975 and abs(oy-y)<.31*cap and
                .19*cap<ox-x<.77*cap and abs(ow+ox-w-x)<.27*cap
                for t,score,(ox,oy,ow,oh) in proposals):
            left=ink[y:y+max(2,round(cap)),x:x+max(2,round(.55*cap))]
            if left.size and (left.max(axis=1)>55).mean()<.68:continue
        if tag in _LINKS and prob>=.976 and exits_on_both_sides(ink,(x,y,w,z),cap):
            inner={j for j,r in enumerate(rows) if x-.11*cap<r[1]<x+w+.11*cap and y-.16*cap<r[2]<y+z+.16*cap}
            if inner & removed:continue
            chain=_LINKS[tag]
            left=len(revised)
            sites=np.linspace(x+.41*cap,x+w-.42*cap,len(chain)//2)
            for symbol,motif,u in zip(chain[::2],chain[1::2],sites):
                revised.names[len(revised)]='SO2' if motif=='S(=O)=O' else 'carbonyl' if motif=='C=O' else symbol
                revised.words[len(revised)]=(symbol,motif)
                revised.append((symbol,u,y+cap*.5,.84*cap,cap,1.,prob))
            revised.append(('_',x+.5*w,y+.5*z,.94*w,z,1.,prob))
            revised.joins.append(tuple(range(left,left+len(sites))));removed.update(inner)
            continue
        info=formula_info(tag)
        if info is None or prob<.63:continue
        symbol,motif,charge,iso=info
        if charge and not any(t=='+' and x-.1*cap<a<x+w+.1*cap and y-.1*cap<b<y+z*.72 and
                              (cap<10 or q*c>.78) for t,a,b,_,_,q,c in rows):
            continue
        overlaps=[j for j,r in enumerate(rows) if x-.14*cap<r[1]<x+w+.14*cap and y-.13*cap<r[2]<y+z+.13*cap]
        known=[j for j in overlaps if rows[j][-1]*rows[j][-2]>.68]
        if set(overlaps)&removed:continue
        if tag in ('H5C6','C6H5') and any(rows[j][0]=='3' for j in overlaps):continue
        if tag in ('SH','HS') and any(rows[j][0] in ('O','N') for j in known) and not any(
                rows[j][0]=='S' for j in overlaps):continue
        if motif and prob<(.972 if cap>=10 else .865):continue
        if symbol=='*' and (not any(rows[j][0]=='R' for j in overlaps) or prob<.80):continue
        if tag in ('N3','NCO','NCS','NO2','O2N') and prob<.963:continue
        simple=tag==symbol or tag=='D'
        if simple:
            if tag in ('C','H','I') or prob<.925:continue
            if any(rows[j][0]==tag for j in overlaps):continue
            if known and prob<.997:continue
            if tag not in ('S','Cl','Br','F','O','N','P','B') and prob<.985:continue
        else:
            if w<cap*.92 or prob<(.84 if not overlaps else .72):continue
            if len(tag)>2 and w<cap*1.32:continue
            if not motif and not charge and not iso and symbol not in ('C','*','Si') and any(rows[j][0]==symbol for j in overlaps):
                continue
        # Use the coordinates of the printed attachment atom when possible.
        cy=y+z/2
        if z>1.10*cap and any(k.isdigit() for k in tag):
            cy=y+cap*.50 if not tag.startswith('R') else y+z-cap*.50
        if simple or tag in ('Me','Bu','Et','Ts','Ms','Bn','Ph','Boc','Pr','Tf','TMS','TBS','Cbz','iPr','tBu','i-Pr','t-Bu'):
            cx=x+w/2
        elif tag in ('C2H5','C3H7','C4H9','C6H5','C2F5') or (tag.startswith('C') and 'H' in tag and tag[1:2].isdigit() and tag[-1:].isdigit()):
            cx=group_anchor(ink,cap,x,y,w,z)
        elif tag in reversed_words or tag in _REVERSED or (condensed_chain(tag) or ('',False))[1]:cx=x+w-.42*cap
        elif tag in ('H5C2','H5C6','CH3CH2','HOCH2','ClCH2','BrCH2','PhCH2'):
            cx=x+w-(.85 if tag in ('H5C2','H5C6') else 1.69)*cap
        else:cx=x+.42*cap
        same=[j for j in overlaps if rows[j][0] in (symbol,tag)]
        if same:
            k=min(same,key=lambda j:abs(rows[j][1]-cx))
            if abs(rows[k][1]-cx)<.54*cap:
                cx,cy=rows[k][1:3]
                if not charge:charge=getattr(rows,'charges',{}).get(k,0)
        name=('D' if tag in ('D','D-') else 'R' if symbol=='*' else symbol)
        index=len(revised)
        revised.append((name,cx,cy,min(w,.91*cap),min(z,cap),1.,prob))
        revised.words[index]=(symbol,motif)
        revised.names[index]=tag
        if iso:revised.isotopes[index]=iso
        if charge:revised.charges[index]=charge
        # Separate masks prevent a wide abbreviation erasing the stroke
        # attached to the only atom represented by this printed word.
        revised.append(('_',x+w/2,y+z/2,w*.92,z*.97,1.,prob))
        removed.update(overlaps)
    # A protecting group may be typeset immediately below an N, without
    # an intervening drawn bond. Keep N as the atom shared by both labels.
    for idx,tag in list(revised.names.items()):
        if tag not in ('Boc','Cbz','Ts','Ac','Bn','Me'):continue
        _,x,y,*_=revised[idx]
        near=[k for k,(t,a,b,_,_,q,c) in enumerate(rows) if t=='N' and k not in removed
             and q*c>.73 and abs(x-a)<.95*cap and .90*cap<abs(y-b)<1.48*cap]
        if len(near)!=1:continue
        k=near[0];name='N'+tag
        info=formula_info(name)
        if info is None or not info[1]:continue
        revised[idx]=rows[k];revised.words[idx]=('N',info[1]);revised.names[idx]=name
        removed.add(k)
    if not revised:return features
    for j,r in enumerate(rows):
        if j in removed:continue
        if j in getattr(rows,'charges',{}):revised.charges[len(revised)]=rows.charges[j]
        revised.append(r)
    return ink,x0,y0,cap,revised


def strip_atom_numbers(im):
    """Suppress atom indices only after recognizing a repeated numbering system."""
    if min(im.size)<210:return im
    gray=_min_channel(im)
    n,ids,stats,_=cv2.connectedComponentsWithStats((gray<182).astype('uint8'))
    if n<46 or n>12000:return im
    x,y,w,h,v=stats.T
    eligible=(h>=5)&(h<min(im.size)*.082)&(w>.16*h)&(w<.91*h)&(v>.10*w*h)&(v<.81*w*h)
    if eligible.sum()<30:return im
    ht=np.bincount(h[eligible]).argmax()
    candidates=np.flatnonzero(eligible & (abs(h-ht)<=max(1,.07*ht)))
    if not 30<=len(candidates)<1350:return im
    a=x[candidates]+w[candidates]/2
    b=y[candidates]+h[candidates]/2
    paired=[]
    for i in range(len(candidates)):
        if np.any((abs(b-b[i])<.12*ht)&(.38*ht<abs(a-a[i]))&(abs(a-a[i])<.93*ht)):
            paired.append(candidates[i])
    if len(paired)<24:return im
    net=formula_net()
    if net is None:return im
    boxes=[tuple(stats[j,:4]) for j in candidates]
    lookup=dict(zip(boxes,candidates))
    classified={lookup[rect]:(t,q) for t,q,rect in classify_formulas(255-gray,boxes,net)}
    positive=[j for j in paired if classified.get(j,('?',0))[0].isdigit()]
    if len(positive)<.59*len(paired) or len({classified[j][0] for j in positive})<6:return im
    def shape(j):
        gx,gy,gw,gh=stats[j,:4]
        mask=(ids[gy:gy+gh,gx:gx+gw]==j).astype('float32')
        return cv2.resize(mask,(12,18),interpolation=cv2.INTER_AREA)
    models=np.stack([shape(j) for j in paired])
    drop=set(positive)
    for j in candidates:
        if j in drop:continue
        if j not in paired and np.any((h>1.16*ht)&(h<1.85*ht)&(w<1.46*h)&(abs(x+w/2-x[j]-w[j]/2)<ht)&(abs(y+h/2-y[j]-h[j]/2)<ht)):
            continue
        # The same printed digit recurs as both a tens and a units digit.
        if np.count_nonzero(np.square(models-shape(j)).mean(axis=(1,2))<.034)>=3:
            drop.add(j)
    if len(drop)<24:return im
    flag=np.zeros(n,np.uint8);flag[list(drop)]=1
    out=np.asarray(im.convert('RGB')).copy()
    out[cv2.dilate(flag[ids],np.ones((3,3),np.uint8)).astype(bool)]=255
    return Image.fromarray(out)


def suppress_wavy_stereo(im,res):
    nodes,b,L=res
    if not b.drawn:return
    adjacent=[[] for _ in nodes]
    for i,j,o in b:
        if o==1:
            adjacent[i].append(j)
            adjacent[j].append(i)
    ink=255-_min_channel(im)
    pos=np.array([row[1:] for row in nodes])
    def wavy(a,c):
        d=pos[c]-pos[a]
        if np.linalg.norm(d)<14:return False
        u=np.array([-d[1],d[0]])
        offsets=np.linspace(-.145,.145,41)
        t=np.linspace(.235,.765,49)
        xy=(pos[a]+(t[:,None,None]*d)+(offsets[:,None]*u)).astype('float32')
        patch=cv2.remap(ink,xy,None,cv2.INTER_LINEAR).astype(float)
        if (patch.max(axis=1)>52).mean()<.86:return False
        y=(patch@offsets)/np.maximum(1,patch.sum(axis=1))
        y-=np.polyval(np.polyfit(t,y,1),t)
        strong=y[np.abs(y)>.021]
        return len(strong)>=9 and np.ptp(y)>.064 and np.count_nonzero(strong[1:]*strong[:-1]<0)>=3
    for i,j in list(b.drawn):
        if any(wavy(a,c) for a in (i,j) for c in adjacent[a]):
            b.drawn.discard((i,j))

def remove_rules(im):
    ink=_min_channel(im)<193
    if min(ink.shape)<126:return im
    # Rows or columns covered by foreground across almost the whole
    # selection are table borders. Remove only those continuous rules.
    rows=ink.mean(axis=1)>.92
    cols=ink.mean(axis=0)>.92
    if not (rows.any() or cols.any()) or rows.mean()+cols.mean()>.052:return im
    a=np.asarray(im.convert('RGB')).copy()
    a[rows|np.roll(rows,1)|np.roll(rows,-1),:]=255
    a[:,cols|np.roll(cols,1)|np.roll(cols,-1)]=255
    return Image.fromarray(a)

def split_panels(im):
    ink,x0,y0=prepare_ink(im)
    cap=type_size(ink) or 8.
    if ink.size<70000 or max(ink.shape)<19*cap:return []
    mask=ink>110
    for axis,m in enumerate((mask,mask.T)):
        offset=y0 if axis==0 else x0
        bg=~m.any(axis=1)
        borders=np.diff(np.r_[0,bg,0])
        gaps=[int((a+b)/2)+offset for a,b in zip(np.where(borders>0)[0],np.where(borders<0)[0])
              if a and b<len(m) and b-a>=.64*cap]
        if not gaps:continue
        w,h=im.size;cuts=[0]+gaps+[h if axis==0 else w]
        tiles=[]
        for a,b in zip(cuts,cuts[1:]):
            box=(0,a,w,b) if axis==0 else (a,0,b,h)
            crop=im.crop(box)
            if min(crop.size)<cap*3.8 or max(crop.size)<cap*10:continue
            pix=np.min(np.asarray(crop.convert('RGB')),axis=2)
            x,y,u,v=cv2.boundingRect((pix<159).astype('uint8'))
            if min(u,v)<3.36*cap or max(u,v)<9*cap:continue
            tiles.append(box)
        if 2<=len(tiles)<=12:return tiles
    return []

def unite_results(results):
    n=[];e=Bonds([],{});e.drawn=set();e.props={}
    e.review='选区包含多幅结构，请核对各片段与原图。'
    for (pts,b,L),x,y in results:
        k=len(n)
        n.extend((s,a+x,c+y) for s,a,c in pts)
        e.extend((i+k,j+k,o) for i,j,o in b)
        e.stereo.update({(i+k,j+k):(a+k,v) for (i,j),(a,v) in b.stereo.items()})
        e.drawn.update((i+k,j+k) for i,j in b.drawn)
        e.props.update({i+k:p for i,p in getattr(b,'props',{}).items()})
    return n,e,float(np.median([r[-1] for r,x,y in results]))


def sideways(im):
    # A printed N has two vertical rails and a descending diagonal.
    # The orthogonal shape is not a normal standalone element symbol.
    # Require several agreeing components before rotating a selection.
    if max(im.size)>2400 or min(im.size)<80:return False
    ink=(_min_channel(im)<159).astype('uint8')
    n,ids,stats,_=cv2.connectedComponentsWithStats(ink)
    votes=[0,0]
    for i,(x,y,w,h,v) in enumerate(stats[1:],1):
        if min(w,h)<6 or max(w,h)>48 or not .48<h/w<2.08 or not .21<v/(w*h)<.73:continue
        tile=(ids[y:y+h,x:x+w]==i).astype('float32')
        for axis,p in enumerate((tile,np.rot90(tile))):
            a=cv2.resize(p,(19,19),interpolation=cv2.INTER_LINEAR)
            if min(a[2:-2,:5].mean(axis=0).max(),a[2:-2,-5:].mean(axis=0).max())<.84:continue
            diag=np.asarray([a[j,j-1:j+2].max() for j in range(4,15)])
            if diag.mean()<.67 or max(a[3:8,11:14].mean(),a[11:16,5:8].mean())>.26:continue
            votes[axis]+=1
    return votes[1]>=2 and votes[1]>votes[0]*2

def drawing_graph(im):
    if im.width*im.height>32000000:raise ValueError('选区超过 3200 万像素，请缩小选区')
    im=outside_captions(im)
    marks=isolated_arc_marks(im)
    mark_review=marks is not im
    im=marks
    clean=remove_rules(im)
    turned=sideways(clean) and sideways(isolate_drawing(clean)[0])
    if turned:
        # Compare both orientations by independently legible glyphs.
        def quality(angle):
            view=clean.transpose(angle)
            f=ink_labels(view)
            return sum(q*c for name,_,_,_,_,q,c in f[-1] if name in ('Cl','Br','F','S','P','C','3','2','Me','Ac'))
        clockwise=True
        try:
            clockwise=quality(Image.Transpose.ROTATE_270)>=quality(Image.Transpose.ROTATE_90)
        except (ValueError,RuntimeError,cv2.error):pass
        clean=clean.transpose(Image.Transpose.ROTATE_270 if clockwise else Image.Transpose.ROTATE_90)
    boxes=split_panels(clean) if clean is not im or (min(clean.size)>320 and max(clean.size)<1400) else []
    if clean is im and (len(boxes)<3 or sum((r-x)*(b-y)for x,y,r,b in boxes)!=clean.width*clean.height):
        boxes=[]
    if boxes:
        parts=[]
        for x,y,r,b in boxes:
            try:one=single_drawing(clean.crop((x,y,r,b)))
            except (ValueError,RuntimeError,cv2.error):break
            if len(one[0])<5:break
            parts.append((one,x,y))
        if len(parts)==len(boxes):
            result=unite_results(parts)
        else:result=single_drawing(clean)
    else:result=single_drawing(clean)
    if not boxes:result=repeat_graph(clean,printed_stars(clean,iodine_endpoints(clean,faint_graph(clean,result))))
    split_hatch_targets(clean,result)
    ring_nitrogen_rails(clean,result)
    divergent_bond_strokes(clean,result)
    wavy_single_bonds(clean,result)
    detached_drawing_marks(clean,result)
    detached_hatch_end(clean,result)
    overlaid_vertex(clean,result)
    colored_bond_ends(clean,result)
    extended_silicon_oxygen_bonds(clean,result)
    reconnect_nitrogen_labels(clean,result)
    wedge_to_printed_atom(clean,result)
    interrupted_ring_bonds(clean,result)
    crossed_double_strokes(clean,result)
    numbered_groups(clean,result)
    unassigned_numbered_end(clean,result)
    index_letter_strokes(clean,result)
    if turned:
        pts,e,L=result
        if len(pts)>75:e.review='大图已自动转向，请核对文字和交叉键。'
        if clockwise:pts=[(s,v,im.height-1-u) for s,u,v in pts]
        else:pts=[(s,im.width-1-v,u) for s,u,v in pts]
        return pts,e,L
    if mark_review:result[1].review='波浪符标注了连接位置，预览中末端暂按碳显示，请核对该基团。'
    return result

def grouped_boxes(ink,cap,rows):
    """Use independent glyph coordinates when compression joins a label to a stroke."""
    boxes=[]
    todo=set(range(len(rows)))
    while todo:
        i=min(todo);todo.remove(i)
        run=[i]
        for j in run:
            ch,x,y,w,h,*_=rows[j]
            for k in sorted(todo):
                name,a,b,u,v,*_=rows[k]
                if abs(x-a)>.5*(w+u)+.53*cap or abs(x-a)<.17*cap:continue
                if abs(y-b)>(.83 if min(h,v)<.85*cap or ch.isdigit() or name.isdigit() else .26)*cap:continue
                todo.remove(k);run.append(k)
        if len(run)<2:
            if rows[i][0] not in ('Bu','R','C','F','N','Cl','Me'):continue
        pts=np.asarray([rows[j][1:5] for j in run])
        centers,extent=pts[:,:2],pts[:,2:]*.52
        a,b=np.min(centers-extent,axis=0)
        c,d=np.max(centers+extent,axis=0)
        if c-a>cap*7.8 or d-b>cap*1.92:continue
        # Small subscripts can vanish from the glyph peak list.
        for left,right,lo,hi in ((0,0,0,0),(0,.68,-.10,.37),(.71,0,-.27,.20)):
            x=max(0,round(a-left*cap));y=max(0,round(b+lo*cap))
            right=min(ink.shape[1],round(c+right*cap));end=min(ink.shape[0],round(d+hi*cap))
            if x>=right or y>=end:continue
            roi=ink[y:end,x:right]
            u,v,w,h=cv2.boundingRect((roi>.235*roi.max()).astype('uint8'))
            if w>.98*cap and .67*cap<h<1.87*cap:boxes.append((x+u,y+v,w,h))
    return boxes

def restore_printed_h(result,features):
    """Short stereo strokes sometimes stop before an explicitly printed H."""
    nodes,b,L=result
    if not b.stereo:return result
    ink,x0,y0,h,rows=features
    candidates=[np.array([x+x0,y+y0]) for name,x,y,w,z,q,c in rows if name=='H' and q*c>.64
        and not any(s in ('C','N','O','P','B','S') and np.hypot(x-u,y-v)<1.16*h
                    for s,u,v,*_ in rows)]
    if not candidates:return result
    pos=np.array([p[1:] for p in nodes])
    degree=np.bincount([i for a,c,_ in b for i in (a,c)],minlength=len(nodes))
    for pair,(a,code) in b.stereo.items():
        j=sum(pair)-a
        if nodes[j][0]!='C' or degree[j]!=1 or degree[a]!=4:continue
        d=pos[j]-pos[a];length=np.linalg.norm(d)
        if not .42*L<length<1.10*L:continue
        u=d/length
        for p in candidates:
            v=p-pos[j]
            if not -.06*L<v@u<.50*L or abs(v@[-u[1],u[0]])>.125*L:continue
            close=np.flatnonzero(np.linalg.norm(pos-p,axis=1)<.38*L)
            if any(k!=j for k in close):continue
            nodes[j]=('H',*p);pos[j]=p
            break
    return result

def restore_imines(im,result):
    """Recover explicit C=N and N=N stereo from short, straight printed rails."""
    nodes,b,L=result
    pos=np.array([row[1:] for row in nodes])
    adj=[[] for _ in nodes]
    for a,c,o in b:adj[a].append(c);adj[c].append(a)
    ink=None
    for a,c,o in b:
        if o!=2 or (a,c) in b.drawn:continue
        names=sorted([nodes[a][0],nodes[c][0]])
        if names not in (['C','N'],['N','N']) and not (names==['C','C'] and (L<23 or L>74)):continue
        if any(len(adj[k]) not in ((2,) if nodes[k][0]=='N' else (2,3) if L<24 or L>74 else (3,)) for k in (a,c)):continue
        # Leave an implicit-H hydrazone unspecified if a label interrupts
        # both ends of the N-N single stroke.
        if names==['C','N'] and len(adj[a])==len(adj[c])==2 and any(
            nodes[i][0]=='N' and any(nodes[j][0]=='N' for j in adj[i])for i in (a,c)):continue
        d=pos[c]-pos[a];length=np.linalg.norm(d)
        if not .66*L<length<1.48*L:continue
        u=np.array([-d[1],d[0]])
        # Reject near collinear or overlapping substituents.
        def valid(i,j):
            sides=[(pos[k]-pos[i])@u/length**2 for k in adj[i] if k!=j]
            return all(abs(t)>.29 for t in sides) and (len(sides)==1 or sides[0]*sides[1]<0)
        if not valid(a,c) or not valid(c,a):continue
        if ink is None:ink=255-_min_channel(im)
        ts=np.linspace(-.24,.24,49)
        t=np.linspace(.39 if nodes[a][0]=='N' else .24,.61 if nodes[c][0]=='N' else .76,19)
        xy=(pos[a]+t[:,None,None]*d+ts[:,None]*u).astype('float32')
        signal=cv2.remap(ink,xy,None,cv2.INTER_LINEAR)
        profile=signal.mean(axis=0)
        peaks=[i for i in range(1,48) if profile[i]>profile[i-1] and profile[i]>=profile[i+1] and profile[i]>.43*max(30,profile.max())]
        if len(peaks)!=2:continue
        i,j=peaks
        if not .066<ts[j]-ts[i]<.225:continue
        valley=signal[7:12,i:j+1].mean(axis=0).min()
        peak=min(profile[i],profile[j])
        tiny_azo=length<15 and nodes[a][0]==nodes[c][0]=='N' and profile[i:j].min()<.86*peak
        if valley>(.94 if tiny_azo else .83 if length<15 else .78)*peak:continue
        b.drawn.add((a,c))


def crossed_wave(ink,L):
    """Locate two terminal wavy strokes flanking a perpendicular junction."""
    if not 10<L<44 or ink.size>230000:return []
    scale=32/L
    gray=cv2.resize(ink,None,fx=scale,fy=scale,interpolation=cv2.INTER_CUBIC)
    lines=cv2.HoughLinesP((gray>40).astype('uint8'),1,np.pi/180,27,minLineLength=42,maxLineGap=5)
    if lines is None:return []
    found=[]
    t=np.arange(-43,44,dtype='float32')
    off=np.arange(-19.,20,dtype='float32')
    for line in lines.reshape(-1,4)[:400]:
        a,b=line.reshape(2,2).astype('float32')
        d=b-a;length=np.linalg.norm(d)
        if not 46<length<82:continue
        center=(a+b)*.5;u=d/length;v=np.array([-u[1],u[0]])
        if any(np.linalg.norm(center-p)<16 for p,_,_ in found):continue
        grid=center+t[:,None,None]*u+off[:,None]*v
        samples=cv2.remap(gray,grid,None,cv2.INTER_LINEAR)
        # A transverse stroke anchored close to the middle.
        score=np.maximum(samples[:,:13].mean(axis=1),samples[:,-13:].mean(axis=1))
        k=score[34:53].argmax()+34
        if score[k]<63:continue
        # Trace subpixel transverse oscillation. Require regular oscillations
        # on BOTH sides of the junction and ink tapering off at the ends.
        strip=samples[:,13:26].astype('float32')
        active=strip.max(axis=1)>47
        if not active[k-25:k+26].all():continue
        left=np.flatnonzero(~active[:k]);right=np.flatnonzero(~active[k:])
        if not len(left) or not len(right):continue
        first=int(left[-1])+1;last=k+int(right[0])-1
        if abs((k-first)-(last-k))>7 or not 52<=last-first<=76:continue
        y=(strip@off[13:26])/np.maximum(1,strip.sum(axis=1))
        fit=np.polyfit(t[first:last+1],y[first:last+1],1)
        err=y-np.polyval(fit,t)
        def periodic(r):
            sd=r.std()
            if not .40<sd<2.55:return False
            z=r[abs(r)>.38]
            crossings=np.count_nonzero(z[1:]*z[:-1]<0)
            return 4<=crossings<=12
        if not periodic(err[first+1:k-3]) or not periodic(err[k+4:last]):continue
        ends=[center+t[m]*u+np.polyval(fit,t[m])*v for m in (first,last)]
        found.append((center+(k-43)*u+np.polyval(fit,t[k])*v,*ends))
    return [tuple((p+.5)/scale-.5 for p in row) for row in found]

def straighten_wave(im,ink,x,y,lines,L):
    if not lines:return im
    raw=np.asarray(im.convert('RGB')).copy()
    for p,a,b in lines:
        a=a+[x,y];b=b+[x,y];p=p+[x,y]
        cv2.line(raw,tuple(a.round().astype(int)),tuple(b.round().astype(int)),(255,255,255),max(3,round(.25*L)),cv2.LINE_8)
        # Restore the visible central branch junction where erasure crossed it.
        d=(b-a)/np.linalg.norm(b-a)
        v=np.array([-d[1],d[0]])
        for sign in (-1,1):
            m=p+sign*.24*L*v
            u,t=np.rint(m-[x,y]).astype(int)
            roi=ink[max(t-1,0):t+2,max(u-1,0):u+2]
            if roi.size and roi.max()>75:
                cv2.line(raw,tuple(np.rint(p*16).astype(int)),tuple(np.rint(m*16).astype(int)),(45,45,45),1,cv2.LINE_AA,4)
        cv2.line(raw,tuple(np.rint(a*16).astype(int)),tuple(np.rint(b*16).astype(int)),(48,48,48),max(1,round(L*.04)),cv2.LINE_AA,4)
    return Image.fromarray(raw)


def recover_cage(im,result):
    """Restore a bent bridge crossing another bond without a shared vertex."""
    nodes,edges,nominal=result
    if not 9<=len(nodes)<=95 or len(edges)<=len(nodes) or nominal<21:return
    pos=np.array([r[1:] for r in nodes])
    adj=[{} for _ in nodes]
    for i,j,o in edges:adj[i][j]=adj[j][i]=o
    saturated=[i for i,(name,*_) in enumerate(nodes)
        if name=='C' and 2<=len(adj[i])<=4 and max(adj[i].values())==1]
    if len(saturated)<6 or sum(len(adj[i])>=3 for i in saturated)<3:return
    length=float(np.median([np.linalg.norm(pos[i]-pos[j]) for i,j,_ in edges]))
    mag=40/max(length,1)
    if im.width*im.height*mag**2>1600000:return
    gray=255-_min_channel(im)
    src=cv2.resize(gray,None,fx=mag,fy=mag,interpolation=cv2.INTER_AREA if mag<1 else cv2.INTER_LINEAR)
    if not (src>20).any():return
    cut=max(24,np.percentile(src[src>20],89)*.32)
    points=(pos+.5)*mag-.5
    def support(a,b,r=2.5):
        d=b-a
        v=np.array([-d[1],d[0]])/np.linalg.norm(d)
        xy=(a+np.linspace(.075,.925,45)[:,None,None]*d+np.linspace(-r,r,11)[:,None]*v).astype('float32')
        return np.mean(cv2.remap(src,xy,None,cv2.INTER_LINEAR).max(axis=1)>cut)
    # A projected bridge may have one exceptionally long straight arm.
    # Require uninterrupted ink and no intervening or collinear vertices.
    for i,(sym,*_) in enumerate(nodes):
        if sym!='C' or list(adj[i].values())!=[1]:continue
        for j in saturated:
            if len(adj[j])>=4 or j in adj[i]:continue
            d=points[j]-points[i];span=np.linalg.norm(d)
            if not 60<span<104:continue
            u=d/span
            q=points-points[i]
            along=q@u
            if np.any((along>5)&(along<span-5)&(abs(q@[-u[1],u[0]])<6)):continue
            if support(points[i],points[j],2.25)>.975:
                edges.append((i,j,1))
                if Chem.MolFromMolBlock(block(*result)) is not None:
                    edges.review='存在长距离交叉桥键，请核对连接位置。'
                    return
                edges.pop()
    # A false edge can be removed only in conjunction with a fully supported
    # replacement path. Do not touch aromatic, printed or stereochemical edges.
    unsup=[]
    for i,j,o in edges:
        if i not in saturated or j not in saturated or (i,j) in edges.stereo:continue
        if support(points[i],points[j],3.5)<.49:unsup.append((i,j,o))
    # Mask confirmed strokes to reveal diagonals that pass through a crossing.
    residual=(src>cut).astype('uint8')
    for i,j,o in edges:
        if (i,j,o) not in unsup:
            cv2.line(residual,tuple(np.rint(points[i]).astype(int)),tuple(np.rint(points[j]).astype(int)),
                     0,7 if o==1 and (i,j) not in edges.stereo else 16)
    for i,(sym,_,_) in enumerate(nodes):
        if sym!='C':cv2.circle(residual,tuple(np.rint(points[i]).astype(int)),14,0,-1)
    if residual.sum()<34:return
    strokes=cv2.HoughLinesP(residual,1,np.pi/360,14,minLineLength=18,maxLineGap=11)
    if strokes is None:return
    rays=[]
    for line in strokes.reshape(-1,4)[:85]:
        ends=line.reshape(2,2).astype(float)
        mid=ends.mean(axis=0)
        for i in saturated:
            if len(adj[i])==4 and not any(i in p[:2] for p in unsup):continue
            d=mid-points[i];length=np.linalg.norm(d)
            if not 10<length<61:continue
            d/=length
            delta=ends-points[i]
            if np.max(np.abs(delta@[-d[1],d[0]]))>2.4:continue
            lo,hi=sorted(delta@d)
            if lo<0 or lo>22 or hi>74:continue
            if any(j==i and t@d>.998 for j,t,_ in rays):continue
            rays.append((i,d,hi))
    best=None
    for k,(i,u,hi) in enumerate(rays):
        for j,v,hj in rays[k+1:]:
            if i==j or j in adj[i] or not -.92<u@v<.36:continue
            if not 54<np.linalg.norm(points[i]-points[j])<135:continue
            a,b=np.linalg.solve(np.column_stack((u,-v)),points[j]-points[i])
            if not max(29,hi-5)<a<min(77,hi+23) or not max(29,hj-5)<b<min(77,hj+23):continue
            tip=points[i]+u*a
            if np.linalg.norm(points-tip,axis=1).min()<11:continue
            if min(support(points[i],tip), support(points[j],tip))<.96:continue
            bad=[pair for pair in unsup if i in pair[:2] or j in pair[:2]]
            if any(len(adj[t])==4 and not any(t in k[:2] for k in bad) for t in (i,j)):continue
            value=min(hi/a,hj/b)
            if best is None or value>best[0]:best=(value,i,j,tip,bad)
    if best:
        _,i,j,p,remove=best
        for edge in remove:edges.remove(edge)
        n=len(nodes)
        nodes.append(('C',*((p+.5)/mag-.5)))
        edges.extend([(i,n,1),(j,n,1)])
        if Chem.MolFromMolBlock(block(*result)) is None:
            del edges[-2:];edges.extend(remove);nodes.pop()
        else:edges.review='存在交叉的桥环键，请核对连接位置。'


def disentangle_crossings(im,result):
    nodes,bonds,L=result
    if not 7<=len(nodes)<=160 or L<20 or len(bonds)<len(nodes)+1:return result
    adj=[{} for _ in nodes]
    for a,b,o in bonds:adj[a][b]=adj[b][a]=o
    xy=np.array([row[1:] for row in nodes])
    stereo_nodes={i for p in bonds.stereo for i in p}
    gray=None
    for i,(name,*_) in enumerate(nodes):
        if name!='C' or i in stereo_nodes or len(adj[i])!=2 or sum(adj[i].values())!=2:continue
        k,j=adj[i]
        lengths=np.linalg.norm(xy-xy[i],axis=1)
        if not all(.24*L<lengths[t]<.71*L and nodes[t][0]=='C' for t in (k,j)):continue
        unit=(xy-xy[i])/np.maximum(lengths[:,None],1e-5)
        if abs(unit[k]@unit[j])>.58:continue
        choices={}
        for t in (k,j):
            for ix in np.flatnonzero((unit@unit[t]<-.925)&(lengths>.24*L)&(lengths<.77*L)):
                ix=int(ix)
                if nodes[ix][0]!='C' or ix in adj[t] or sum(adj[ix].values())>=4 or len(adj[ix])<2:continue
                delta=xy[t]-xy[ix]
                if not .84*L<np.linalg.norm(delta)<1.23*L:continue
                if gray is None:gray=255-_min_channel(im)
                cross=np.array([-delta[1],delta[0]])
                pts=(xy[ix]+np.linspace(.085,.915,57)[:,None,None]*delta+
                     np.linspace(-.059,.059,11)[:,None]*cross).astype('float32')
                if (cv2.remap(gray,pts,None,cv2.INTER_LINEAR).max(axis=1)>64).mean()<.94:continue
                choices.setdefault(t,[]).append(ix)
        if len(choices.get(k,[]))!=1 or len(choices.get(j,[]))!=1:continue
        a,c=choices[k][0],choices[j][0]
        if len({a,c,k,j})!=4:continue
        def idx(m):return int(m)-int(m>i)
        e=Bonds([(idx(u),idx(v),o) for u,v,o in bonds if u!=i and v!=i]+
                [(idx(k),idx(a),1),(idx(j),idx(c),1)],
                {(idx(u),idx(v)):(idx(t),code) for (u,v),(t,code) in bonds.stereo.items()})
        e.drawn={(idx(u),idx(v)) for u,v in bonds.drawn}
        e.props={idx(u):q for u,q in getattr(bonds,'props',{}).items() if u!=i}
        e.review='有两条键线交叉，请核对连接位置。'
        fixed=(nodes[:i]+nodes[i+1:],e,L)
        if Chem.MolFromMolBlock(block(*fixed)) is not None:return fixed
    return result

def detached_species(features,result):
    """Preserve explicitly printed, disconnected water, hydrogen halides and methane."""
    ink,x0,y0,h,rows=features
    nodes,b,L=result
    pos=np.array([r[1:] for r in nodes])
    symbols={'CH4':'C','H4C':'C','H2O':'O','OH2':'O','HCl':'Cl','ClH':'Cl',
             'HBr':'Br','BrH':'Br','NH3':'N','H3N':'N'}
    for i,(ch,x,y,w,z,q,c) in enumerate(rows):
        if ch not in ('C','O','N','Cl','Br') or q*c<.60:continue
        dst=np.linalg.norm(pos-[x+x0,y+y0],axis=1)
        if dst.min()<1.32*L:continue
        ids=[j for j,(s,a,c,*_) in enumerate(rows) if abs(x-a)<2.22*h and abs(y-c)<.85*h]
        ids.sort(key=lambda j:rows[j][1])
        text=''.join(rows[j][0] for j in ids)
        cramped=ch in ('Cl','Br') and text in ('HHCl','HHBr') and q*c>.85
        if cramped:
            if not any(t=='N' and 2.5*h<x-a<3.76*h and abs(b-y)<.28*h for t,a,b,*_ in rows):continue
            if not all(rows[j][-2]*rows[j][-1]>.8 for j in ids):continue
            ids=ids[1:];text=text[1:]
        if symbols.get(text)!=ch:continue
        pts=np.array([rows[j][1:5] for j in ids])
        first=(pts[:,:2]-pts[:,2:]*.54).min(axis=0)
        last=(pts[:,:2]+pts[:,2:]*.54).max(axis=0)
        x1,y1=np.maximum(0,np.floor(first-(.08 if cramped else .37)*h)).astype(int)
        x2,y2=np.minimum(ink.shape[::-1],np.ceil(last+.37*h)).astype(int)
        region=ink[y1:y2,x1:x2]
        if not region.size or np.max(region[[0,-1]])>56 or np.max(region[:,-1])>56:continue
        if np.max(region[:,0])>56 and not cramped:continue
        nodes.append((ch,x+x0,y+y0))
        b.review='选区含不相连的分子式，请核对是否需要保留。'
    return result

def attach_past_hydrogens(result,features):
    """Link a stroke that starts beyond the H and subscript of a printed CH2."""
    ink,x0,y0,h,rows=features
    names=getattr(rows,'names',{})
    labels=[i for i,t in names.items() if t in ('CH','CH2','H2C','HC','NH','HN')]
    if not labels:return result
    nodes,b,L=result
    pos=np.array([row[1:] for row in nodes])
    adj=[{} for _ in nodes]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    replaced={}
    for label in labels:
        s,x,y,*_=rows[label]
        _,cx,cy,w,z,*_=rows[label+1]
        pt=np.array([x+x0,y+y0]);dist=np.linalg.norm(pos-pt,axis=1)
        i=int(dist.argmin())
        if dist[i]>.36*h or nodes[i][0]!=s or len(adj[i])!=1 or i in replaced:continue
        for j in np.flatnonzero((dist>h*.7)&(dist<3.45*h)):
            if nodes[j][0]!='C' or len(adj[j])!=1 or j in replaced or j in adj[i]:continue
            if abs(pos[j,1]-pos[i,1])>.40*h or abs(pos[j,0]-cx-x0)>w*.5+.55*h:continue
            if (cx-x)*(pos[j,0]-pos[i,0])<=0:continue
            t,o=next(iter(adj[j].items()))
            if t in adj[i] or t in replaced or o!=1 or tuple(sorted((t,j))) in b.stereo:continue
            d=pos[t]-pos[j]
            if d[0]*(pos[j,0]-pos[i,0])<=0 or abs(d[1])>.18*abs(d[0]):continue
            replaced[int(j)]=i
            break
    if not replaced:return result
    keep=[i for i in range(len(nodes)) if i not in replaced]
    idx={i:j for j,i in enumerate(keep)}
    if not all(k in idx for k in replaced.values()):return result
    idx.update({i:idx[k] for i,k in replaced.items()})
    out=Bonds([(idx[i],idx[j],o) for i,j,o in b],{(idx[i],idx[j]):(idx[t],c) for (i,j),(t,c) in b.stereo.items()})
    out.drawn={(idx[i],idx[j]) for i,j in b.drawn}
    out.props={idx[k]:v for k,v in getattr(b,'props',{}).items()}
    out.review=b.review
    return [nodes[i] for i in keep],out,L

def missing_terminal_rail(im,result):
    """Read close carbonyl rails in the short space before a printed oxygen."""
    nodes,bonds,L=result
    if L<12:return
    order=[[] for _ in nodes]
    for a,b,o in bonds:order[a].append(o);order[b].append(o)
    ink=None
    for k,(a,b,o) in enumerate(bonds):
        i,j=(a,b) if nodes[a][0]=='C' else (b,a)
        if o!=1 or nodes[i][0]!='C' or nodes[j][0]!='O' or bonds.stereo.get((a,b),(None,))[0]==i:continue
        if order[j]!=[1] or len(order[i]) not in (2,3) or sum(order[i])!=len(order[i]):continue
        if getattr(bonds,'props',{}).get(j,(0,))[0]:continue
        p=np.array(nodes[i][1:]);d=np.subtract(nodes[j][1:],p)
        dist=np.linalg.norm(d)
        if not .56*L<dist<1.34*L:continue
        if ink is None:ink=255-_min_channel(im)
        off=np.linspace(-.215,.215,47)*L
        normal=np.array([-d[1],d[0]])/dist
        xy=(p+np.linspace(.16,.43,18)[:,None,None]*d+off[:,None]*normal).astype('float32')
        marks=cv2.remap(ink,xy,None,cv2.INTER_LINEAR)
        ave=marks.mean(axis=0)
        peaks=np.flatnonzero((ave[1:-1]>ave[:-2])&(ave[1:-1]>=ave[2:]))+1
        peaks=peaks[ave[peaks]>max(41,.52*ave.max())]
        if len(peaks)!=2:continue
        x,y=peaks
        if not .078*L<off[y]-off[x]<.24*L or abs(off[peaks].mean())>.087*L:continue
        if ave[x:y].min()>.51*min(ave[x],ave[y]):continue
        if np.mean((marks[:,peaks]>.33*ave[peaks]).all(axis=1))<.83:continue
        bonds[k]=(a,b,2)
        stereo=bonds.stereo.pop((a,b),None)
        if Chem.MolFromMolBlock(block(*result)) is None:
            bonds[k]=(a,b,o)
            if stereo:bonds.stereo[a,b]=stereo
        else:order[i].append(2)

def detached_notes(im):
    """Isolate prose/number islands and annotated arrows away from the skeleton."""
    if max(im.size)>2200 or min(im.size)<73:return im
    a=255-_min_channel(im)
    mask=(a>85).astype('uint8')
    count,ids,st,_=cv2.connectedComponentsWithStats(mask)
    if not 15<count<4900:return im
    h=type_size(a)
    if not 5<h<64:return im
    size=max(4,round(.94*h))
    _,group,box,_=cv2.connectedComponentsWithStats(cv2.dilate(mask,np.ones((size,size),np.uint8)))
    erased=set()
    total=np.max(box[1:,4]) if len(box)>1 else 0
    for k,(x,y,w,z,area) in enumerate(box[1:],1):
        if area>.39*total or z>5.7*h or w>20*h or z<1.35*h:continue
        window=ids[y:y+z,x:x+w]
        ids0=np.unique(window[group[y:y+z,x:x+w]==k]);ids0=ids0[ids0!=0]
        if not len(ids0):continue
        b=st[ids0];_,_,bw,bh,n=b.T
        if max(bh)>1.8*h:continue
        prose=((bw>.21*h)&(bh>.47*h)&(bh<1.45*h)&(bw<1.6*h))
        arrow=(bw>4*h)&(bh<.94*h)&(bw>8*bh)
        if np.any((bw>2*h)&~arrow):continue
        if prose.sum()>=6 and w>4.6*h and arrow.any():
            erased.update(ids0);continue
        if 2<=len(ids0)<=5 and z<2.45*h and prose.all():
            # Detached integer identifiers only; keep formula subscripts and ions.
            if np.ptp(b[:,1])>.12*h or np.std(bh)>.12*h:continue
            net=formula_net()
            if net is None:continue
            answers=classify_formulas(a,[tuple(row[:4]) for row in b],net)
            if len(answers)==len(ids0) and all(t.isdigit() and q>.68 for t,q,_ in answers):
                erased.update(ids0)
    if not erased:return im
    flag=np.zeros(count,np.uint8);flag[list(erased)]=1
    out=np.asarray(im.convert('RGB')).copy()
    out[cv2.dilate(flag[ids],np.ones((5,5),np.uint8)).astype(bool)]=255
    return Image.fromarray(out)

def bridge_printed_nh(result,features):
    nodes,bonds,L=result
    ink,x0,y0,h,rows=features
    hpos=[(a+x0,b+y0) for s,a,b,u,v,q,c in rows if s=='H' and q*c>.59]
    if not hpos:return result
    xy=np.array([pt[1:] for pt in nodes])
    ends=[{} for _ in nodes]
    for a,b,o in bonds:ends[a][b]=ends[b][a]=o
    replace={}
    for i,(ch,*_) in enumerate(nodes):
        if ch!='N' or list(ends[i].values())!=[1]:continue
        nearby=[np.array(p) for p in hpos if .48*h<np.linalg.norm(p-xy[i])<1.36*h]
        if len(nearby)!=1:continue
        shift=xy[i]-nearby[0]
        if abs(shift[1])>.21*h:continue
        for j in np.flatnonzero(np.linalg.norm(xy-nearby[0],axis=1)<1.03*h):
            if nodes[j][0]!='C' or list(ends[j].values())!=[1] or j in replace:continue
            a=next(iter(ends[j]))
            if a==i or a in ends[i] or tuple(sorted((a,j))) in bonds.stereo:continue
            d=xy[j]-xy[a];length=np.linalg.norm(d)
            full=xy[i]-xy[a]
            if not .31*L<length<.84*L or not .99*L<np.linalg.norm(full)<1.66*L:continue
            if shift@d<=0 or full@d<.95*np.linalg.norm(full)*length:continue
            replace[int(j)]=i;break
    if not replace:return result
    keep=[k for k in range(len(nodes)) if k not in replace]
    idx={k:j for j,k in enumerate(keep)}
    idx.update({i:idx[k] for i,k in replace.items()})
    e=Bonds([(idx[i],idx[j],o) for i,j,o in bonds],
            {(idx[i],idx[j]):(idx[t],c)for (i,j),(t,c) in bonds.stereo.items()})
    e.drawn={(idx[i],idx[j]) for i,j in bonds.drawn}
    e.props={idx[k]:q for k,q in getattr(bonds,'props',{}).items() if k not in replace}
    e.review=bonds.review
    return [nodes[k] for k in keep],e,L

def spelled_formulas(rows,cap,ink):
    """Join explicit ester and ether labels that were segmented at a subscript."""
    for j,(ch,x,y,w,h,q,c) in enumerate(rows):
        if ch not in ('C','Et','Me','O','H','B','S','N','F'):continue
        letters=[r for r in rows if x-.16*cap<=r[1]<x+9.5*cap
                 and abs(r[2]-y)<(.76 if r[0].isdigit() else .27)*cap]
        letters.sort(key=lambda r:r[1])
        for k in range(1,len(letters)):
            u,v=letters[k-1:k+1]
            if v[1]-u[1]-.5*(u[3]+v[3])>.72*cap:break
            group=letters[:k+1]
            word=''.join(r[0] for r in group)
            if word not in _CHAIN_LABELS and word not in ('CH3O','CH3S','CH3N','C2H5O','OC2H5','COOEt','EtOOC','COOMe','MeOOC',
                            'COOCH3','CH3OOC','H3COOC','COOC2H5','C2H5OOC','H3CO','OCH3','CHO','COOH','HOOC'):continue
            conf=[r[-1]*r[-2] for r in group if not r[0].isdigit()]
            if min(conf)<.51 and not (len(conf)>=6 and min(conf)>=.44 and np.median(conf)>.77):continue
            if word=='CHO' and (abs(group[1][1]-group[2][1])>1.18*cap or min(r[-1]*r[-2] for r in group)<.89):continue
            a=max(0,int(round(min(r[1]-r[3]*.50 for r in group))))
            b=max(0,int(round(min(r[2]-r[4]*.50 for r in group))))
            right=min(ink.shape[1],int(round(max(r[1]+r[3]*.50 for r in group))))
            end=min(ink.shape[0],int(round(max(r[2]+r[4]*.50 for r in group))))
            if right>a and end>b:yield word,1.,(a,b,right-a,end-b)


def bond_outliers(nodes,bonds,pos,lengths,med):
    """A run of shorter regular zigzags can be a compressed alkyl chain."""
    out=(lengths<.61*med)|(lengths>1.49*med)
    if sum(out)<3 or len(nodes)<35:return int(sum(out))
    near=[[] for _ in nodes]
    for k,(a,b,o) in enumerate(bonds):
        near[a].append((k,b));near[b].append((k,a))
    supported=set()
    for i,pair in enumerate(near):
        if len(pair)!=2 or nodes[i][0]!='C':continue
        (j,a),(k,b)=pair
        if bonds[j][2]!=1 or bonds[k][2]!=1:continue
        if min(lengths[j],lengths[k])<=.38*med or max(lengths[j],lengths[k])>=.78*med:continue
        cosine=(pos[a]-pos[i])@(pos[b]-pos[i])/(lengths[j]*lengths[k])
        if -.84<cosine<-.18:supported.update((j,k))
    if len(supported)>=3:
        for j in supported:out[j]=False
    return int(sum(out))

def worn_carbonyls(result,features):
    """A scan can erase the right rim of O in a repeated amide array."""
    nodes,edges,L=result
    ink,x0,y0,h,rows=features
    if h<6 or sum(r[0]=='N' for r in nodes)<5:return result
    near=[[] for _ in nodes]
    for a,b,o in edges:near[a].append((b,o));near[b].append((a,o))
    known=[];possible=[]
    for j,(s,x,y) in enumerate(nodes):
        if s not in ('C','O') or len(near[j])!=1 or near[j][0][1]!=2:continue
        i=near[j][0][0]
        if nodes[i][0]!='C' or len(near[i])!=3 or not any(nodes[k][0]=='N' for k,_ in near[i]):continue
        dx=x-nodes[i][1];dy=y-nodes[i][2]
        if s=='O':known.append((dx,dy));continue
        u,v=x-x0,y-y0
        if not any(r[0]=='C' and abs(r[1]-u)<.25*h and abs(r[2]-v)<.25*h for r in rows):continue
        if any(r[0] in ('H','2') and abs(r[1]-u)<1.6*h and abs(r[2]-v)<.85*h for r in rows):continue
        patch=cv2.getRectSubPix(ink,(max(3,round(h*.28)),max(4,round(h*.55))),(float(u+.34*h),float(v)))
        if np.count_nonzero(patch>24)<2:continue
        possible.append((j,dx,dy))
    changed=list(nodes)
    for j,dx,dy in possible:
        if sum(min(np.hypot(u-dx,v-dy),np.hypot(u+dx,v+dy))<.25*L for u,v in known)<4:continue
        changed[j]=('O',*nodes[j][1:])
        edges.review='多处酰胺双键末端印字模糊，按同图氧原子识别，请核对。'
    return changed,edges,L


def bracket_arc(ink,cap,cx,cy,side):
    """Find a bowed parenthesis in the vicinity of a printed repeat count."""
    x=max(0,int(cx-(1.82 if side==1 else 9)*cap))
    y=max(0,int(cy-(3.55 if side==1 else 2.0)*cap))
    end=int(cx-(.28 if side==1 else 1.85)*cap)
    if end<=x:return
    sub=ink[y:int(cy+(.85 if side==1 else 2.0)*cap),x:end]
    if not sub.size:return
    field=cv2.GaussianBlur(sub.astype('float32'),(0,0),max(.6,.055*cap))
    best=.0;arc=None
    for length in (2.25,2.58,2.88,3.14):
        H=round(length*cap)
        for depth in (.29,.43,.56):
            W=round(depth*cap)
            if H>field.shape[0] or W+1>field.shape[1]:continue
            t=np.linspace(-1.,1.,H)
            u=W*(1-t**2 if side==1 else t**2)
            tpl=np.zeros((H,W+1),np.float32)
            tpl[np.arange(H),np.rint(u).astype(int)]=1/H
            _,score,_,(a,b)=cv2.minMaxLoc(cv2.matchTemplate(field,tpl,cv2.TM_CCORR))
            if score>best:
                best=score;arc=np.column_stack((u+a+x,np.arange(H)+b+y))
    if arc is None or best<92:return
    # Require the entire bow and a single transverse bond, clear of text.
    probe=np.rint(arc).astype(int);xx,yy=probe.T
    if np.mean(ink[yy,xx]>45)<.90:return
    cross=[]
    off=max(3,round(.27*cap))
    for sign in (-1,1):
        ii=xx+off*sign
        if min(ii)<0 or max(ii)>=ink.shape[1]:return
        weight=ink[yy,ii]
        idx=np.flatnonzero(weight>60)
        if not len(idx) or np.ptp(idx)>.32*cap or idx[0]<.07*len(arc) or idx[-1]>.93*len(arc):return
        cross.append((float(np.average(ii[idx],weights=weight[idx])),float(np.average(yy[idx],weights=weight[idx]))))
    if abs(cross[0][1]-cross[1][1])>.74*cap:return
    return arc,np.asarray(cross)

def repeat_marks(im):
    ink,x,y=prepare_ink(im)
    h=type_size(ink)
    if h<7 or h>52:return im,[]
    net=formula_net()
    if net is None:return im,[]
    boxes=[b for b in formula_boxes(ink,h) if .30*h<b[2]<1.06*h and .55*h<b[3]<1.38*h]
    if not boxes:return im,[]
    repeats=[];image=None
    for tag,q,(a,b,w,z) in classify_formulas(ink,boxes,net):
        if not tag.isdigit() or not 2<=int(tag)<=9 or q<.98:continue
        r=bracket_arc(ink,h,a+w/2,b+z/2,1)
        if r is None:continue
        mid=r[0].mean(axis=0)
        l=bracket_arc(ink,h,*mid,-1)
        if l is None or abs(l[0].mean(axis=0)[1]-mid[1])>.38*h:continue
        if abs(len(r[0])-len(l[0]))>.5*h:continue
        if image is None:image=np.array(im.convert('RGB'))
        image[max(0,b+y-1):b+y+z+1,max(0,a+x-1):a+x+w+1]=255
        delta=np.array([x,y])
        for arc,line in (l,r):
            cv2.polylines(image,[np.rint(arc+delta).astype('int32')],False,(255,)*3,max(3,round(.35*h)))
            ends=np.rint(line+delta).astype('int32')
            cv2.line(image,tuple(ends[0]),tuple(ends[1]),(25,)*3,max(1,round(.115*h)),cv2.LINE_AA)
        repeats.append((l[1].mean(axis=0)+delta,r[1].mean(axis=0)+delta,int(tag)))
    return (Image.fromarray(image) if image is not None else im),repeats


def missing_amides(result,features):
    pts,b,L=result
    if len(pts)<25 or sum(r[0]=='N' for r in pts)<3:return result
    ink,x0,y0,h,rows=features
    near=[[]for _ in pts]
    for a,d,o in b:near[a].append((d,o));near[d].append((a,o))
    amines=[k for k,(s,*_) in enumerate(pts) if s=='N' and len(near[k])==1 and near[k][0][1]==1]
    carbonyls=[k for k,(s,*_) in enumerate(pts) if s=='C' and len(near[k])==2 and sum(o for d,o in near[k])==3 and any(o==2 and pts[d][0]=='O' for d,o in near[k])]
    if not amines or not carbonyls:return result
    p=np.asarray([r[1:]for r in pts])
    for k in carbonyls:
        for j in amines:
            if len(near[j])!=1 or j in [i for i,_ in near[k]]:continue
            delta=p[j]-p[k];length=np.linalg.norm(delta)
            if not .78*L<length<1.92*L:continue
            u=delta/length;v=np.array([-u[1],u[0]])
            if any((p[i]-p[k])@u>.2*L for i,_ in near[k]):continue
            if (p[near[j][0][0]]-p[j])@u<-.12*L:continue
            q=p-p[k]
            if np.any((q@u>.15*L)&(q@u<length-.15*L)&(abs(q@v)<.23*L)):continue
            end=min(.78*length,length-.77*h)
            if end<.42*length:continue
            axis=p[k]-[x0,y0]+np.linspace(.14*length,end,22)[:,None]*u
            xy=(axis[:,None,:]+np.linspace(-.14,.14,21)[:,None]*L*v).astype('float32')
            stripe=cv2.remap(ink,xy,None,cv2.INTER_LINEAR)
            if np.mean(stripe.max(axis=1)>72)<.93 or np.median(stripe[:,[0,-1]])>42:continue
            b.append((*sorted((k,j)),1));near[j].append((k,1));near[k].append((j,1))
            break
    return result


def expand_repeats(result,marks):
    """Expand only unbranched, saturated chain repeats with two unique cuts."""
    import copy
    pts,b,L=copy.deepcopy(result)
    for u,v,count in marks:
        pos=np.asarray([r[1:]for r in pts])
        def cut(point):
            hits=[]
            for i,j,o in b:
                if o!=1:continue
                if pos[i,0]>pos[j,0]:i,j=j,i
                d=pos[j]-pos[i]
                if not pos[i,0]<point[0]<pos[j,0] or d[0]<.35*L:continue
                t=(point-pos[i])@d/max(.01,d@d)
                if .08<t<.92 and np.linalg.norm(point-pos[i]-t*d)<.16*L:hits.append((i,j))
            if len(hits)!=1:raise ValueError('重复单元的穿越键不明确')
            return hits[0]
        a,first=cut(u);last,z=cut(v)
        adj=[[]for _ in pts]
        for i,j,o in b:adj[i].append((j,o));adj[j].append((i,o))
        seq=[];j=first;prev=a
        while j!=z:
            if j in seq or len(seq)>=12 or len(adj[j])!=2 or any(o!=1 for _,o in adj[j]):
                raise ValueError('重复单元含分支或多重键')
            if pts[j][0] not in ('C','O') or getattr(b,'props',{}).get(j,(0,0))!=(0,0):
                raise ValueError('重复原子类型不明确')
            if not u[0]<pos[j,0]<v[0]:raise ValueError('链越过括号')
            seq.append(j)
            prev,j=j,next(k for k,_ in adj[j] if k!=prev)
        if not seq or prev!=last or len(pts)+(count-1)*len(seq)>995:raise ValueError('重复单元无效')
        # Translate the short, outer tail. Reject cycles and complex tails.
        tail=[z]
        for i in tail:
            for k,_ in adj[i]:
                if k not in tail and k!=last:tail.append(k)
        if len(tail)>8 or any(i in seq or i==a for i in tail):raise ValueError('重复单元末端过于复杂')
        for edge in list(b.stereo):
            if any(i in seq for i in edge):
                k,style=b.stereo[edge]
                if len(adj[k])>=3:raise ValueError('重复单元含立体键')
                del b.stereo[edge]
        shift=v-u
        for i in tail:pts[i]=(pts[i][0],*(pos[i]+(count-1)*shift))
        link=tuple(sorted((last,z)))
        b.remove((*link,1));b.drawn.discard(link)
        current=last
        for t in range(1,count):
            for i in seq:
                k=len(pts);pts.append((pts[i][0],*(pos[i]+t*shift)))
                b.append((current,k,1));current=k
        b.append((*sorted((current,z)),1))
    b.review='已按括号右下方的数字展开链状重复单元，请核对次数与连接位置。'
    return pts,b,L

def repeat_graph(im,result):
    if len(result[0])<20 or max(im.size)>2200 or junction_net() is None:return result
    clean,marks=repeat_marks(im)
    if not marks:return result
    clean,_=isolate_drawing(clean)
    orig=ink_labels(clean);features=formula_labels(orig)
    try:base=contour_graph(clean)
    except (ValueError,RuntimeError,cv2.error):base=None
    L=geometric_scale(features,base)
    options=[]
    for size in (30,32,35,28,31):
        try:
            one=build_keys(features,L,size)
            one=missing_amides(bridge_printed_nh(attach_past_hydrogens(one,features),orig),orig)
            st=candidate_stats(one,features)
            if not st or st[1]!=1 or st[2]>1:continue
            out=expand_repeats(one,marks)
            if Chem.MolFromMolBlock(block(*out)) is not None:options.append(('repeat',st,out))
        except (ValueError,RuntimeError,cv2.error):continue
    best=pick_candidate(options)
    if best:return best[2]
    result[1].review='检测到带数字的重复单元，但连接位置不明确，请核对。'
    return result


def printed_stars(im,result):
    nodes,b,L=result
    if not 9<=L<=27 or max(im.size)>640 or len(nodes)>70:return result
    ink=255-_min_channel(im)
    _,labels,stats,centers=cv2.connectedComponentsWithStats((ink>70).astype('uint8'))
    dots=[k for k,(x,y,w,h,a) in enumerate(stats) if k and min(w,h)>=2 and .65<=w/h<=1.45 and
          .14*L<max(w,h)<.29*L and a>=max(5,.52*w*h)]
    if not dots:return result
    adj=[[]for _ in nodes]
    for i,j,o in b:adj[i].append((j,o));adj[j].append((i,o))
    for i,(ch,x,y) in enumerate(nodes):
        if ch!='C' or len(adj[i])!=1 or adj[i][0][1]!=1:continue
        j=adj[i][0][0];p=np.array([x,y])
        u=p-nodes[j][1:];d=np.linalg.norm(u)
        if not .60*L<d<1.25*L:continue
        u/=d
        for k in dots:
            delta=centers[k]-p
            if not -.07*L<delta@u<.31*L or abs(delta@np.array([-u[1],u[0]]))>.115*L:continue
            a,c,w,h,_=stats[k]
            if ink[c:c+h,a:a+w].max()<122:continue
            # Reject label fragments and clustered hash marks.
            r=round(.40*L);a,c=np.rint(centers[k]).astype(int)
            if min(a,c)<r or a+r>=ink.shape[1] or c+r>=ink.shape[0]:continue
            yy,xx=np.mgrid[-r:r+1,-r:r+1]
            nearby=(ink[c-r:c+r+1,a-r:a+r+1]>48)&(xx*xx+yy*yy<r*r)
            if np.any(nearby&(xx*xx+yy*yy>(.18*L)**2)&((xx*u[0]+yy*u[1]>0)|(abs(xx*u[1]-yy*u[0])>.15*L))):continue
            nodes[i]=('*',*centers[k])
            b.review='末端有小星号或圆点，已按未指定基团处理，请核对。'
            break
    return result


def find_circles(ink,ids,stats,excluded):
    found=[]
    for i,(x,y,a,b,v) in enumerate(stats[1:],1):
        if i in excluded or min(a,b)<12 or not .92<a/b<1.09 or not .018<v/(a*b)<.33:continue
        yy,xx=np.nonzero(ids[y:y+b,x:x+a]==i)
        d=np.hypot(xx-(a-1)*.5,yy-(b-1)*.5)
        r=d.mean()
        if d.std()>.04*r or d.min()<.81*r or d.max()>1.18*r:continue
        cx,cy=x+(a-1)*.5,y+(b-1)*.5
        # Look for an enclosing regular polygon so an O glyph stays intact.
        angles=np.arange(72)*np.pi/36
        dirs=np.column_stack([np.cos(angles),np.sin(angles)])
        rad=np.arange(1.13*r,2.28*r,.58)
        pts=([cx,cy]+dirs[:,None]*rad[None,:,None]).astype('float32')
        walls=cv2.remap(ink,pts,None,cv2.INTER_LINEAR)>55
        if np.mean(walls.any(axis=1))<.82:continue
        hits=rad[np.argmax(walls[walls.any(axis=1)],axis=1)]
        if np.std(hits)>.16*r:continue
        found.append((i,(cx,cy,float(r))))
    return found

def sodium_sulfonates(ink,h,rows,boxes,net):
    """Na may be a separate component from the subscript in SO3Na or NaO3S."""
    if not {'S','O','3'}<=set(r[0]for r in rows):return
    for s,x,y,_,_,q,c in rows:
        if s!='S' or q*c<.74:continue
        close=sorted((r for r in rows if r[0] in ('O','3')
            and abs(r[1]-x)<2.05*h and abs(r[2]-y)<.68*h),key=lambda r:r[1])
        if len(close)!=2 or close[0][0]!='O' or close[1][0]!='3':continue
        a,b=close
        if abs(a[2]-y)>.22*h or not .1*h<b[2]-y<.68*h:continue
        right=x<a[1]
        if not right and b[1]>=x:continue
        patches=[]
        for u,v,w,z in boxes:
            if abs(v+.5*z-y)>.42*h:continue
            for length in np.arange(1.24,2.02,.14):
                n=round(length*h)
                if w<n:continue
                k=u+w-n if right else u
                gap=k-b[1] if right else a[1]-k-n
                if .06*h<gap<.83*h:patches.append((k,v,n,z))
        good=[(q,b) for t,q,b in classify_formulas(ink,patches,net) if t=='Na' and q>.89]
        if not good:continue
        _,(u,v,w,z)=max(good)
        left=min(u,round(x-.46*h));end=max(u+w,round(x+.46*h))
        yield ('SO3Na' if right else 'NaO3S'),1.,(left,v,end-left,z)


def check_tapered_oxygen(result,ink):
    nodes,b,L=result
    degree=np.zeros(len(nodes),int)
    for i,j,o in b:degree[i]+=1;degree[j]+=1
    for k,(a,c,o) in enumerate(b):
        if o!=2:continue
        i,j=(a,c) if nodes[c][0]=='O' else (c,a)
        if nodes[i][0]!='C' or nodes[j][0]!='O' or degree[i]!=4:continue
        p=np.array(nodes[i][1:]);d=np.array(nodes[j][1:])-p
        if not .66*L<np.linalg.norm(d)<1.45*L:continue
        v=np.array([-d[1],d[0]])
        xy=(p+np.linspace(.12,.65,14)[:,None,None]*d+np.linspace(-.22,.22,45)[:,None]*v).astype('float32')
        signal=cv2.remap(ink,xy,None,cv2.INTER_LINEAR)
        mask=signal>95
        widths=mask.sum(axis=1)
        if widths.min()<4 or np.median(widths[-4:])-np.median(widths[:4])<6:continue
        if np.corrcoef(widths,np.arange(len(widths)))[0,1]<.78:continue
        if np.mean((np.diff(np.pad(mask.astype(int),((0,0),(1,1))),axis=1)==1).sum(axis=1)==1)<.85:continue
        b[k]=(a,c,1);b.stereo[a,c]=(i,1);b.drawn.discard((a,c))

def faint_graph(im,result):
    """Retry strongly fragmented light scans before giving up on the strokes."""
    nodes,b,L=result
    if max(im.size)>830 or len(nodes)<16 or junction_net() is None:return result
    # Avoid changing complete candidate graphs.
    roots=list(range(len(nodes)))
    def root(i):
        while i!=roots[i]:i=roots[i]
        return i
    for i,j,_ in b:roots[root(i)]=root(j)
    parts=len({root(i)for i in range(len(nodes))})
    sulfonate=any(r[0]=='S' for r in nodes) and sum(int(p[0]<0) for p in getattr(b,'props',{}).values())>=2
    if parts<4 and not sulfonate:return result
    raw=255-_min_channel(im)
    levels=raw[raw>32]
    if not len(levels) or np.median(levels)>135:return result
    pix=cv2.resize(raw.astype('float32'),None,fx=2,fy=2,interpolation=cv2.INTER_CUBIC)
    bright=np.clip((pix-11)*2.,0,255)
    view=Image.fromarray((255-bright).astype('uint8')).convert('RGB')
    f=formula_labels(ink_labels(view))
    try:base=contour_graph(view)
    except (ValueError,RuntimeError,cv2.error):base=None
    scale=geometric_scale(f,base)
    options=[]
    for size in (32,30,34):
        try:
            z=build_keys(f,scale,size)
            check_tapered_oxygen(z,bright)
            restore_imines(view,z)
            st=candidate_stats(z,f)
            if st is None:continue
            # A detached cation is a valid part of an expanded salt.
            ions=sum(s in ('Na','K','Li') and getattr(z[1],'props',{}).get(i,(0,0))[0]==1 for i,(s,*_)in enumerate(z[0]))
            if parts<4 and (not ions or ions!=sum(int(p[0]<0) for p in getattr(z[1],"props",{}).values())):continue
            if st[1]-ions!=1 or st[2]>1 or st[-1]<.68*len(nodes):continue
            options.append(('contrast',st,z))
        except (RuntimeError,ValueError,cv2.error):continue
    best=pick_candidate(options)
    if not best:return result
    pts,e,length=best[2]
    e.review='浅色扫描图经增强后重新连接，请核对立体键、盐和基团。'
    return [(s,(u-.5)/2,(v-.5)/2)for s,u,v in pts],e,length/2


# Paired spellings put the bonded atom on opposite sides of the label.
_LONG_GROUPS = (
    ('NBoc','BocN','NC(=O)OC(C)(C)C'),
    ('NPh','PhN','Nc1ccccc1'), ('NHPh','PhHN','Nc1ccccc1'),
    ('SPh','PhS','Sc1ccccc1'), ('SAc','AcS','SC(C)=O'),
    ('NBn','BnN','NCc1ccccc1'), ('NAc','AcN','NC(C)=O'),
    ('NTs','TsN','NS(=O)(=O)c1ccc(C)cc1'), ('NHTs','TsHN','NS(=O)(=O)c1ccc(C)cc1'),
    ('NCbz','CbzN','NC(=O)OCc1ccccc1'), ('NHCbz','CbzHN','NC(=O)OCc1ccccc1'),
    ('OTMS','TMSO','O[Si](C)(C)C'), ('OTBS','TBSO','O[Si](C)(C)C(C)(C)C'),
    ('OTBDMS','TBDMSO','O[Si](C)(C)C(C)(C)C'), ('OTBDPS','TBDPSO','O[Si](c1ccccc1)(c1ccccc1)C(C)(C)C'),
    ('SiMe3','Me3Si','[Si](C)(C)C'), ('SiPh3','Ph3Si','[Si](c1ccccc1)(c1ccccc1)c1ccccc1'),
    ('OMOM','MOMO','OCOC'), ('OtBu','tBuO','OC(C)(C)C'), ('OiPr','iPrO','OC(C)C'),
    ('OC6H5','C6H5O','Oc1ccccc1'), ('OCH2CH3','CH3CH2O','OCC'), ('OCONH2','H2NOCO','OC(N)=O'),
    ('COOtBu','tBuOOC','C(=O)OC(C)(C)C'), ('CO2tBu','tBuO2C','C(=O)OC(C)(C)C'),
    ('CO2Ph','PhO2C','C(=O)Oc1ccccc1'), ('CO2Bn','BnO2C','C(=O)OCc1ccccc1'), ('COPh','PhOC','C(=O)c1ccccc1'),
    ('SO2CF3','F3CO2S','S(=O)(=O)C(F)(F)F'), ('SO2Me','MeO2S','S(=O)(=O)C'),
    ('SO2Cl','ClO2S','S(=O)(=O)Cl'), ('SO2','O2S','S(=O)=O'), ('OSO3H','HO3SO','OS(=O)(=O)O'),
    ('SO3-','-O3S','S(=O)(=O)[O-]'), ('COO-','-OOC','C(=O)[O-]'),
    ('CO2Na','NaO2C','C(=O)[O-].[Na+]'), ('COONa','NaOOC','C(=O)[O-].[Na+]'),
    ('CO2K','KO2C','C(=O)[O-].[K+]'), ('COOK','KOOC','C(=O)[O-].[K+]'),
    ('ONa','NaO','[O-].[Na+]'), ('OLi','LiO','[O-].[Li+]'), ('OK','KO','[O-].[K+]'),
    ('CF2Br','BrCF2','C(F)(F)Br'), ('CF2Cl','ClCF2','C(F)(F)Cl'), ('SCF3','F3CS','SC(F)(F)F'),
    ('C2F5','F5C2','C(F)(F)C(F)(F)F'), ('CF2CF3','F3CF2C','C(F)(F)C(F)(F)F'),
    ('Bpin','pinB','B1OC(C)(C)C(C)(C)O1'),
)
_REVERSED={back for front,back,smi in _LONG_GROUPS}
for _front,_back,_smi in _LONG_GROUPS:
    _EXTRA_GROUPS[_front]=_EXTRA_GROUPS[_back]=_smi
_EXTRA_GROUPS.update({'CF2H':'C(F)F','CH2F':'CF','CHCl2':'C(Cl)Cl','CH2I':'CI','CF3O':'OC(F)(F)F',
    'CF3S':'SC(F)(F)F','CF3SO2':'S(=O)(=O)C(F)(F)F','SO2Et':'S(=O)(=O)CC',
    'iBu':'CC(C)C','sBu':'C(C)CC','n-Bu':'CCCC','nPr':'CCC','n-Pr':'CCC','tertBu':'C(C)(C)C',
    'NMe3+':'[N+](C)(C)C','NEt3+':'[N+](CC)(CC)CC','TBDMS':'[Si](C)(C)C(C)(C)C',
    'TBDPS':'[Si](c1ccccc1)(c1ccccc1)C(C)(C)C','MOM':'COC'})
_REVERSED.update(('CF3O','CF3S','CF3SO2'))
for _n in range(3,13):
    _label=f'C{_n}H{2*_n+1}'
    _EXTRA_GROUPS[_label]='C'*_n
    _EXTRA_GROUPS['O'+_label]=_EXTRA_GROUPS[_label+'O']='O'+'C'*_n
    _REVERSED.add(_label+'O')


def group_anchor(ink,cap,x,y,w,z):
    # Alkyl formulas such as C5H11 may meet a bond on either side.
    r=max(2,round(.85*cap))
    sl=ink[max(0,round(y-.35*cap)):round(y+1.32*cap)]
    left=np.sum(sl[:,max(0,x-r):x]>46)
    right=np.sum(sl[:,x+w:x+w+r]>46)
    return x+w-.44*cap if right>left+1 else x+.44*cap

def subscripts_between(rows,ink,h):
    for i,(s,x,y,w,z,*_) in enumerate(rows):
        if s not in ('C','H','O','F','S','N','Et','Me','Cl'):continue
        others=[r for r in rows if not r[0].isdigit() and x+.44*h<r[1]<x+5.8*h and abs(y-r[2])<.24*h]
        if not others:continue
        left=round(x-w*.48)
        seen_gap=False;last=x
        for t,a,b,u,v,*_ in sorted(others,key=lambda r:r[1]):
            if a-last>2.16*h:break
            seen_gap|=a-last>1.32*h
            last=a
            if not seen_gap or left<0:continue
            end=round(a+.53*u)
            top=max(0,round(y-.57*h));bottom=min(ink.shape[0],round(y+.98*h))
            patch=ink[top:bottom,left:end]
            if not patch.size:continue
            dx,dy,p,q=cv2.boundingRect((patch>.21*patch.max()).astype('uint8'))
            if p>1.6*h and q>1.09*h:yield left+dx,top+dy,p,q


@lru_cache(256)
def group_query(motif):
    # A normalized RDKit graph lets the vote distinguish a complete printed
    # abbreviation from a partially reconstructed group with the same anchor.
    m=Chem.MolFromSmiles('*'+motif.split('.')[0])
    if m is None:return
    query=Chem.RWMol(m)
    query.RemoveAtom(0)
    return query.GetMol()

def check_lactam(result,features):
    pts,b,L=result
    if not 10<L<55:return result
    adj=[{}for i in pts]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    carbonyl=[i for i,(s,*_) in enumerate(pts)if s=='C' and len(adj[i])==2 and
        sum(adj[i].values())==3 and any(o==2 and pts[k][0]=='O'for k,o in adj[i].items())]
    if not carbonyl:return result
    ink,x,y,h,rows=features
    pos=np.asarray([p[1:]for p in pts])
    for a in carbonyl:
        for n in set(j for i in adj[a] for k in adj[i] if k!=a for j in adj[k] if pts[j][0]=='N'):
            if n in adj[a] or len(adj[n]) not in (1,2) or sum(adj[n].values())>2:continue
            d=pos[n]-pos[a]
            length=np.linalg.norm(d)
            if not max(1.25*h,.44*L)<length<1.25*L:continue
            if any((pos[j]-pos[a])@d>.30*length*np.linalg.norm(pos[j]-pos[a])for j in adj[a]):continue
            if any((pos[j]-pos[n])@d<-.50*length*np.linalg.norm(pos[j]-pos[n])for j in adj[n]):continue
            normal=np.array([-d[1],d[0]])
            end=min(.69,1.-.65*h/length)
            t=np.linspace(.19,end,13);r=np.linspace(-.20,.20,23)
            xy=(pos[a]-[x,y]+t[:,None,None]*d+r[:,None]*normal).astype('float32')
            stripe=cv2.remap(ink,xy,None,cv2.INTER_LINEAR)
            if np.mean(stripe.max(axis=1)>67)<.94 or np.median(stripe[:,[0,-1]])>35:continue
            if np.ptp(stripe.argmax(axis=1))>7:continue
            b.append((*sorted((a,n)),1));adj[a][n]=adj[n][a]=1
            break
    return result


def stacked_sulfonyl(ink,cap,rows,revised,removed,proposals):
    for j,(s,x,y,w,h,q,c) in enumerate(rows):
        if s!='S' or j in removed or q*c<.67:continue
        for t,score,(u,v,a,b) in proposals:
            if t!='O2' or score<.87:continue
            if abs(u+.47*cap-x)>.29*cap or not .91*cap<abs(v+.5*cap-y)<1.62*cap:continue
            overlaps=[k for k,r in enumerate(rows) if u-.12*cap<r[1]<u+a+.12*cap and v-.1*cap<r[2]<v+b+.1*cap]
            if not any(rows[k][0]=='O' for k in overlaps) or removed.intersection(overlaps):continue
            idx=len(revised)
            revised.append(('S',x,y,w,h,1.,score))
            revised.words[idx]=('S','S(=O)=O');revised.names[idx]='SO2'
            revised.append(('_',u+.5*a,v+.5*b,a,b,1.,score))
            removed.update([j,*overlaps]);break

_CHAIN_LABELS={'F3CO':'OC(F)(F)F','OCF3':'OC(F)(F)F','NCH2COCH3':'NCC(C)=O','NCH2CH3':'NCC','NCH2Ph':'NCc1ccccc1',
               'C6H5CH2':'Cc1ccccc1','CH2CH2OH':'CCO','CH2CH2CN':'CCC#N','CH2CN':'CC#N',
               'CH2CH2Cl':'CCCl','CH2CH2Br':'CCBr','CH2CH2CH3':'CCC','CH2CH2CH2CH3':'CCCC',
               'OCF2H':'OC(F)F','CF2HO':'OC(F)F','SO2CH2CH3':'S(=O)(=O)CC'}
_EXTRA_GROUPS.update(_CHAIN_LABELS)
_REVERSED.update(('CF2HO','C6H5CH2'))

def methylene_labels(rows,h,proposals):
    for tag,p,(x,y,w,z) in proposals:
        if not tag.startswith('(CH2)') or not tag[-1].isdigit() or p<.95:continue
        n=int(tag[-1])
        ends=[r for r in rows if r[0] in ('F','Br','Cl') and r[-2]*r[-1]>.78 and
              .1*h<r[1]-x-w<1.15*h and abs(r[2]-y-.5*h)<.35*h]
        if len(ends)!=1:continue
        t,a,b,u,v,*_=ends[0]
        yield tag+t,.98,(x,y,round(a+u*.55)-x,z)
for _n in range(2,10):
    for _halogen in ('F','Cl','Br'):
        _EXTRA_GROUPS['(CH2)'+str(_n)+_halogen]='C'*_n+_halogen


def circled_signs(ink,cap,rows):
    """A close but unattached ring below N can contain a minus stroke."""
    if not any(r[0]=='O'for r in rows):return rows
    for j,(s,x,y,w,z,q,c) in enumerate(rows):
        if s!='N' or j in rows.charges:continue
        for i,(t,u,v,a,b,r,p) in enumerate(rows):
            if t!='O' or not (1.07*cap<v-y<1.73*cap and abs(x-u)<.28*cap):continue
            if a<.83*cap or not .77<a/b<1.23:continue
            strip=cv2.getRectSubPix(ink,(max(2,round(.36*a)),max(3,round(.61*b))),(float(u-.5),float(round(v)-.5))).astype(float)
            if strip.shape[0]<3 or strip.shape[1]<2:continue
            line=strip.mean(axis=1)
            if max(line[1:-1])<max(66,line[0]+42,line[-1]+45):continue
            rows.charges[j]=-1
            rows[i]=('_',u,v,a,b,r,p)
            break
    return rows


def iodine_endpoints(im,result):
    """A sans-serif I is a detached upright stroke, often too narrow for OCR."""
    nodes,e,L=result
    if L<9 or L>130:return result
    colored=len(nodes)>90 or im.width*im.height>1800000
    if colored:
        if im.width*im.height>8600000:return result
        purple=cv2.inRange(np.asarray(im.convert('RGB')),(65,0,129),(229,85,255))
        if not cv2.countNonZero(purple):return result
    adj=[[]for _ in nodes]
    for a,b,o in e:adj[a].append((b,o));adj[b].append((a,o))
    terminals=[j for j,(s,*_) in enumerate(nodes)if s=='C' and len(adj[j])==1 and adj[j][0][1]==1]
    if not terminals:return result
    pos=np.asarray([r[1:]for r in nodes])
    L=np.median([np.linalg.norm(pos[i]-pos[j])for i,j,o in e])
    ink=255-_min_channel(im)
    _,cc,parts,_=cv2.connectedComponentsWithStats((ink>65).astype('uint8'))
    h=type_size(ink)
    drop=set()
    for k,(x,y,w,z,area) in enumerate(parts[1:],1):
        if colored and cv2.countNonZero(purple[y:y+z,x:x+w])<.38*w*z:continue
        if z<4 or not .24*L<z<.59*L or not .06<w/z<(.49 if z<7 else .32):continue
        if h and not .64*h<z<1.36*h:continue
        if area<.61*w*z or ink[y:y+z,x:x+w].max()<(82 if z<=6 else 108):continue
        center=np.array([x+w/2,y+z/2])
        for j in terminals:
            if j in drop or nodes[j][0]!='C' or any(j in key for key in e.stereo):continue
            a=adj[j][0][0]
            d=pos[j]-pos[a];length=np.linalg.norm(d)
            extra=None
            if (.20*L<length<.60*L and nodes[a][0]=='C' and len(adj[a])==2 and
                abs(d[1])>.88*length and max(np.linalg.norm(pos[t]-center) for t in (a,j))<.34*L):
                extra=j;j=a
                a=next(k for k,_ in adj[j] if k!=extra)
                d=pos[j]-pos[a];length=np.linalg.norm(d)
            if not .54*L<length<1.38*L or not .88*L<np.linalg.norm(center-pos[a])<1.35*L:continue
            u=d/length
            delta=center-pos[j]
            if not (-.33 if abs(u[1])>.94 else -.08)*L<delta@u<.47*L or abs(delta@np.array([-u[1],u[0]]))>.14*L:continue
            if np.count_nonzero(np.linalg.norm(pos-center,axis=1)<.57*L)!=1+int(extra is not None):continue
            l=max(0,x-z);top=max(0,y-z)
            mask=cc[top:y+2*z,l:x+w+z]
            yy,xx=np.nonzero((mask!=k)&(mask>0))
            if not len(xx):continue
            dx=xx+l-center[0];dy=yy+top-center[1]
            if np.any((dx*u[0]+dy*u[1]>0)|(np.abs(dx*u[1]-dy*u[0])>.15*L)):continue
            # A tiny fragment broken off the end of a vertical stroke is
            # ambiguous unless the gap spans several stroke widths.
            if abs(u[1])>.94 and (z<7 or np.hypot(dx,dy).min()<.62*z):continue
            nodes[j]=('I',*center)
            if extra is not None:drop.add(extra)
            break
    if drop:
        mapping={i:j for j,i in enumerate(k for k in range(len(nodes))if k not in drop)}
        nodes[:]=[nodes[i] for i in mapping]
        e[:]=[(mapping[i],mapping[j],o)for i,j,o in e if i not in drop and j not in drop]
        e.stereo={(mapping[i],mapping[j]):(mapping[t],o)for (i,j),(t,o) in e.stereo.items()if i not in drop and j not in drop}
        e.drawn={(mapping[i],mapping[j])for i,j in e.drawn if i not in drop and j not in drop}
        e.props={mapping[i]:q for i,q in getattr(e,'props',{}).items()if i not in drop}
        e.review='末端竖笔可能是碘原子或短键，请核对。'
    return result


def retain_unbound(features,result):
    nodes,b,L=result
    for symbol,x,y in getattr(features[4],'unbound',()):
        if any(np.hypot(a-x,c-y)<.78*L for _,a,c in nodes):continue
        nodes.append((symbol,x,y))
        b.review='图中存在未连键的独立分子式，已保留，请核对。'
    return result

def extend_alkynes(im,result):
    nodes,b,L=result
    if L<14 or not any(o==3 for i,j,o in b):return result
    pos=np.array([r[1:] for r in nodes])
    pred=np.bincount([k for a,c,_ in b for k in (a,c)],minlength=len(nodes))
    ink=255-_min_channel(im)
    for i,j,o in list(b):
        if o!=3:continue
        for a,c in ((i,j),(j,i)):
            if nodes[c][0]!='C' or pred[c]!=1:continue
            d=pos[c]-pos[a];u=np.array([-d[1],d[0]])
            if not .82*L<np.linalg.norm(d)<1.2*L:continue
            t=np.arange(.16,1.29,.02)
            grid=(pos[c]+t[:,None,None]*d+np.linspace(-.13,.13,23)[:,None]*u).astype('float32')
            patch=cv2.remap(ink,grid,None,cv2.INTER_LINEAR)
            stops=np.flatnonzero(patch.max(axis=1)<45)
            if not len(stops) or not .84<t[stops[0]]<1.16:continue
            mid=patch[:stops[0]]
            if np.ptp(mid.argmax(axis=1))>6 or np.mean((mid[:,[0,-1]]>45))>.08:continue
            end=pos[c]+(t[stops[0]]-.01)*d
            if min(np.linalg.norm(end-r[1:])for r in nodes)<.55*L:continue
            k=len(nodes)
            nodes.append(('C',*end));b.append((c,k,1))
    return result


def recover_solid_to_letter(im,result):
    nodes,b,L=result
    if L<22 or not b:return
    adj=[[] for _ in nodes]
    for a,c,o in b:adj[a].append((c,o));adj[c].append((a,o))
    existing={k for k,style in b.stereo.values()}
    ink=None
    for a,c,o in b:
        if o!=1 or (a,c) in b.stereo:continue
        i,j=(a,c) if nodes[a][0]=='C' else (c,a)
        if nodes[i][0]!='C' or nodes[j][0]not in ('O','N','H','F','Cl','Br','S'):continue
        if i in existing or len(adj[i])not in (3,4) or any(order!=1 for _,order in adj[i]):continue
        p=np.array(nodes[i][1:]);d=np.array(nodes[j][1:])-p
        if not .81*L<np.linalg.norm(d)<1.28*L:continue
        if ink is None:ink=255-_min_channel(im)
        v=np.array([-d[1],d[0]])
        xy=(p+np.linspace(.145,.575,21)[:,None,None]*d+np.linspace(-.17,.17,35)[:,None]*v).astype('float32')
        signal=cv2.remap(ink,xy,None,cv2.INTER_LINEAR)
        mask=signal>87
        widths=mask.sum(axis=1)
        if min(widths)<2 or max(widths)>30 or np.ptp(widths)<5:continue
        if np.mean(widths[-4:])<max(10,1.48*np.mean(widths[:4])):continue
        if np.corrcoef(np.arange(len(widths)),widths)[0,1]<.88:continue
        if mask[:,[0,-1]].any() or not np.all((np.diff(mask.astype(int),axis=1)==1).sum(axis=1)==1):continue
        if np.ptp(mask@np.arange(35)/widths)>5:continue
        b.stereo[a,c]=(i,1);existing.add(i)
    if len(nodes)>75 or im.width*im.height>2600000 or not 25<=L<=150:return
    if ink is None:ink=255-_min_channel(im)
    coords=[np.asarray(r[1:])for r in nodes]
    sym=[r[0] for r in nodes]
    edges={tuple(sorted((i,j))):o for i,j,o in b}
    marks={}
    terminal_hashes(coords,sym,edges,(ink>106).astype('uint8'),L,marks)
    for (i,j),(k,style) in marks.items():
        if i in existing or np.min(np.linalg.norm(np.array([r[1:]for r in nodes])-coords[j],axis=1))<.38*L:continue
        dest=len(nodes);nodes.append(('C',*coords[j]));b.append((i,dest,1))
        b.stereo[i,dest]=(i,style);existing.add(i)


def outside_captions(im):
    """Remove detached mixed-case captions and paragraphs outside a drawing."""
    if max(im.size)>1950 or min(im.size)<80:return im
    ink=255-_min_channel(im)
    h=type_size(ink)
    if not 7.5<=h<=43:return im
    mask=(ink>85).astype('uint8')
    count,cc,st,_=cv2.connectedComponentsWithStats(mask)
    if not 15<count<6500:return im
    _,_,w,z,_=st[1:].T
    if not np.any((w>4.8*h)&(z>3*h)):return im
    width=round(1.1*h)
    _,ids,groups,_=cv2.connectedComponentsWithStats(cv2.dilate(mask,np.ones((width,width),np.uint8)))
    erase=annotation_ids(ink,st,h) | prose_ids(ink,cc,st,h) | alternative_caption(ink,cc,st,h) | conjunction_ids(ink,cc,st,h)
    for k,(x,y,w,z,n)in enumerate(groups[1:],1):
        if w<5*h or z<1.42*h:continue
        part=cc[y:y+z,x:x+w]
        chosen=np.unique(part[ids[y:y+z,x:x+w]==k])
        chosen=chosen[chosen>0]
        if len(chosen)<7:continue
        a,b,u,v,area=st[chosen].T
        if max(u)>4.15*h or max(v)>2.12*h:continue
        if len(chosen)>20 and w>13*h and np.mean((v>.46*h)&(u<1.8*h))>.59:
            erase.update(chosen);continue
        if z>3.4*h or max(u)>1.69*h:continue
        cap=max(np.percentile(v,80),h)
        baseline=np.median(b+v)
        lower=(v>.52*cap)&(v<.81*cap)&(u>.22*cap)&(abs(b+v-baseline)<.14*cap)
        upper=(v>.84*cap)&(v<1.16*cap)&(abs(b+v-baseline)<.14*cap)
        if lower.sum()>=3 and upper.sum()>=1 and (lower|upper).sum()>=.61*len(chosen):
            erase.update(chosen)
    if not erase:return im
    linked_caption_rows(im,ink,cc,st,h,erase)
    flag=np.zeros(count,np.uint8);flag[list(erase)]=1
    pix=np.array(im.convert('RGB'))
    pix[cv2.dilate(flag[cc],np.ones((5,5),np.uint8))>0]=255
    return Image.fromarray(pix)


def long_carbonyl_path(im,result):
    """Follow previously unassigned ink between two pendant carbonyl C atoms."""
    nodes,b,L=result
    if len(nodes)<58 or not 12<L<105 or im.width*im.height>5200000:return
    neighbors=[{}for _ in nodes]
    for a,c,o in b:neighbors[a][c]=neighbors[c][a]=o
    eligible=[i for i,(s,*_)in enumerate(nodes) if s=='C' and len(neighbors[i])==2 and
        sum(neighbors[i].values())==3 and any(nodes[j][0]=='O' and o==2 for j,o in neighbors[i].items())]
    if len(eligible)<2:return
    p=np.array([r[1:]for r in nodes])
    xy=np.rint(p).astype('int32')
    ink=(_min_channel(im)<153).astype('uint8')
    for i,j,o in b:
        cv2.line(ink,tuple(xy[i]),tuple(xy[j]),0,max(3,round(.35*L)))
    for i,(s,*_)in enumerate(nodes):
        if s!='C':cv2.circle(ink,tuple(xy[i]),round(.39*L),0,-1)
    curves=cv2.findContours(ink,cv2.RETR_EXTERNAL,cv2.CHAIN_APPROX_NONE)[0]
    for curve in curves:
        pts=curve.reshape(-1,2)
        if len(pts)<5*L or len(pts)>33*L:continue
        area=cv2.contourArea(curve);length=cv2.arcLength(curve,True)
        if area/max(length,1)>.075*L:continue
        near=[i for i in eligible if np.min(np.linalg.norm(pts-p[i],axis=1))<.44*L]
        if len(near)!=2:continue
        i,j=near
        if j in neighbors[i] or np.linalg.norm(p[j]-p[i])<2.65*L:continue
        first=np.linalg.norm(pts-p[i],axis=1).argmin()
        pts=np.roll(pts,-first,axis=0)
        last=np.linalg.norm(pts-p[j],axis=1).argmin()
        paths=[]
        for line in (pts[:last+1],np.vstack((pts[0],pts[last:][::-1]))):
            line=np.vstack((p[i],line,p[j])).astype('float32')
            paths.append(cv2.approxPolyDP(line,.104*L,False).reshape(-1,2))
        a,c=paths
        if a.shape!=c.shape or not 3<=len(a)<=7:continue
        if np.linalg.norm(a-c,axis=1).max()>.20*L:continue
        route=(a+c)*.5
        steps=np.linalg.norm(np.diff(route,axis=0),axis=1)
        if min(steps)<.65*L or max(steps)>4.*L:continue
        if np.min(np.linalg.norm(p[:,None]-route[None,1:-1],axis=2))<.43*L:continue
        k=i
        for pt in route[1:-1]:
            q=len(nodes);nodes.append(('C',*map(float,pt)))
            b.append((k,q,1));k=q
        b.append((j,k,1))
        eligible.remove(i);eligible.remove(j)
        b.review='沿连续折线连接了明显长于其他键的片段，请核对原图。'


def resolve_dense_links(im,res):
    """Repair interrupted, crossing and tapered links in dense drawings."""
    nodes,b,L=res
    if not 10<=L<=174 or not 8<=len(nodes)<=400:return res
    if b and L>42:L=float(np.median([np.hypot(nodes[i][1]-nodes[j][1],nodes[i][2]-nodes[j][2]) for i,j,_ in b]))
    p=np.array([r[1:]for r in nodes])
    adj=[{}for r in nodes]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    ink=None
    def ribbon(i,j,r=.05):
        nonlocal ink
        if ink is None:ink=255-_min_channel(im)
        d=p[j]-p[i]
        v=np.array([-d[1],d[0]])*L/np.linalg.norm(d)
        xy=p[i]+np.linspace(0,1,51)[:,None,None]*d+np.linspace(-r,r,19)[:,None]*v
        return cv2.remap(ink,xy.astype('float32'),None,cv2.INTER_LINEAR)
    # A terminal point on a wedge from a planar amide N can be a bend
    # beyond which the ink tapers to the actual stereogenic carbon.
    for edge,(n,code) in list(b.stereo.items()):
        if code!=1 or nodes[n][0]!='N' or len(adj[n])!=3:continue
        j=sum(edge)-n
        if nodes[j][0]!='C' or len(adj[j])!=1:continue
        if not any(nodes[i][0]=='C' and 2 in adj[i].values()for i in adj[n]):continue
        opts=[]
        lengths=np.linalg.norm(p-p[j],axis=1)
        for i in np.flatnonzero((lengths>.46*L)&(lengths<1.2*L)):
            i=int(i)
            if nodes[i][0]!='C' or len(adj[i])!=2 or sum(adj[i].values())!=2:continue
            if n in adj[i] or any(i in k for k in b.stereo):continue
            dot=(p[i]-p[j])@(p[n]-p[j])/(lengths[i]*lengths[n])
            if not -.97<dot<-.2:continue
            w=(ribbon(j,i,.22)>78).sum(axis=1)
            a=w[3:14].mean();c=w[34:44].mean()
            if min(w[3:45])>=2 and a>6.4 and a>1.26*c and c<8:opts.append(i)
        if len(opts)!=1:continue
        i=opts[0]
        del b.stereo[edge]
        k=tuple(sorted((j,i)));b.append((*k,1));b.stereo[k]=(i,1)
        adj[j][i]=adj[i][j]=1
        b.review='识别到弯折处的实楔键，请核对立体构型。'
    # A broken horizontal stroke passing behind a continuous bond has
    # clear white space on BOTH sides of the crossing. Never split a solid T.
    for i,row in enumerate(nodes):
        if row[0]!='C' or len(adj[i])!=3 or sum(adj[i].values())!=3:continue
        if any(i in k for k in b.stereo):continue
        pts=p[list(adj[i])]-p[i];length=np.linalg.norm(pts,axis=1)
        if min(length)<.2*L or max(length)>1.25*L:continue
        unit=pts/length[:,None]
        x,y=np.unravel_index(np.argmin(unit@unit.T),(3,3))
        if unit[x]@unit[y]>-.986:continue
        z=3-x-y
        if abs(unit[x]@unit[z])>.62:continue
        a,c,t=[list(adj[i])[k]for k in (x,y,z)]
        if c in adj[a]:continue
        d=p-p[i];l=np.linalg.norm(d,axis=1)
        opts=[]
        for j in np.flatnonzero((l>.23*L)&(l<1.10*L)&(d@unit[z]<-.982*l)):
            j=int(j)
            if nodes[j][0]!='C' or j in adj[t]:continue
            reduce=None
            if sum(adj[j].values())>=4:
                if L<42 or len(adj[j])!=3 or sorted(adj[j].values())!=[1,1,2]:continue
                neighbor=next(k for k in adj[j] if adj[j][k]==2)
                if nodes[neighbor][0]!='C' or len(adj[neighbor])!=2:continue
                patch=ribbon(j,neighbor,.22)[17:36]
                if min(patch.max(axis=1))<98 or np.max(np.sum(patch>55,axis=1))>4:continue
                if (patch[:,:5]>44).any() or (patch[:,-5:]>44).any():continue
                reduce={j,neighbor}
            if not all(nodes[f][0]=='C'for f in (a,c,t)):continue
            if (ribbon(a,c).max(axis=1)[5:-5]<70).any():continue
            broken=True
            for f in (t,j):
                vals=ribbon(i,f).max(axis=1)
                ix=np.arange(51)*l[f]/50/L
                if not ((vals<65)&(ix>.035)&(ix<.175)).any() or (vals[(ix>.21)&(ix<.9*l[f]/L)]<73).any():broken=False
            # With no gaps, require two ordinary-length complete bonds,
            # an implausibly close junction and a fourth aligned branch.
            overlay=(min(length)<.55*L and .19*L<l[j]<.43*L
                and len(adj[j])==3 and len(adj[a])+len(adj[c])>=5
                and .91*L<np.linalg.norm(p[j]-p[t])<1.29*L
                and .88*L<np.linalg.norm(p[a]-p[c])<1.23*L
                and np.min(ribbon(j,t).max(axis=1)[4:-4])>72)
            if (broken and reduce is None) or overlay:opts.append((j,reduce))
        if len(opts)!=1:continue
        j,reduce=opts[0]
        def ix(k):return k-int(k>i)
        other=Bonds([(ix(u),ix(v),1 if reduce=={u,v} else o)for u,v,o in b if i not in (u,v)]+
                    [(ix(a),ix(c),1),(ix(j),ix(t),1)],
                    {(ix(u),ix(v)):(ix(n),o)for (u,v),(n,o) in b.stereo.items()})
        other.props={ix(k):v for k,v in getattr(b,'props',{}).items() if k!=i}
        other.drawn={(ix(u),ix(v))for u,v in b.drawn if i not in (u,v)}
        other.review='有两条疑似交叉的键线，请核对连接。'
        result=nodes[:i]+nodes[i+1:],other,L
        if Chem.MolFromMolBlock(block(*result)) is not None:return result
    return res


def separate_charged_ester(im,res):
    """A terminal methyl drawn against a carboxylate is not an N-O bond."""
    nodes,b,L=res
    props=getattr(b,'props',{})
    positive=[i for i in props if props[i][0]==1 and nodes[i][0]=='N']
    if not positive or not 15<=L<=96:return
    p=np.array([q[1:] for q in nodes])
    adj=[{}for _ in nodes]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    for n in positive:
        if len(adj[n])not in (3,4) or sum(adj[n].values())!=len(adj[n]):continue
        terminals=[i for i in adj[n] if nodes[i][0]=='C' and len(adj[i])==1]
        os=[i for i in adj[n] if nodes[i][0]=='O' and len(adj[i])==2 and sum(adj[i].values())==2]
        if len(adj[n])==3:
            os=[a for a,r in enumerate(nodes) if r[0]=='O' and len(adj[a])==1 and
                sum(adj[a].values())==1 and 1.25*L<np.linalg.norm(p[a]-p[n])<1.95*L]
        if len(terminals)!=2 or len(os)!=1:continue
        i=os[0];k=next((j for j in adj[i]if j!=n),n)
        if nodes[k][0]!='C' or not any(nodes[v][0]=='O' and o==2 for v,o in adj[k].items()):continue
        if not 1.25*L<np.linalg.norm(p[i]-p[n])<1.95*L:continue
        if len(adj[n])==4 and min(np.linalg.norm(p[t]-p[i]) for t in terminals)>.73*L:continue
        ink=(_min_channel(im)<183).astype('uint8')
        _,mask,stats,_=cv2.connectedComponentsWithStats(ink)
        sign=False;tips=[]
        for a,(x,y,w,h,area) in enumerate(stats[1:],1):
            dx,dy=(np.array([x+w*.5,y+h*.5])-p[i])/L
            if .26<abs(dx)<.5 and -.35<dy<-.08 and .1*L<w<.32*L and h<=.51*w and area>.82*w*h:sign=True
            if area<.021*L*L or not .33*L<max(w,h)<.95*L:continue
            center=np.array([x+w*.5,y+h*.5])
            if np.linalg.norm(center-p[n])>(.94 if len(adj[n])==3 else .84)*L:continue
            cc=np.column_stack(np.where(mask[y:y+h,x:x+w]==a))[...,::-1]+[x,y]
            d=cc-p[n];lens=np.linalg.norm(d,axis=1)
            if not .22*L<min(lens)<(.68 if len(adj[n])==3 else .54)*L or not .85*L<max(lens)<1.16*L:continue
            end=d[lens.argmax()];tip=end+p[n]
            if np.min(np.linalg.norm(p-tip,axis=1))<.5*L:continue
            if np.max(np.abs(d@[-end[1],end[0]]))>.095*L*np.linalg.norm(end):continue
            axis=p[list(adj[n])]-p[n]
            if (axis@end/np.linalg.norm(axis,axis=1)).max()>.82*np.linalg.norm(end):continue
            tips.append(tip)
        if not sign or len(tips)!=1:continue
        b[:]=[(u,v,o)for u,v,o in b if not (i in (u,v) and n in (u,v))]
        for key in list(b.stereo):
            if i in key:b.stereo.pop(key)
        props[i]=(-1,props.get(i,(0,0))[1])
        b.append((n,len(nodes),1));nodes.append(('C',*map(float,tips[0])))
        b.review='检测到相邻的正负离子，请核对甲基和盐的连接。'
        return


def annotation_ids(ink,st,h):
    """Find repeated detached labels such as '5 L-Thr' next to peptide chains."""
    if len(st)<85 or h<7:return set()
    x,y,w,v,area=st.T
    starts=np.flatnonzero((w<.86*h)&(w>.22*h)&(v>.74*h)&(v<1.32*h))
    if len(starts)<18 or len(starts)>570:return set()
    opts=[]
    for i in starts:
        cap=v[i]
        span=(x>x[i])&(x<x[i]+5.7*cap)&(abs(y+v*.5-y[i]-cap*.5)<.32*cap)&(v<1.23*cap)
        ids=np.flatnonzero(span)
        seq=[i]
        for j in ids[x[ids].argsort()]:
            k=seq[-1]
            if x[j]>x[k]+w[k]+.72*cap or w[j]>2.24*cap:break
            seq.append(j)
        if not 4<=len(seq)<=8:continue
        k=seq[-1]
        if not 3.7*cap<x[k]+w[k]-x[i]<5.9*cap:continue
        if (abs(y[seq]+v[seq]-y[i]-cap)[v[seq]>.48*cap]>.25*cap).any():continue
        # Require lowercase, on the baseline (subscripts sit lower).
        if not np.any((v[seq[2:]]>.48*cap)&(v[seq[2:]]<.93*cap)) and not (max(w[seq[1:]])>1.33*cap or min(v[seq])<.31*cap):continue
        border=max(2,int(.27*cap))
        region=ink[max(0,min(y[seq])-border):max((y+v)[seq])+border,max(0,x[i]-border):x[k]+w[k]+border]
        if np.count_nonzero(region>85)>area[seq].sum()+3:continue
        opts.append(seq)
    if len(opts)<4 or formula_net() is None:return set()
    hits=classify_formulas(ink,[tuple(st[q[0],:4]) for q in opts],formula_net())
    good=[seq for seq,(tag,prob,_)in zip(opts,hits)if tag.isdigit() and prob>.64]
    if len(good)<4 or len(good)<.52*len(opts):return set()
    return {i for seq in opts for i in seq}


def restore_long_rails(im,result):
    """Check pairs separated by unusually long continuous carbon strokes."""
    nodes,b,L=result
    if not b or not 6<=len(nodes)<=280:return
    pos=np.array([r[1:] for r in nodes])
    adj=[{} for _ in nodes]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    dist=np.linalg.norm(pos[:,None]-pos,axis=-1)
    L=float(np.median([dist[i,j]for i,j,_ in b]))
    if not 10<=L<=125:return
    carbon=[s=='C' and 1<=sum(a.values())<4 for (s,*_),a in zip(nodes,adj)]
    props=getattr(b,'props',{})
    hetero=[s in ('N','O') and 1<=sum(a.values())<(3 if s=='N'else 2)
            and not props.get(i,(0,0))[0] for i,((s,*_),a)in enumerate(zip(nodes,adj))]
    polar=np.outer(carbon,hetero)|np.outer(hetero,carbon)
    candidates=np.triu((dist>.76*L)&(dist<2.26*L)&
                       (np.outer(carbon,carbon)|(polar&(dist>1.21*L))),1)
    ii,jj=np.where(candidates)
    if not ii.size:return
    # Reject rays already occupied by a bond. A bridge may meet a junction
    # at an acute angle but it cannot be superimposed on an existing line.
    if len(ii)>2300:return
    direction=(pos[jj]-pos[ii])/dist[ii,jj,None]
    alive=np.ones(len(ii),bool)
    for end,sign in ((ii,1),(jj,-1)):
        vec=np.zeros((len(nodes),4,2))
        for i in set(end):
            j=list(adj[i])
            vec[i,:len(j)]=(pos[j]-pos[i])/np.maximum(dist[i,j,None],1.e-5)
        alive &= (sign*(vec[end]*direction[:,None,:]).sum(axis=2)).max(axis=1)<.84
    if not alive.any():return
    a,c=ii[alive],jj[alive]
    ink=255-_min_channel(im)
    limit=max(30,np.percentile(ink[ink>22],85)*.39) if (ink>22).any() else 72
    n=direction[alive][:,::-1]*[-1,1]
    half=(pos[a]+pos[c])*.5
    m=(half[:,None]+L*np.linspace(-.05,.05,7)[:,None]*n[:,None]).astype(np.float32)
    idx=np.flatnonzero(cv2.remap(ink,m,None,cv2.INTER_LINEAR).max(axis=1)>limit)
    allowed=[]
    for k in idx:
        i,j=int(a[k]),int(c[k])
        d=pos[j]-pos[i];v=n[k];vec=pos-pos[i]
        along=vec@d/(d@d)
        if np.any((along>.07)&(along<.93)&(abs(vec@v)<.23*L)):continue
        first=.30*L/dist[i,j] if hetero[i] else .03
        last=1-.30*L/dist[i,j] if hetero[j] else .97
        xy=(pos[i]+np.linspace(first,last,61)[:,None,None]*d
            +np.linspace(-.21,.21,43)[:,None]*v*L)
        raster=cv2.remap(ink,xy.astype('float32'),None,cv2.INTER_LINEAR)
        if (raster[:,15:28].max(axis=1)>limit).mean()<.986:continue
        # A fat patch or a second stroke in the central third could be
        # a label, a wedge, a crossing or a multiple bond.
        if np.mean((raster[19:42]>limit).sum(axis=1))>13:continue
        if max((raster[19:42,:10]>limit).mean(),(raster[19:42,-10:]>limit).mean())>.086:continue
        allowed.append((i,j))
    for i,j in allowed:
        if sum(i in k or j in k for k in allowed)>1:continue
        b.append((i,j,1))
        if Chem.MolFromMolBlock(block(*result)) is None:b.pop()
        else:b.review='检测到未连接的连续键线，请核对端点。'


def prose_ids(ink,cc,st,h):
    """Group close letters across a baseline without merging the bond beneath."""
    if h<6 or len(st)>1900:return set()
    size=(max(1,int(.16*h)),max(3,round(.54*h)))
    _,blocks,bounds,_=cv2.connectedComponentsWithStats(cv2.dilate((ink>85).astype('uint8'),np.ones(size,np.uint8)))
    erase=set()
    for k,(x,y,w,v,area) in enumerate(bounds[1:],1):
        if w<3.9*h or v<.75*h or v>2.22*h:continue
        region=cc[y:y+v,x:x+w]
        cluster=np.unique(region[blocks[y:y+v,x:x+w]==k])
        cluster=cluster[cluster!=0]
        if len(cluster)<6:continue
        X,Y,W,H,A=st[cluster].T
        cap=max(H)
        if max(W)>2.6*cap:continue
        flat=abs(Y+H-np.median((Y+H)[H>.62*cap]))<.16*cap
        if (flat&(H>.54*cap)).sum()<5:continue
        lower=flat&(H>.53*cap)&(H<.85*cap)
        under=np.mean(Y[lower])>min(Y)+.12*cap if lower.any()else False
        roman=np.count_nonzero(flat&(W<.28*cap)&(H>.66*cap))
        if lower.sum()>=3 and under and w>4.15*cap:
            erase.update(cluster)
        elif len(cluster)>8 and roman>=3 and w>6.*cap and np.sum(W>.93*cap)>=2:
            erase.update(cluster)
    return erase


def standardize_n_oxides(nodes,bonds):
    """Keep the raw Molfile and XML bond orders consistent with nitro/N-oxide charges."""
    val=[0]*len(nodes)
    for i,j,o in bonds:val[i]+=o;val[j]+=o
    prop=getattr(bonds,'props',{})
    for k,(a,b,o) in enumerate(bonds):
        if o!=2:continue
        n,v=(a,b) if nodes[a][0]=='N' else (b,a)
        if nodes[n][0]!='N' or nodes[v][0]!='O' or val[n]!=5 or val[v]!=2:continue
        if prop.get(n,(0,0))[0] or prop.get(v,(0,0))[0]:continue
        prop[n]=(1,prop.get(n,(0,0))[1])
        prop[v]=(-1,prop.get(v,(0,0))[1])
        bonds.props=prop
        bonds[k]=(a,b,1)
        val[n]-=1;val[v]-=1


def long_ether(im,result):
    """Recover a detached red O with two uninterrupted, unusually long strokes."""
    nodes,b,L=result
    if not b or not 52<=len(nodes)<=320 or not 25<=L<=180:return
    pts=np.array([r[1:]for r in nodes])
    val=[0]*len(nodes)
    for i,j,o in b:val[i]+=o;val[j]+=o
    candidates=[i for i,(s,*_)in enumerate(nodes)if s=='C' and val[i]<4]
    if len(candidates)<2:return
    rgb=np.asarray(im.convert('RGB'))
    mask=cv2.inRange(rgb,(183,0,0),(255,105,105))
    if not cv2.countNonZero(mask):return
    contours,tree=cv2.findContours(mask,cv2.RETR_CCOMP,cv2.CHAIN_APPROX_SIMPLE)
    for idx,cur in enumerate(contours):
        if tree[0,idx,2]<0 or tree[0,idx,3]>=0:continue
        x,y,w,h=cv2.boundingRect(cur)
        if not (.15*L<w<.50*L and .16*L<h<.64*L and .70*h<w<1.12*h):continue
        if not .60*w*h<cv2.contourArea(cur)<.88*w*h:continue
        p=np.array([x+.5*w,y+.5*h])
        dist=np.linalg.norm(pts-p,axis=1)
        if min(dist)<1.5*L:continue
        links=[]
        for i in candidates:
            if not 1.55*L<dist[i]<3.55*L:continue
            v=(pts[i]-p)/dist[i];normal=np.array([-v[1],v[0]])
            rel=pts-p
            if np.any((rel@v>.4*L)&(rel@v<dist[i]-.15*L)&(abs(rel@normal)<.17*L)):continue
            grid=(p+np.linspace(.88*h,dist[i]-.06*L,87)[:,None,None]*v+
                  np.linspace(-.06,.06,15)[:,None]*normal*L).astype('float32')
            color=cv2.remap(rgb,grid,None,cv2.INTER_LINEAR)
            # Carbon end black, oxygen end red, no label in between.
            dark=color.min(axis=2)<155
            if not dark.any(axis=1).all():continue
            red=(color[:,:,0]>173)&(color[:,:,1]<140)&(color[:,:,2]<140)
            if red[:27].any(axis=1).all() and not red[-27:].any():links.append(i)
        if len(links)!=2:continue
        i,j=links
        if (pts[i]-p)@(pts[j]-p)>-.23*dist[i]*dist[j]:continue
        q=len(nodes);nodes.append(('O',*map(float,p)))
        b.extend([(i,q,1),(j,q,1)])
        b.review='通过带颜色的长键追踪到氧原子，请核对大环连接。'
        return


def overlapping_hydrogens(im,res):
    """Two stereo-H letters can merge into one block with two crossbars."""
    nodes,e,L=res
    if L<28 or not e or len(e.stereo)<2:return
    p=np.array([n[1:]for n in nodes])
    L=float(np.median([np.linalg.norm(p[i]-p[j])for i,j,_ in e]))
    adj=[set()for _ in nodes]
    for i,j,o in e:adj[i].add(j);adj[j].add(i)
    ends=[(n,sum(key)-n)for key,(n,code)in e.stereo.items() if len(adj[n])==4
          and len(adj[sum(key)-n])==1 and nodes[sum(key)-n][0]=='C']
    for idx,(a,i)in enumerate(ends):
        for b,j in ends[idx+1:]:
            if b not in adj[a] or np.linalg.norm(p[i]-p[j])>.48*L:continue
            if nodes[i][0]!='C' or nodes[j][0]!='C':continue
            delta=p[[i,j]]-p[[a,b]]
            length=np.linalg.norm(delta,axis=1)
            if min(length)<.54*L or max(length)>.93*L:continue
            q=p[[a,b]]+delta*L/length[:,None]
            if np.linalg.norm(q[0]-q[1])>.25*L:continue
            c=q.mean(axis=0)
            left,top=np.floor(c-.49*L).astype(int)
            section=im.crop((left,top,left+round(L),top+round(L)))
            bw=(np.max(np.asarray(section.convert('RGB')),axis=2)<169).astype(np.uint8)
            _,ids,stats,_=cv2.connectedComponentsWithStats(bw)
            for r,(x,y,w,h,area) in enumerate(stats[1:],1):
                if not .21*L<h<.6*L or not .49*h<w<1.45*h:continue
                center=np.array([left+x+w*.5,top+y+h*.5])
                if np.linalg.norm(center-c)>.11*L:continue
                stamp=ids[y:y+h,x:x+w]==r
                rails=stamp.mean(axis=0)
                if min(max(rails[:w//3]),max(rails[-w//3:]))<.71:continue
                bars=stamp[:,w//3:2*w//3].mean(axis=1)
                uprights=np.count_nonzero(np.diff(np.r_[False,rails>.83,False].astype(int))==1)
                if uprights in (3,4):
                    across=stamp.mean(axis=1)
                    if across[h//3:2*h//3].max()<.91 or max(across[0],across[-1])>.67:continue
                else:
                    if bars[:h//5].max()>.12 or bars[-h//5:].max()>.12:continue
                    if np.count_nonzero(np.diff((bars>.77).astype(int))==1)!=2:continue
                for v in (i,j):nodes[v]=('H',*nodes[v][1:])
                e.review='有两个氢字母相叠，请核对楔键方向。'
                break


def split_colored_crossings(im,res):
    """Trace overlaid links by their distinct atom-end colours."""
    nodes,b,L=res
    if not b or len(nodes)<22 or L<25:return res
    p=np.array([v[1:]for v in nodes])
    L=float(np.median([np.linalg.norm(p[i]-p[j])for i,j,o in b]))
    adj=[{}for _ in nodes]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    avoid={i for key in b.stereo for i in key}
    remove=set();added=[];half=[];rgb=None
    def rail(i,j,order):
        nonlocal rgb
        d=p[j]-p[i];length=np.linalg.norm(d)
        if not .95*L<length<2.16*L:return False
        if rgb is None:rgb=np.asarray(im.convert('RGB'))
        r=.055 if order==1 else .115
        normal=np.array([-d[1],d[0]])*L/length
        label=nodes[j][0]
        stop=.94 if label=='C' else 1-.23*L/length
        xy=p[i]+np.linspace(.065,stop,61)[:,None,None]*d+np.linspace(-r,r,27)[:,None]*normal
        pixels=cv2.remap(rgb,xy.astype('float32'),None,cv2.INTER_LINEAR)
        if (pixels.min(axis=(1,2))<167).mean()<.941:return False
        if label in ('O','N'):
            ch=0 if label=='O'else 2
            if ((pixels[-17:,:,ch]>170)&(pixels[-17:,:,1]<150)).any(axis=1).mean()<.82:return False
            if (pixels[:17].max(axis=2)<146).any(axis=1).mean()<.88:return False
        return True
    for i,near in enumerate(adj):
        if nodes[i][0]!='C' or i in avoid or len(near)not in (3,4):continue
        labels=[j for j in near if nodes[j][0]in ('O','N')]
        if len(labels)!=len(near)-2:continue
        group=[j for j in near if nodes[j][0]=='C']
        if len(group)!=2:continue
        vec=p[list(near)]-p[i];dist=np.linalg.norm(vec,axis=1)
        if min(dist)<.25*L or max(dist)>.99*L:continue
        links=[]
        for j in labels:
            ab=p[j]-p[i]
            match=[k for k in group if (p[k]-p[i])@ab<-.988*np.linalg.norm(p[k]-p[i])*np.linalg.norm(ab)
                   and near[k]==near[j] and j not in adj[k] and rail(k,j,near[j])]
            if len(match)!=1:break
            links.append((match[0],j,near[j]))
        if len(links)!=len(labels):continue
        if len(near)==4 and links[0][0]!=links[1][0]:
            remove.add(i);added.extend(links)
        elif len(near)==3:
            half.append((i,links[0],sum(group)-links[0][0]))
    # Two oxygen bonds from one carbonyl cross the same black stroke.
    for k,(i,a,j)in enumerate(half):
        for m,c,h in half[k+1:]:
            if a[0]!=c[0] or {a[2],c[2]}!={1,2} or i in remove or m in remove:continue
            if nodes[a[1]][0]!='O' or nodes[c[1]][0]!='O' or h==j or h in adj[j]:continue
            v=p[h]-p[j];dist=np.linalg.norm(v)
            if not 1.13*L<dist<2.13*L:continue
            disp=p[[i,m]]-p[j];along=disp@v/dist**2
            if not .16<along[0]<along[1]<.84 or max(abs(disp@[-v[1],v[0]]))/dist>.063*L:continue
            if not rail(j,h,1):continue
            remove.update((i,m));added.extend([a,c,(j,h,1)])
    if not remove or any(i in remove or j in remove for i,j,_ in added):return res
    idx={a:t for t,a in enumerate(j for j in range(len(nodes))if j not in remove)}
    e=Bonds([(idx[i],idx[j],o)for i,j,o in list(b)+added if i in idx and j in idx],
            {(idx[i],idx[j]):(idx[n],q) for (i,j),(n,q)in b.stereo.items()})
    e.drawn={(idx[i],idx[j])for i,j in b.drawn if i in idx and j in idx}
    e.props={idx[k]:q for k,q in getattr(b,'props',{}).items()if k in idx}
    e.review='两条不同颜色的键线重叠，请核对交叉处。'
    proposed=[nodes[i]for i in idx],e,L
    if Chem.MolFromMolBlock(block(*proposed)) is not None:return proposed
    return res


def close_conjugated_loop(im,result):
    """Look for a missed pair of rails closing an alternating six-membered ring."""
    nodes,b,L=result
    if not b or len(nodes)<9 or L<15:return
    adj=[{}for _ in nodes]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    ends=[i for i,(s,*_)in enumerate(nodes)if s=='C' and list(adj[i].values())==[1]]
    if len(ends)<2:return
    p=np.array([row[1:]for row in nodes])
    ink=None
    def raster(i,j,L):
        nonlocal ink
        if ink is None:ink=255-_min_channel(im)
        d=p[j]-p[i];v=np.array([-d[1],d[0]])*L/np.linalg.norm(d)
        coords=(p[i]+np.linspace(.08,.92,57)[:,None,None]*d+
            np.linspace(-.22,.22,45)[:,None]*v)
        return cv2.remap(ink,coords.astype('float32'),None,cv2.INTER_LINEAR)
    for i in ends:
        paths=[[i]]
        for order in (1,2,1,2,1):
            paths=[q+[k] for q in paths for k,o in adj[q[-1]].items()
                   if o==order and nodes[k][0]=='C' and k not in q]
        for q in paths:
            j=q[-1]
            if j<=i or j not in ends:continue
            coords=p[q];center=coords.mean(axis=0)
            diameter=np.linalg.norm(coords-center,axis=1)
            L=np.median(diameter)
            if L<13 or diameter.min()<.85*L or diameter.max()>1.13*L:continue
            steps=np.linalg.norm(np.roll(coords,1,axis=0)-coords,axis=1)
            if steps.min()<.81*L or steps.max()>1.18*L:continue
            stroke=raster(i,j,L)
            if np.min(stroke[:,17:28].max(axis=1))<80:continue
            profile=np.median(stroke[7:-7],axis=0)
            ix=np.flatnonzero((profile[1:-1]>profile[:-2])&(profile[1:-1]>=profile[2:]))+1
            ix=ix[profile[ix]>86]
            if len(ix)!=2 or not 9<=ix[1]-ix[0]<=21:continue
            if min(profile[ix[0]:ix[1]])>.35*min(profile[ix]):continue
            add=[(i,j,2)]
            # A separate radial bond may pass through a different nearby ring.
            for a in (i,j):
                options=[]
                d=p-p[a];distance=np.linalg.norm(d,axis=1)
                unit=(p[a]-center)/np.linalg.norm(p[a]-center)
                for k in np.flatnonzero((distance>.85*L)&(distance<1.83*L)&(d@unit>.866*distance)):
                    k=int(k)
                    if nodes[k][0]!='C' or sorted(adj[k].values())!=[1,2]:continue
                    v=d[k]/distance[k];along=d@v
                    if np.any((along>.12*L)&(along<distance[k]-.12*L)&(abs(d@[-v[1],v[0]])<.17*L)):continue
                    mark=raster(a,k,L)
                    if (mark[:,17:28].max(axis=1)>82).all() and np.median((mark>68).sum(axis=1))<9:
                        options.append(k)
                if len(options)==1:add.append((a,options[0],1))
            b.extend(add)
            if Chem.MolFromMolBlock(block(*result)) is None:del b[-len(add):]
            else:
                b.review='检测到交叉键线遮挡的环内双键，请核对环和取代基。'
                return


_SEQUENCE_TAGS = (
    ('NHOH','HOHN','NO'),('CONHOH','HOHNOC','C(=O)NO'),
    ('CH2SH','HSCH2','CS'),('CH2CO2H','HO2CCH2','CC(=O)O'),
    ('OCONHMe','MeHNOCO','OC(=O)NC'),('COSH','HSOC','C(=O)S'),
    ('CH2CH2CH2CH3','CH3CH2CH2CH2','CCCC'),
    ('CH2CH2CH3','CH3CH2CH2','CCC'),('CH2CH2OH','HOCH2CH2','CCO'),
    ('NHSO2Ph','PhSO2HN','NS(=O)(=O)c1ccccc1'),
    ('CON(CH3)2','(CH3)2NOC','C(=O)N(C)C'),('CONMe2','Me2NOC','C(=O)N(C)C'),
    ('C(CH3)3','(CH3)3C','C(C)(C)C'),('ONO2','O2NO','O[N+](=O)[O-]'),
    ('OCOC6H5','C6H5COO','OC(=O)c1ccccc1'),
    ('CD3','D3C','C([2H])([2H])[2H]'),('OCD3','D3CO','OC([2H])([2H])[2H]'),
    ('NHCOCH3','CH3CONH','NC(C)=O'),('NHCOMe','MeCONH','NC(C)=O'),
    ('CH2NH2','H2NCH2','CN'),('CH2COOH','HOOCCH2','CC(O)=O'),
    ('CH2OCH3','CH3OCH2','COC'),('CH2OAc','AcOCH2','COC(=O)C'),
    ('COOCH2CH3','CH3CH2OOC','C(=O)OCC'),('COCH2Cl','ClCH2OC','C(=O)CCl'),
    ('NHBn','BnHN','NCc1ccccc1'),('NHCOPh','PhCOHN','NC(=O)c1ccccc1'),
    ('CPh3','Ph3C','C(c1ccccc1)(c1ccccc1)c1ccccc1'),
    ('Si(CH3)3','(CH3)3Si','[Si](C)(C)C'),('OSiMe3','Me3SiO','O[Si](C)(C)C'))
for _front,_back,_motif in _SEQUENCE_TAGS:
    _EXTRA_GROUPS[_front]=_EXTRA_GROUPS[_back]=_motif
    _REVERSED.add(_back)

@lru_cache(1)
def local_reader():
    from pathlib import Path
    file=Path(__file__).with_name('ocsr_sequence.onnx')
    if not file.is_file():return None
    data=np.frombuffer(file.read_bytes(),np.uint8)
    if hasattr(cv2.dnn,'ENGINE_CLASSIC'):return cv2.dnn.readNetFromONNX(data,cv2.dnn.ENGINE_CLASSIC)
    return cv2.dnn.readNetFromONNX(data)

def transcribe(ink,boxes,net):
    """Greedy CTC on narrow glyph strips, checked at three independent alignments."""
    letters=' ()*+-0123456789=ABCDEFHIKLMNOPRSTUXYZabcefghilmnoprstuz'
    readings=[]
    for start in range(0,len(boxes),32):
        crops=boxes[start:start+32]
        mat=np.zeros((len(crops)*3,1,24,128),np.float32)
        for i,(x,y,w,h)in enumerate(crops):
            patch=ink[y:y+h,x:x+w]
            for j,z in enumerate((18,20,22)):
                width=min(122,max(4,round(z*w/h)))
                top=(24-z)//2;left=(128-width)//2+j-1
                arr=cv2.resize(patch,(width,z),interpolation=cv2.INTER_AREA if h>z else cv2.INTER_LINEAR)
                mat[i*3+j,0,top:top+z,left:left+width]=arr/max(float(arr.max()),1.)
        net.setInput(mat)
        logits=net.forward()[:,:,0]
        if logits.shape[1]!=len(letters):return []
        prob=np.exp(logits-logits.max(axis=1,keepdims=True))
        prob/=prob.sum(axis=1,keepdims=True)
        texts=[]
        for p in prob:
            idx=p.argmax(axis=0);word='';score=[]
            for n,k in enumerate(idx):
                if not k:continue
                if n and k==idx[n-1]:
                    score[-1]=max(score[-1],float(p[k,n]))
                else:word+=letters[k];score.append(float(p[k,n]))
            texts.append((word,sum(score)/max(1,len(score)),min(score,default=0.)))
        for i,box in enumerate(crops):readings.append((box,texts[i*3:i*3+3]))
    return readings

def extra_readings(ink,cap,boxes,proposals):
    eligible=[q for q in boxes if q[2]>1.58*cap and q[2]>1.48*q[3]]
    if not eligible or len(eligible)>126:return []
    net=local_reader()
    if net is None:return []
    previous={box:(t,s)for t,s,box in proposals}
    found=[]
    for box,out in transcribe(ink,eligible,net):
        inline=[t.strip('+-') for t,p,q in out if p>.85 and t.strip('+-') in _LINKS]
        if inline and inline.count(inline[0])>=2 and exits_on_both_sides(ink,box,cap):
            found.append((inline[0],1.,box))
            continue
        for tag in sorted(set(t for t,_,_in in out)):
            if tag in ('CH2CH2CH2','CH2CH2CH2CH2'):
                x,y,w,h=box
                n=round(cap*1.05)
                left=ink[y:y+h,max(0,x-n):x]
                right=ink[y:y+h,x+w:x+w+n]
                l=left.size and left.max()>66
                r=right.size and right.max()>66
                if sum(t==tag and p>.91 for t,p,q in out)>=2 and bool(l)!=bool(r):
                    alkyl=(tag[:-1]+'3') if l else 'CH3'+tag[3:]
                    found.append((alkyl,1.,box))
                continue
            if len(tag)<3 or formula_info(tag)is None:continue
            novel=tag not in _GROUPS and tag not in _EXTRA_GROUPS and condensed_chain(tag)
            if novel and sum(t==tag and p>.89 and q>.55 for t,p,q in out)<3:continue
            prior,conf=previous.get(box,('',0.))
            agree=[(p,q)for t,p,q in out if t==tag and p>.72 and q>.40]
            if len(agree)<2 and (len(agree)<1 or prior!=tag or conf<.78):continue
            if prior!=tag and formula_info(prior) and conf>.965 and len(tag)<=len(prior):
                if tag in _FORMULAS or len(tag)<6 or sum(p>.83 for p,q in agree)<2:continue
            if len(agree)<3 and (len(tag)<=3 and tag!=prior or tag in ('COCH3','H5C6','C6H5')):continue
            found.append((tag,1. if len(tag)>=6 and sum(p>.83 for p,q in agree)>=2 else .9994,box))
    return found


def label_strips(ink,cap,rows):
    if not 3<cap<30 or len(rows)>260:return []
    marks=[r for r in rows if r[-1]*r[-2]>.22 and r[0]not in ('+','_')]
    if len(marks)<3:return []
    order=sorted(marks,key=lambda r:r[1])
    spans=set()
    for i,(s,x,y,*_)in enumerate(order):
        if s.isdigit():continue
        end=x;run=[]
        for r in order[i:]:
            t,a,b,w,h,q,p=r
            if a>end+1.76*cap:break
            if abs(y-b)>(.71 if t.isdigit()else .27)*cap:continue
            if run and a-end<.39*cap:continue
            run.append(r);end=a
        if len(run)<3 or not 1.66*cap<end-x<11.74*cap:continue
        # Retain a small parenthesis or terminal subscript. Test both
        # trimmed and extended ends when a neighbouring stroke touches it.
        for margin in (.06,.38):
            left=max(0,round(x-max(.37*cap,run[0][3]*.47)-margin*cap))
            right=round(end+max(.37*cap,run[-1][3]*.48)+(margin+.08)*cap)
            top=max(0,round(y-.64*cap));bottom=round(y+1.04*cap)
            v=ink[top:bottom,left:right]
            if not v.size:continue
            xx,yy,w,h=cv2.boundingRect((v>max(31,.25*v.max())).astype('uint8'))
            if h and w:spans.add((left+xx,top+yy,w,h))
    return sorted(spans)


def _missed_label_scale(im, nodes, L):
    """Look for small printed shapes currently interpreted as bare carbons."""
    if max(im.size) > 340 or not 9 <= L <= 37:
        return None
    if L <= 16:
        return 3.4
    carbons = np.array([row[1:] for row in nodes if row[0] == "C"])
    if not len(carbons):
        return None
    mask = (_min_channel(im) < 168).astype("uint8")
    _, _, boxes, centers = cv2.connectedComponentsWithStats(mask)
    for (_, _, w, h, area), center in zip(boxes[1:], centers[1:]):
        if not (0.17 * L < h < 0.54 * L and 0.36 * h < w < 1.34 * h
                and 0.2 * w * h < area < 0.91 * w * h):
            continue
        if np.linalg.norm(carbons - center, axis=1).min() < 0.19 * L:
            return 2.5
    return None


def _label_upgrade(old, new, scale):
    """Only accept new labels at existing sites, preserving the old skeleton."""
    nodes, edges, L = old
    pts, other, _ = new
    if len(pts) != len(nodes) or len(edges) != len(other):
        return False
    if any(getattr(b, "printed_groups", ()) or getattr(b, "printed_carbons", ()) for b in (edges, other)):
        return False
    xy = np.array([p[1:] for p in nodes])
    mapped = (np.array([p[1:] for p in pts]) + 0.5) / scale - 0.5
    dist = np.linalg.norm(mapped[:, None] - xy, axis=2)
    match = dist.argmin(axis=1)
    if len(set(match)) != len(nodes) or dist.min(axis=1).max() > 0.36 * L:
        return False
    if {tuple(sorted((match[i], match[j]))) for i, j, _ in other} != {tuple(sorted((i, j))) for i, j, _ in edges}:
        return False
    improved = False
    for k, i in enumerate(match):
        if pts[k][0] == nodes[i][0]:
            continue
        if nodes[i][0] != "C" or pts[k][0] not in ("O", "N", "S", "F", "Cl", "Br"):
            return False
        improved = True
    return improved


def verified_enlargement(im,candidates,chosen):
    """Use a second resolution only on ambiguous low-resolution structures."""
    if max(im.size)>750 or im.width*im.height>277000:return chosen
    label_scale = None
    if chosen:
        _,st,(nodes,e,L)=chosen
        if L>37 or st[-1]>62:return chosen
        if st[1]>1 and ('+' in st[0] or '*' in st[0]):return chosen
        questionable=st[1]>1 or st[2] or st[3] or e.review
        votes=sum(a[1][0]==st[0] for a in candidates)
        if not questionable and (votes>=3 or len(candidates)<3):
            if e.stereo or st[4] or "*" in st[0] or getattr(e, "props", {}):
                return chosen
            label_scale = _missed_label_scale(im, nodes, L)
            if not label_scale:
                return chosen
    from PIL import ImageFilter
    scale = label_scale or 1.65
    larger = im.resize(tuple(round(x * scale) for x in im.size), Image.Resampling.LANCZOS)
    if not label_scale:
        larger = larger.filter(ImageFilter.UnsharpMask(1.2,105,2))
    try:
        try:base=contour_graph(larger)
        except (ValueError,RuntimeError,cv2.error):base=None
        alt=alternate_graphs(larger,base)
        new=pick_candidate(alt)
    except (ValueError,RuntimeError,cv2.error):return chosen
    if new is None:return chosen
    method,stats,(pts,b,length)=new
    if stats[1:4]!=(1,0,0):return chosen
    supporters=sum(a[1][0]==stats[0]for a in alt)
    if supporters<min(3,len(alt)) or supporters<2:return chosen
    if chosen:
        if stats[0]==st[0] or stats[5]<st[5]:return chosen
        if stats[4]<st[4] and stats[5]==st[5]:return chosen
        if stats[6]<st[6] and st[1]==1 and stats[5]==st[5]:return chosen
        if st[1]>1 and stats[6]<st[6]*.79:return chosen
        if not questionable and votes>1 and supporters<3:return chosen
    if label_scale:
        ratio = np.array(larger.size) / im.size
        if b.stereo or stats[4] or not _label_upgrade(chosen[2], new[2], ratio):
            return chosen
    fx=im.width/larger.width;fy=im.height/larger.height
    nd=[(s,(x+.5)*fx-.5,(y+.5)*fy-.5)for s,x,y in pts]
    b.review='小图放大后得到不同的结构，请核对缩写、键级和独立片段。'
    return 'enlarged',stats,(nd,b,length*.5*(fx+fy))


def alternative_caption(ink,cc,st,h):
    """Ignore a detached ', or' between alternatives, never a bonded O."""
    if len(st)<62 or h<8:return set()
    source=cc
    if h<14 and ink.size<480000:
        _,cc,st,_=cv2.connectedComponentsWithStats((ink>70).astype('uint8'))
    x,y,w,v,a=st.T
    out=set()
    for i in np.flatnonzero((v>.42*h)&(v<.86*h)&(w>.61*v)&(w<1.22*v)):
        if a[i]<12 or a[i]>.78*v[i]*w[i]:continue
        nxt=np.flatnonzero((x>=x[i]+w[i])&(x<x[i]+w[i]+.29*h)&(abs(y-y[i])<.14*h)
                          &(abs(v-v[i])<.16*h)&(w>.32*v[i])&(w<.82*v[i]))
        comma=np.flatnonzero((w<.39*h)&(v<.38*h)&(a>2)&(abs(y-y[i]-v[i])<.31*h)
                            &(x<x[i]-.70*h)&(x>x[i]-1.86*h))
        if len(nxt)!=1 or len(comma)!=1:continue
        j=nxt[0];k=comma[0]
        glyph=(ink[y[i]:y[i]+v[i],x[i]:x[i]+w[i]]>41).astype(np.uint8)
        if len(cv2.findContours(glyph,cv2.RETR_LIST,cv2.CHAIN_APPROX_SIMPLE)[0])!=2:continue
        patch=(cc[y[j]:y[j]+v[j],x[j]:x[j]+w[j]]==j)
        if patch[:,:max(1,w[j]//2)].mean()<.48 or patch[v[j]//2:,-1].mean()>.4:continue
        m=round(.47*h)
        near=np.unique(cc[max(0,y[i]-m):y[i]+v[i]+m,max(0,x[k]-m):x[j]+w[j]+m])
        if set(near)-{0,i,j,k}:continue
        for z in (i,j,k):
            out.update(np.unique(source[cc==z]))
    out.discard(0)
    return out


def cage_projection(im,res):
    """Verify a bridged chair projection against the complete set of ink strokes."""
    nodes,b,L=res
    if not 10<=len(nodes)<=210 or L<11:return res
    carbon=[i for i,(s,*_)in enumerate(nodes)if s=='C']
    if len(carbon)<9:return res
    adjacent=[set() for _ in nodes]
    pairs=set()
    for i,j,o in b:
        if nodes[i][0]==nodes[j][0]=='C':
            adjacent[i].add(j);adjacent[j].add(i)
            if o==1:pairs.add((i,j));pairs.add((j,i))
    if len(pairs)<14:return res
    # Fit the outer hexagon in either orientation from an existing segment.
    z=np.asarray([complex(x,y) for _,x,y in nodes])
    frame=np.array([-1j,.866-.5j,.866+.5j,1j,-.866+.5j,-.866-.5j,
                    -.49-.24j,-.49+1.31j,-1.38+1.75j,.28+1.75j])
    edges=[(0,1),(1,2),(2,3),(3,4),(4,5),(5,0),
           (0,6),(6,7),(7,8),(7,9),(4,8),(2,9)]
    starts=[(a,c)for a,c in pairs if len(adjacent[a])>=2 and len(adjacent[c])>=2
            and .65*L<abs(z[a]-z[c])<1.35*L]
    if not starts:return res
    carbon=np.asarray(carbon)
    points=z[carbon]
    ink=None
    scores=[]
    for f in (frame,frame.conj()):
        for base in range(0,len(starts),32):
            src,dst=np.asarray(starts[base:base+32]).T
            delta=(z[dst]-z[src])/(f[1]-f[0])
            predicted=z[src,None]+delta[:,None]*(f-f[0])
            distances=np.abs(predicted[:,:,None]-points)
            for row in np.flatnonzero((distances.min(axis=2)<.27*abs(delta[:,None])).sum(axis=1)>=8):
                anchors=carbon[distances[row].argmin(axis=1)]
                scale=abs(delta[row])
                valid=distances[row].min(axis=1)<.27*scale
                if len(set(anchors[valid]))!=sum(valid):continue
                design=np.column_stack([f.real,f.imag,np.ones(10)])
                w=np.linalg.lstsq(design[valid],z[anchors[valid]],rcond=None)[0]
                p=design@w
                dist=np.abs(p[:,None]-points)
                idx=carbon[dist.argmin(axis=1)]
                valid=dist.min(axis=1)<.20*scale
                if sum(valid)<8 or len(set(idx[valid]))!=sum(valid):continue
                used=set(idx[valid])
                if any(np.min(abs(z[k]-p))<.24*scale for k in range(len(z)) if k not in used):continue
                mapping={i:int(j)for i,j in enumerate(idx) if valid[i]}
                live=[(i,j) for i,j in edges if i in mapping and j in mapping and
                      mapping[i] in adjacent[mapping[j]]]
                if len(live)<6:continue
                if len(live)==12 and all((mapping[i],mapping[j])in pairs for i,j in edges):continue
                # The visible vertices refine the affine fit. Every projected
                # bond, including the partly occluded bridge, must have ink.
                p[valid]=z[idx[valid]]
                if ink is None:ink=255-_min_channel(im)
                span=np.linspace(.08,.92,39)[:,None]
                offs=np.linspace(-.103,.103,19)
                u,v=np.array(edges).T
                dr=p[v]-p[u]
                grid=p[u,None,None]+dr[:,None,None]*span+1j*(dr/abs(dr))[:,None,None]*scale*offs
                xy=np.stack((grid.real,grid.imag),axis=-1).astype('float32')
                color=cv2.remap(ink,xy.reshape(-1,19,2),None,cv2.INTER_LINEAR).reshape(12,39,19)
                cutoff=max(25,np.percentile(color,93)*.33)
                support=np.mean(color.max(axis=2)>cutoff,axis=1)
                if min(support)<.63 or np.mean(support)<.942:continue
                if np.mean(np.median((color>cutoff).sum(axis=2),axis=1))>13:continue
                # Do not overwrite parallel rails, serious extra branches or wedges.
                peak=(np.diff((color>cutoff).astype(int),axis=2)>0).sum(axis=2)
                if any(np.mean(peak>1,axis=1)>.40):continue
                crossing=p[6]+.57*(p[7]-p[6])
                spur=[k for k in carbon if k not in used and abs(z[k]-crossing)<.28*scale
                      and adjacent[k] and adjacent[k]<=used]
                if len(spur)>1:continue
                erased=set(spur)
                if any((i in erased and j not in used)or(j in erased and i not in used)for i,j,o in b):continue
                if any(set(pair)&erased for pair in b.stereo):continue
                before={i:j for j,i in enumerate(n for n in range(len(nodes))if n not in erased)}
                final=[nodes[k]for k in before];mapped={}
                for k in range(10):
                    if k in mapping:mapped[k]=before[mapping[k]]
                    else:
                        mapped[k]=len(final);final.append(('C',float(p[k].real),float(p[k].imag)))
                target={tuple(sorted((mapped[i],mapped[j])))for i,j in edges}
                kept=[];pending=set(target)
                for i,j,o in b:
                    if i in erased or j in erased:continue
                    a,c=before[i],before[j]
                    if i in used and j in used:
                        k=tuple(sorted((a,c)))
                        if k not in target:continue
                        pending.discard(k);o=1
                    kept.append((a,c,o))
                stereo={(before[i],before[j]):(before[k],o)for (i,j),(k,o)in b.stereo.items()}
                if any(key not in {(i,j)for i,j,o in kept} for key in stereo):continue
                e=Bonds(kept+[(a,c,1)for a,c in sorted(pending)],stereo)
                e.drawn={(before[i],before[j])for i,j in b.drawn if i in before and j in before and not {i,j}<=used}
                e.props={before[i]:q for i,q in getattr(b,'props',{}).items()if i in before}
                e.review='检测到相互遮挡的桥环键线，请对照原图检查连接和键级。'
                prop=final,e,L
                if Chem.MolFromMolBlock(block(*prop)) is not None:scores.append((np.mean(support),prop))
    return max(scores,key=lambda x:x[0])[1] if scores else res


_LINKS={
    'C2H4':('C','','C',''),'CH2CH2':('C','','C',''),
    'SO2NH':('S','S(=O)=O','N',''),'NHSO2':('N','','S','S(=O)=O'),
    'NHCO':('N','','C','C=O'),'CONH':('C','C=O','N',''),
    'COO':('C','C=O','O',''),'OOC':('O','','C','C=O'),
    'NHCH2':('N','','C',''),'CH2NH':('C','','N','')}

# Short linkers with two attachment points, in printed order.
for _head,_pair in (('COO',('C','C=O','O','')),('O',('O','')),
                   ('NH',('N','')),('CO',('C','C=O'))):
    for _count in (1,2,3):
        _tail=('C','')*_count
        _LINKS[_head+'CH2'*_count]=_pair+_tail
        if _head in ('O','NH'):
            _LINKS['CH2'*_count+_head]=_tail+_pair
for _size in (1,2,3):
    _LINKS['C'+'CH2'*_size+'O']=('C','')*(_size+1)+('O','')
_LINKS['CH2OCH2']=('C','','O','','C','')
_LINKS['CH2CH2CH2']=('C','','C','','C','')
def exits_on_both_sides(ink,box,cap):
    """Require a visible, outward, directed stroke past both word margins."""
    x,y,w,h=box
    if w<1.83*cap or h<.66*cap:return False
    for direction in (-1,1):
        origin=x+.4*cap if direction<0 else x+w-.4*cap
        xx=direction*np.linspace(.67,1.50,16)*cap
        points=np.stack(np.broadcast_arrays(origin+xx,y+.5*cap+
                  np.linspace(-.94,.94,27)[:,None]*xx),axis=-1).astype('float32')
        scan=cv2.remap(ink,points,None,cv2.INTER_LINEAR)
        if ((scan>42).mean(axis=1)).max()>=.74:continue
        theta=np.deg2rad(np.r_[-68:-39:2,40:69:2])
        rad=np.linspace(.82,1.98,18)*cap
        xx=origin+direction*np.cos(theta)[:,None]*rad
        yy=y+.5*cap+np.sin(theta)[:,None]*rad
        pts=np.stack([xx,yy],axis=-1).astype('float32')
        if ((cv2.remap(ink,pts,None,cv2.INTER_LINEAR)>47).mean(axis=1)).max()<.88:return False
    return True

def link_anchors(terms,coords,edges,weights,stereo):
    index={j:i for i,j in enumerate(sorted(read_words(terms)))}
    for chain in getattr(terms[-1],'joins',[]):
        ids=[index[a]for a in chain]
        start,end=ids[0],ids[-1]
        anchors=set(ids)
        outside=[pair for pair in edges if len(anchors.intersection(pair))==1]
        # An initial printed C may carry an explicit vertical carbonyl.
        if len(outside)==3 and terms[-1].words[chain[0]]==('C',''):
            oxygen={index[q] for q,(ch,_) in read_words(terms).items()if ch=='O'}
            carbonyl=[k for k in outside if start in k and edges[k]==2 and sum(k)-start in oxygen]
            if len(carbonyl)==1:outside.remove(carbonyl[0])
        first=[k for k in outside if start in k]
        last=[k for k in outside if end in k]
        if not len(first)==len(last)==1 or len(outside)!=2:continue
        a=sum(first[0])-start;b=sum(last[0])-end
        if not coords[a][0]<coords[start][0]<coords[end][0]<coords[b][0]:continue
        for k in list(edges):
            if anchors.issuperset(k):
                edges.pop(k);weights.pop(k,None);stereo.pop(k,None)
        for i,j in zip(ids,ids[1:]):
            pair=min(i,j),max(i,j)
            edges[pair]=1;weights[pair]=.96


def check_wave_ends(im,res):
    """A transverse periodic stroke cannot supply a second parallel rail."""
    nodes,b,L=res
    if L<8 or L>66 or len(nodes)>84:return
    adj=[{}for _ in nodes]
    for k,(i,j,o)in enumerate(b):adj[i][j]=adj[j][i]=k
    p=np.array([n[1:]for n in nodes]);ink=None
    for i,(sym,*_)in enumerate(nodes):
        if sym!='C' or len(adj[i])!=3:continue
        ends=[j for j in adj[i]if nodes[j][0]=='C' and len(adj[j])==1]
        if len(ends)!=2:continue
        j,k=ends
        ids=[adj[i][j],adj[i][k]]
        if any(b[t][:2] in b.stereo or b[t][2]>2 for t in ids):continue
        u=p[j]-p[i];v=p[k]-p[i]
        a=np.linalg.norm(u);c=np.linalg.norm(v)
        if u@v>-.93*a*c or not .70*c<a<1.42*c:continue
        if min(a,c)<.63*L or max(a,c)>1.35*L:continue
        if ink is None:ink=255-_min_channel(im)
        vector=p[k]-p[j];normal=vector[::-1]*[-1.,1.]/np.linalg.norm(vector)
        off=np.linspace(-.20,.20,29)
        t=np.linspace(.02,.98,85)
        xy=p[j]+t[:,None,None]*vector+off[:,None]*normal*L
        pixels=cv2.remap(ink,xy.astype('float32'),None,cv2.INTER_LINEAR)
        if (pixels.max(axis=1)>39).mean()<.95:continue
        center=(pixels@off)/np.maximum(pixels.sum(axis=1),1)
        periodic=True
        for r in (center[2:35],center[50:83]):
            t0=np.arange(len(r))
            residual=r-np.polyval(np.polyfit(t0,r,1),t0)
            vals=residual[abs(residual)>.008]
            if not (.009<residual.std()<.10 and 3<=np.sum(vals[1:]*vals[:-1]<0)<=12):
                periodic=False
        if not periodic:continue
        for t in ids:
            a,c,_=b[t];b[t]=(a,c,1)
            b.drawn.discard((a,c));b.drawn.discard((c,a))
        b.review='检测到横穿支链的波浪线，可能是连接点标记，请核对末端和键级。'


def distinguish_terminal_hash(im,res):
    """A row of tiny hatch marks can resemble an S when heavily downsampled."""
    nodes,b,L=res
    if not 8<L<34 or not b.stereo:return
    adj=[[]for _ in nodes]
    for i,j,o in b:adj[i].append(j);adj[j].append(i)
    for edge,(i,s)in list(b.stereo.items()):
        if s!=6 or nodes[i][0]!='C' or len(adj[i])!=4:continue
        j=sum(edge)-i
        if nodes[j][0]not in ('S','I','P') or len(adj[j])!=1:continue
        if j in getattr(b,'props',{}):continue
        solid=[sum(t)-i for t,w in b.stereo.items() if w==(i,1)]
        if len(solid)!=1 or nodes[solid[0]][0]!='C' or len(adj[solid[0]])!=1:continue
        pt=np.asarray(nodes[i][1:]);v=np.asarray(nodes[j][1:])-pt
        u=np.asarray(nodes[solid[0]][1:])-pt
        l=np.linalg.norm(v)
        if not .78*L<l<1.06*L or not .81<l/np.linalg.norm(u)<1.09:continue
        if not .21<u@v/(np.linalg.norm(u)*l)<.73:continue
        a=255-_min_channel(im)
        p=pt+np.linspace(.45,1.22,39)[:,None,None]*v+np.linspace(-.26,.26,39)[:,None]*v[::-1]*[-1.,1.]
        patch=cv2.remap(a,p.astype('float32'),None,cv2.INTER_LINEAR)
        if patch[:,0:10].max()>52 or patch[:,29:].max()>52:continue
        if (patch[:30].max(axis=1)>31).mean()<.93 or patch.max()>.77*a.max():continue
        nodes[j]=('C',*nodes[j][1:])
        b.review='两条相邻楔键的末端标记较小，请对照原图确认元素。'


@lru_cache(1)
def conjunction_patterns():
    from PIL import ImageFont,ImageDraw
    patterns=[]
    for font in ('times.ttf','timesbd.ttf','arial.ttf','DejaVuSerif.ttf'):
        try:face=ImageFont.truetype(font,52)
        except OSError:continue
        tile=Image.new('L',(160,90))
        ImageDraw.Draw(tile).text((4,4),'and',font=face,fill=255)
        tile=tile.crop(tile.getbbox())
        pattern=cv2.resize(np.asarray(tile),(38,20),interpolation=cv2.INTER_AREA)
        patterns.append(cv2.GaussianBlur(pattern,(5,5),1.27))
    return patterns

def conjunction_ids(ink,cc,st,h):
    if len(st)<54 or h<7 or ink.size>1100000:return set()
    _,blocks,boxes,_=cv2.connectedComponentsWithStats(cv2.dilate(
        (ink>68).astype(np.uint8),np.ones((1,3),np.uint8)))
    erase=set()
    for i,(x,y,w,v,n)in enumerate(boxes[1:],1):
        if not .65*h<v<1.32*h or not 1.53*v<w-2<2.87*v:continue
        # Two lowercase letters, then the taller ascender of 'd'.
        region=ink[y:y+v,x+1:x+w-1]
        if region[:max(1,int(.18*v)),:int(.61*w)].max()>65:continue
        if region[:max(1,int(.18*v)),int(.61*w):].max()<86:continue
        margin=max(2,int(.36*h))
        top=max(0,y-margin);left=max(0,x-margin)
        if set(np.unique(blocks[top:y+v+margin,left:x+w+margin]))-{0,i}:continue
        norm=cv2.resize(region,(38,20),interpolation=cv2.INTER_LINEAR)
        best=max((cv2.matchTemplate(norm,p,cv2.TM_CCOEFF_NORMED)[0,0]for p in conjunction_patterns()),default=0.)
        if best<.52:continue
        erase.update(np.unique(cc[y:y+v,x:x+w]))
        u,b,a,c,t=st.T
        erase.update(np.flatnonzero((t>0)&(a<.36*h)&(c<.39*h)&(abs(b-y-v)<.30*h)&(u>x-h)&(u<x)))
    erase.discard(0)
    return erase


def linked_caption_rows(im,ink,cc,st,height,erase):
    """Extend a known paragraph to adjacent coloured, centre-aligned rows."""
    if len(erase)<8 or height<5 or ink.size>1700000:return
    rgb=np.array(im.convert('RGB'))
    colorful=np.ptp(rgb,axis=2)>37
    if colorful.sum()<65:return
    dim=(1,max(3,round(.67*height)))
    _,blocks,boxes,_=cv2.connectedComponentsWithStats(cv2.dilate((ink>67).astype('uint8'),np.ones(dim,np.uint8)))
    parts=[];known=[];short=[]
    for k,(x,y,w,h,n)in enumerate(boxes[1:],1):
        if w<1.05*height or not .50*height<h<1.63*height:continue
        sel=blocks[y:y+h,x:x+w]==k
        ids=set(np.unique(cc[y:y+h,x:x+w][sel]))-{0}
        if not ids:continue
        if w<3.62*height:
            # A clipped word at the edge of a paragraph may leave a few
            # lower-case letters behind. Never erase full-height labels.
            if h<.96*height and x+w>=ink.shape[1]-.93*height and colorful[y:y+h,x:x+w][sel].sum()>.14*w*h:
                short.append((x,y+h*.5,ids))
            continue
        if len(ids&erase)>=max(3,len(ids)*.67):known.append((x+w*.5,y+h*.5,w))
        count=np.sum(colorful[y:y+h,x:x+w][sel])
        if count>.06*w*h and len(ids)>=3:
            parts.append((x+w*.5,y+h*.5,w,ids))
    for u,v,w,ids in parts:
        if len(ids & erase) >= max(4,.60*len(ids)) and u+w*.50>ink.shape[1]-height:erase.update(ids)
        if any(.8*height<abs(v-b)<2.28*height and abs(u-a)<max(1.1*height,.24*z)
               and .41*z<w<1.86*z for a,b,z in known):erase.update(ids)
    for x,y,ids in short:
        if any(abs(y-v)<.32*height and -.31*height<x-(u+w*.5)<.96*height and (other&erase)
               for u,v,w,other in parts):erase.update(ids)


def conflicting_labels(im,res):
    """Repair only valence conflicts for which the strokes disambiguate the edges."""
    nodes,b,L=res
    if not 10<=len(nodes)<=368 or L>86:return None
    p=np.array([n[1:]for n in nodes])
    adj=[{}for _ in nodes]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    props=getattr(b,'props',{})
    ink=None;updates={};wedges={}
    def band(i,j,offset):
        nonlocal ink
        if ink is None:ink=255-_min_channel(im)
        v=p[j]-p[i]
        if not .61*L<np.linalg.norm(v)<1.51*L:return None
        norm=v[::-1]*[-1.,1.]
        xy=(p[i]+np.linspace(.15,.675,39)[:,None,None]*v+
            np.linspace(-offset,offset,37)[:,None]*norm)
        return cv2.remap(ink,xy.astype('float32'),None,cv2.INTER_LINEAR)
    for i,(sym,*_) in enumerate(nodes):
        if i in props or len(adj[i])!=2:continue
        a,c=list(adj[i])
        if nodes[a][0]!='C'or nodes[c][0]!='C':continue
        if sym in ('Cl','Br','F','I') and adj[i][a]==adj[i][c]==1:
            votes=[]
            for j in (a,c):
                stroke=band(j,i,.16)
                if stroke is None:break
                votes.append((np.mean(stroke.max(axis=1)>57),j))
            if len(votes)!=2:continue
            (low,j),(high,k)=sorted(votes)
            if low<.50 and high>.84 and len(adj[j])>=2:updates[frozenset((i,j))]=0
        if sym!='O' or sorted(adj[i].values())!=[1,2]:continue
        if adj[i][a]==1:a,c=c,a
        if len(adj[c])<2 or len(adj[a])<2:continue
        sample=band(a,i,.21)
        if sample is None:continue
        bars=sample.max(axis=1)>51
        dash=np.count_nonzero(bars[1:]&~bars[:-1])
        # A real carbonyl has continuous rails, not back-to-back transverse hatches.
        if not (.18<bars.mean()<.82 and dash>=2):continue
        key=frozenset((a,i));updates[key]=1
        width=(sample>49).sum(axis=1)
        if max(width[-15:])>max(8,max(width[:22])*1.18) and len(adj[a])>=3:
            wedges[key]=(a,6)
    if not updates:return None
    e=Bonds([],b.stereo.copy());e.props=props;e.drawn=b.drawn.copy()
    for i,j,o in b:
        key=frozenset((i,j))
        if key in updates:
            o=updates[key]
            e.stereo.pop((i,j),None);e.drawn.discard((i,j))
            if key in wedges:e.stereo[i,j]=wedges[key]
        if o:e.append((i,j,o))
    e.review='低分辨率标签附近有键线冲突，请核对元素和立体构型。'
    return nodes,e,L


def amide_at_h(im,result):
    """Check bonds ending at the H side of a horizontal NH label."""
    n,b,L=result
    if not 10<=len(n)<=400:return
    adj=[{}for _ in n]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    carbonyls=[k for k,(s,*_) in enumerate(n) if s=='C' and len(adj[k])==2 and sum(adj[k].values())==3
              and any(o==2 and n[d][0]=='O'for d,o in adj[k].items())]
    if not carbonyls:return
    p=np.asarray([a[1:]for a in n])
    amines=[k for k,(s,*_) in enumerate(n) if s=='N' and list(adj[k].values())==[1]]
    choices=[];features=None
    for i in carbonyls:
        for j in amines:
            d=p[j]-p[i];dist=np.linalg.norm(d)
            if j in adj[i] or not 1.05*L<dist<1.72*L:continue
            if abs(d[0])<.73*dist or (p[next(iter(adj[j]))]-p[j])@d<.14*L*dist:continue
            if max((p[k]-p[i])@d for k in adj[i])>.03*L*dist:continue
            if features is None:features=ink_labels(im)
            ink,x0,y0,h,rows=features
            if h<4:continue
            atoms=[np.array([x+x0,y+y0])for ch,x,y,w,z,q,c in rows if ch=='H'
                and q*c>.73 and abs(p[j,1]-y-y0)<.21*h and
                .54*h<(p[j,0]-x-x0)*np.sign(d[0])<1.28*h]
            if len(atoms)!=1:continue
            end=atoms[0]
            if any(ch.isdigit() and np.linalg.norm([x+x0-end[0],y+y0-end[1]])<.93*h
                   for ch,x,y,w,z,q,c in rows if q*c>.44):continue
            length=np.linalg.norm(p[i]-end)
            if not .59*L<length<1.24*L:continue
            v=.69*end+.31*p[j]-p[i]
            v/=np.linalg.norm(v)
            upto=(end-p[i])@v-.85*h
            if upto<.26*L:continue
            off=v[::-1]*[-1,1]
            xy=(p[i]-[x0,y0]+np.linspace(.10*L,upto,21)[:,None,None]*v
                +np.linspace(-.13,.13,21)[:,None]*off*L)
            sample=cv2.remap(ink,xy.astype('float32'),None,cv2.INTER_LINEAR)
            if np.min(sample.max(axis=1))<54 or np.median(sample[:,[0,-1]])>63:continue
            if np.any((np.linalg.norm(p-(p[i]+end)*.5,axis=1)<.28*L)):continue
            choices.append((i,j))
    for i,j in choices:
        if sum(i in t or j in t for t in choices)!=1:continue
        b.append((*sorted((i,j)),1))
        b.review='识别到 NH 标签氢字母一侧的酰胺键，请核对连接。'


def long_ring_wedge(im,res):
    """Inspect long single strokes between a tetrahedral atom and a ring."""
    nodes,b,L=res
    if L<12 or len(nodes)<15:return
    adj=[{}for _ in nodes]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    positions=np.array([a[1:]for a in nodes])
    wedged={i for i,_ in b.stereo.values()}
    ink=None
    for a,c,o in b:
        if o!=1 or nodes[a][0]!='C' or nodes[c][0]!='C':continue
        if (a,c) in b.stereo:continue
        i,j=(a,c) if 2 in adj[c].values() else (c,a)
        if len(adj[j])!=3 or 2 not in adj[j].values():continue
        if i in wedged or len(adj[i]) not in (3,4) or max(adj[i].values())!=1:continue
        d=positions[j]-positions[i];length=np.linalg.norm(d)
        if not 1.28*L<length<2.13*L:continue
        if ink is None:ink=255-_min_channel(im)
        v=d[::-1]*[-1,1]*L/length
        t=np.linspace(.15,.855,39);off=np.linspace(-.21,.21,43)
        strip=positions[i]+t[:,None,None]*d+off[:,None]*v
        vals=cv2.remap(ink,strip.astype('float32'),None,cv2.INTER_LINEAR)
        mass=vals.sum(axis=1)/max(vals.max(),1)
        if min(mass)<2.0 or mass[-9:].mean()<12.4 or mass[-9:].mean()<1.65*mass[:9].mean():continue
        if np.max(vals[:,[0,-1]])>58 or np.corrcoef(mass,t)[0,1]<.915:continue
        if np.max(abs(vals@off/np.maximum(vals.sum(axis=1),1)))>.08:continue
        b.stereo[a,c]=(i,1);wedged.add(i)
        b.review='识别到拉长的实楔键，请核对手性中心。'


def terminal_nitrile(im,result):
    """A separated outer rail can look like a branch ending beside the N."""
    nodes,e,L=result
    if not 10<L<100:return result
    near=[{}for _ in nodes]
    for k,(i,j,o)in enumerate(e):near[i][j]=near[j][i]=k
    drop=set()
    ink=None
    props=getattr(e,'props',{})
    for i,(s,x,y) in enumerate(nodes):
        if s!='N' or len(near[i])!=1 or i in props:continue
        j,k=next(iter(near[i].items()))
        if nodes[j][0]!='C' or len(near[j]) not in (2,3) or e[k][-1]==3:continue
        if any(e[z][:2] in e.stereo for z in near[j].values()):continue
        p=np.array(nodes[j][1:])
        d=np.array((x,y))-p
        length=np.linalg.norm(d)
        if not .71*L<length<1.52*L:continue
        spur=set();parent=set()
        for a,b in near[j].items():
            if a==i:continue
            v=np.array(nodes[a][1:])-p
            if len(near[a])==1 and nodes[a][0]=='C' and a not in props and np.linalg.norm(v-d)<.54*length:
                spur.add(a)
            elif e[b][2]==1 and .65*L<np.linalg.norm(v)<1.52*L:
                parent.add(a)
        if len(parent)!=1 or len(spur)+2!=len(near[j]):continue
        if ink is None:ink=255-_min_channel(im)
        off=np.linspace(-.285,.285,65)
        coords=p+np.linspace(.18,.59,21)[:,None,None]*d+off[:,None]*np.array((-d[1],d[0]))
        grid=cv2.remap(ink,coords.astype('float32'),None,cv2.INTER_CUBIC).astype(float)
        strip=np.convolve(grid.mean(axis=0),[.25,.5,.25],'same')
        peaks=np.flatnonzero((strip[1:-1]>strip[:-2])&(strip[1:-1]>=strip[2:]))+1
        peaks=peaks[strip[peaks]>max(35,.52*strip.max())]
        if len(peaks)!=3 or abs(off[peaks[1]])>.073:continue
        gaps=np.diff(off[peaks])
        if min(gaps)<.071 or max(gaps)>.222 or max(gaps)>1.48*min(gaps):continue
        if any(strip[u:v].min()>.61*min(strip[u],strip[v]) for u,v in zip(peaks,peaks[1:])):continue
        if np.mean((grid[:,peaks]>.40*strip[peaks]).all(axis=1))<.79:continue
        e[k]=(*e[k][:2],3)
        drop.update(spur)
    compact_nodes(nodes,e,drop)
    return result


def isolated_arc_marks(im):
    """Detect an open 'S' across a bond end, including rotated attachment marks."""
    if not 95<=max(im.size)<=1580:return im
    raw=np.asarray(im.convert('RGB'))
    dark=(raw.min(axis=2)<211).astype('uint8')
    curves=cv2.findContours(dark,cv2.RETR_EXTERNAL,cv2.CHAIN_APPROX_SIMPLE)[0]
    remove=[]
    for contour in curves:
        if len(contour)<25:continue
        x,y,w,h=cv2.boundingRect(contour)
        if min(w,h)<18 or max(w,h)<36:continue
        # Two tapering tips on a single component.
        corners=cv2.approxPolyDP(contour,1.12 if max(im.size)<450 else 1.85,True).reshape(-1,2)
        if len(corners)<8:continue
        a=np.roll(corners,1,axis=0)-corners
        b=np.roll(corners,-1,axis=0)-corners
        n=np.linalg.norm(a,axis=1)*np.linalg.norm(b,axis=1)
        ids=np.flatnonzero((a*b).sum(axis=1)>.77*n)
        if len(ids)>88:continue
        points=corners[ids]
        dep=a[ids]+b[ids]
        dep=dep/np.maximum(np.linalg.norm(dep,axis=1)[:,None],1.)
        for t,p in enumerate(points):
            dr=points-p
            lens=np.linalg.norm(dr,axis=1)
            angle=dr@dep[t]/np.maximum(lens,1)
            good=(lens>15)&(lens<172)&(angle>.22)&(angle<.85)&(dep@dep[t]<-.84)
            for k in np.flatnonzero(good[:t]):
                d=dr[k];span=lens[k]
                v=d[::-1]*[-1.,1.]
                if dep[t]@v<0:v=-v
                # Open ends curve in opposite directions. Require a thin
                # continuous trace in both lobes, not an angular alkyl chain.
                axis=np.linspace(.025,.975,77)
                osc=np.sin(2*np.pi*axis)
                off=np.linspace(-.34,.34,79)
                xy=(p+axis[:,None,None]*d+off[:,None]*v).astype('float32')
                patch=cv2.remap(raw,xy,None,cv2.INTER_LINEAR,borderValue=(255,255,255)).min(axis=2)
                ix=((axis>.075)&(axis<.36))|((axis>.64)&(axis<.925))
                mask=(patch<211)&(off*osc[:,None]>0)
                if not mask[ix].any(axis=1).all():continue
                center=(mask[ix]@off)/mask[ix].sum(axis=1)
                amp=(osc[ix]@center)/(osc[ix]@osc[ix])
                if not .114<amp<.29 or np.std(center-amp*osc[ix])>.033:continue
                if not np.all(((patch<211)&(abs(off-amp*osc[:,None])<.043)).any(axis=1)):continue
                if (mask[ix].mean(axis=1)>max(.14,3.05/span)).mean()>.22:continue
                mid=p+d*.5;radius=.19*span
                # Exactly one outgoing stroke at the junction apart from
                # the two lobes. Reject a self-contained glyph or long wave.
                ang=np.linspace(0.,2*np.pi,144,endpoint=False)
                rays=np.column_stack((np.cos(ang),np.sin(ang)))
                pix=cv2.remap(raw,(mid+radius*rays[:,None,:]).astype('float32'),None,cv2.INTER_LINEAR,borderValue=(255,255,255)).min(axis=2).ravel()<211
                if (pix & ~np.roll(pix,1)).sum()!=3:continue
                tangent=d-2*np.pi*amp*v
                branch=rays[pix&(abs(rays@tangent)<.61*np.linalg.norm(tangent))]
                if not len(branch):continue
                direction=branch.mean(axis=0)
                if np.linalg.norm(direction)<.88:continue
                # Isolate the mark by cutting ONLY the exiting bond. Any
                # remaining strokes outside the S and stub disqualify it.
                start=np.maximum(np.floor(mid-.72*span).astype(int),0)
                end=np.ceil(mid+.72*span).astype(int)
                part=dark[start[1]:end[1],start[0]:end[0]].copy()
                local=mid-start
                cv2.circle(part,tuple(np.rint(local+.27*span*direction).astype(int)),
                           max(2,round(.088*span)),0,-1)
                _,cc=cv2.connectedComponents(part)
                sample=points[[t,k]]-start
                label=cc[sample[0,1],sample[0,0]]
                if not label or cc[sample[1,1],sample[1,0]]!=label:continue
                yy,xx=np.nonzero(cc==label)
                if min(xx.min(),yy.min())==0 or xx.max()+1==cc.shape[1] or yy.max()+1==cc.shape[0]:continue
                pos=(np.column_stack([xx,yy])-local)/span
                axis=pos@d/span+.5
                trace=amp*np.sin(2*np.pi*np.clip(axis,0.,1.))
                allowed=(abs(pos@v/span-trace)<max(.073,1.92/span))&(axis>-.05)&(axis<1.05)
                stub=(abs(pos@np.array([-direction[1],direction[0]]))<max(.055,1.58/span)) & (pos@direction>=0.) & (pos@direction<.29)
                if np.any(~(allowed|stub)):continue


                remove.append((p,d,v,amp,direction))
    if not remove:return im
    pix=raw.copy()
    for p,d,v,a,u in remove:
        t=np.linspace(0,1,89)[:,None]
        points=np.rint(p+d*t+v*a*np.sin(t*2*np.pi)).astype(np.int32)
        span=np.linalg.norm(d);mid=p+d/2
        cv2.polylines(pix,[points],False,(255,255,255),max(4,round(.115*span)))
        end=mid+u*.14*span
        cv2.line(pix,tuple(mid.round().astype(int)),tuple(end.round().astype(int)),
                 (22,22,22),max(1,round(.022*span)),cv2.LINE_AA)
    return Image.fromarray(pix)


def compact_nodes(nodes,e,drop):
    """Remove spurious endpoints while retaining directed bonds and atom metadata."""
    if not drop:return
    mapping={i:j for j,i in enumerate(k for k in range(len(nodes))if k not in drop)}
    nodes[:]=[nodes[i] for i in mapping]
    e[:]=[(mapping[i],mapping[j],o)for i,j,o in e if i not in drop and j not in drop]
    e.stereo={(mapping[i],mapping[j]):(mapping[t],o)for (i,j),(t,o) in e.stereo.items()if i not in drop and j not in drop}
    e.drawn={(mapping[i],mapping[j])for i,j in e.drawn if i not in drop and j not in drop}
    e.props={mapping[i]:q for i,q in getattr(e,'props',{}).items()if i not in drop}


def dense_amide_links(im,res):
    """Trace outlying amide strokes in crowded, nonuniform macrocycle drawings."""
    nodes,b,L=res
    if not 66<=len(nodes)<=350 or not 12<L<90 or im.width*im.height>4500000:return
    adj=[{}for _ in nodes]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    pos=np.array([r[1:]for r in nodes])
    ink=None
    def support(i,j,end=.90):
        nonlocal ink
        if ink is None:ink=255-_min_channel(im)
        p=pos[i];d=pos[j]-p;normal=d[::-1]*[-1.,1.]/np.linalg.norm(d)
        pts=p+np.linspace(.10,end,57)[:,None,None]*d+np.linspace(-.062,.062,11)[:,None]*L*normal
        return (cv2.remap(ink,pts.astype('float32'),None,cv2.INTER_LINEAR).max(axis=1)>71).mean()
    def add(i,j):
        adj[i][j]=adj[j][i]=1
        b.append((min(i,j),max(i,j),1))
        b.review='大图中有异常长键或重叠的端点，请核对连接和立体构型。'
    def carbonyl(i):
        return nodes[i][0]=='C' and any(o==2 and nodes[j][0]=='O'for j,o in adj[i].items())
    drop=set()
    nitrogens=[k for k,a in enumerate(nodes) if a[0]=='N']
    if len(nitrogens)<5:return
    for i,(symbol,*_)in enumerate(nodes):
        if symbol!='C' or len(adj[i])!=1 or i in getattr(b,'props',{}):continue
        j=next(iter(adj[i]))
        if adj[i][j]!=1 or nodes[j][0]!='C' or (min(i,j),max(i,j))in b.stereo:continue
        u=pos[i]-pos[j]
        if not .63*L<np.linalg.norm(u)<1.59*L:continue
        hits=[]
        for k in nitrogens:
            gap=pos[k]-pos[i]
            if not .24*L<np.linalg.norm(gap)<.56*L or u@gap<.958*np.linalg.norm(u)*np.linalg.norm(gap):continue
            if k not in adj[j] and not (carbonyl(j) and 1<=len(adj[k])<=2 and sum(adj[k].values())==len(adj[k])):continue
            if support(j,i)>=.96:hits.append(k)
        if len(hits)==1:
            k=hits[0];drop.add(i)
            del adj[j][i];adj[i].clear()
            if k not in adj[j]:add(j,k)
            else:b.review='印刷标签和同方向的短键重叠，请核对端点。'
    for i in range(len(nodes)):
        if len(adj[i])!=1 or not carbonyl(i):continue
        j=next(iter(adj[i]))
        ray=pos[j]-pos[i]
        hits=[]
        for k,a in enumerate(nodes):
            if k in drop or a[0]not in ('C','N') or len(adj[k])!=1 or sum(adj[k].values())!=1:continue
            d=pos[k]-pos[i];length=np.linalg.norm(d)
            if not 1.46*L<length<3.44*L or d@ray>.18*length*np.linalg.norm(ray):continue
            t=(pos-pos[i])@d/length**2
            others=(t>.13)&(t<.83)&(np.linalg.norm(pos-pos[i]-t[:,None]*d,axis=1)<.22*L)
            if others.any():continue
            if support(i,k,1.-(.42 if a[0]=='N'else .14)*L/length)>.97:hits.append(k)
        if len(hits)!=2 or {nodes[k][0]for k in hits}!={'N','C'}:continue
        a,c=pos[hits]-pos[i]
        if a@c>-.14*np.linalg.norm(a)*np.linalg.norm(c):continue
        for k in hits:add(i,k)
    # A projected five-membered N ring may cross a carbonyl branch.
    for i,(s,*_)in enumerate(nodes):
        if s!='C' or len(adj[i])!=1:continue
        j=next(iter(adj[i]))
        if adj[i][j]!=1 or nodes[j][0]!='C' or len(adj[j])!=2:continue
        possible=set()
        for n in adj[j]:
            if nodes[n][0]!='N':continue
            for k in adj[n]:
                if k==j or nodes[k][0]!='C' or len(adj[k])<3:continue
                for v in adj[k]:
                    if nodes[v][0]!='C' or len(adj[v])!=2 or sum(adj[v].values())!=2:continue
                    if not 1.18*L<np.linalg.norm(pos[i]-pos[v])<2.07*L:continue
                    if support(i,v)<.97:continue
                    for u in adj[k]:
                        if not carbonyl(u):continue
                        axes=np.stack((pos[v]-pos[i],pos[k]-pos[u]),axis=1)
                        if abs(np.linalg.det(axes))<.49*L*L:continue
                        a,c=np.linalg.solve(axes,pos[k]-pos[i])
                        if .18<a<.82 and .18<c<.82:possible.add(v)
        if len(possible)==1:add(i,possible.pop())
    compact_nodes(nodes,b,drop)


def inspect_projected_strokes(im,res):
    """Verify duplicate broad wedge tips and stretched bonds in a large drawing."""
    pts,b,scale=res
    if not 65<=len(pts)<=600 or scale<18 or not b:return
    p=np.array([node[1:]for node in pts])
    adj=[{}for _ in pts]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    L=float(np.median([np.linalg.norm(p[i]-p[j])for i,j,o in b]))
    if L<18:return
    a=255-_min_channel(im)
    def stroke(i,j):
        d=p[j]-p[i];normal=d[::-1]*[-1,1]*L/np.linalg.norm(d)
        t=np.linspace(.17,.79,39)
        span=.30 if np.linalg.norm(d)>1.28*L else .212
        grid=p[i]+t[:,None,None]*d+np.linspace(-span,span,51)[:,None]*normal
        vals=cv2.remap(a,grid.astype('float32'),None,cv2.INTER_LINEAR)
        if (vals.max(axis=1)<149).any() or np.max(vals[:,[0,-1]])>75:return False
        width=vals.sum(axis=1)*span/(.212*255.)
        early=width[:8].mean();late=width[-8:].mean()
        if not 2.1<early<12 or not max(14,1.56*early)<late<35:return False
        peaks=vals>110
        if np.mean(np.count_nonzero(np.diff(peaks,axis=1),axis=1)==2)<.92:return False
        return np.corrcoef(width,t)[0,1]>.94
    drop=set()
    for i in range(len(pts)):
        ends=[j for j in adj[i]if pts[j][0]=='C' and b.stereo.get(tuple(sorted((i,j))))==(i,1)]
        if len(ends)!=2:continue
        j,k=sorted(ends,key=lambda v:len(adj[v]))
        if j in drop or k in drop or j in getattr(b,'props',{}):continue
        if np.linalg.norm(p[j]-p[k])>.225*L or k in adj[j]:continue
        if set(adj[j])&set(adj[k])!={i} or sum(adj[j].values())+sum(adj[k].values())>5:continue
        if any(j in pair and i not in pair for pair in b.stereo):continue
        if not (.57*L<np.linalg.norm(p[i]-p[j])<1.86*L):continue
        center=.5*(p[k]+p[j])
        old=p[k].copy();p[k]=center
        if not stroke(i,k):p[k]=old;continue
        pts[k]=('C',*map(float,center))
        for q,o in adj[j].items():
            adj[q].pop(j)
            if q!=i:
                b.append((min(k,q),max(k,q),o))
                adj[k][q]=adj[q][k]=o
        adj[j].clear();drop.add(j)
        b.review='投影中楔键宽端有重叠，请核对邻接原子。'
    live={i for i,q in b.stereo.values()}
    for u,v,o in b:
        if o!=1 or (u,v)in b.stereo or u in drop or v in drop:continue
        if pts[u][0]!=pts[v][0] or pts[u][0]!='C':continue
        if not 1.26*L<np.linalg.norm(p[u]-p[v])<2.81*L:continue
        for i,j in ((u,v),(v,u)):
            if i in live or len(adj[i]) not in (3,4) or max(adj[i].values())>1:continue
            if stroke(i,j):
                b.stereo[u,v]=(i,1);live.add(i)
                b.review='由连续变宽的笔画判定了较长的实楔键，请核对构型。'
                break
    compact_nodes(pts,b,drop)


def long_separate_strokes(im,res):
    """Match unassigned straight lines to two distinct nodes using both margins."""
    pts,e,L=res
    if not 64<=len(pts)<=620 or L<12 or not e or im.width*im.height>7000000:return
    p=np.array([a[1:]for a in pts])
    xy=p.round().astype('int32')
    adj=[{}for _ in pts]
    for i,j,o in e:adj[i][j]=adj[j][i]=o
    L=float(np.median([np.linalg.norm(p[i]-p[j])for i,j,o in e]))
    if L<15:return
    ink=255-_min_channel(im)
    free=(ink>95).astype('uint8')
    for i,j,o in e:
        cv2.line(free,tuple(xy[i]),tuple(xy[j]),0,round(.37*L))
    for i,(s,*_)in enumerate(pts):
        if s!='C':cv2.circle(free,tuple(xy[i]),round(.36*L),0,-1)
    count,cc,st,_=cv2.connectedComponentsWithStats(free)
    ids=np.flatnonzero(np.hypot(st[:,2],st[:,3])>1.01*L)
    if len(ids)>72:return
    for label in ids:
        if label==0:continue
        x,y,w,h,total=st[label]
        if max(w,h)>24*L or total>.11*max(w,h)*L:continue
        yy,xx=np.nonzero(cc[y:y+h,x:x+w]==label)
        pix=np.column_stack((xx+x,yy+y))
        center=pix.mean(axis=0)
        tangent=cv2.fitLine(pix.astype('float32'),cv2.DIST_L2,0,.02,.02).ravel()[:2]
        off=tangent[::-1]*[-1.,1.]
        if np.max(np.abs((pix-center)@off))>.050*L:continue
        z=(pix-center)@tangent/L
        axes=(p-center)@tangent/L
        error=np.abs((p-center)@off)/L
        hits=[]
        for sign in (1,-1):
            gap=sign*axes-max(sign*z)
            options=np.flatnonzero((gap>.09)&(gap<.61)&(error<.185))
            if len(options)!=1:break
            i=int(options[0])
            sym=pts[i][0]
            cap={'C':4,'N':3,'O':2,'S':2}.get(sym,0)
            if not adj[i] or sum(adj[i].values())>=cap:break
            if sym=='C' and (error[i]>.162 or gap[i]>.49):break
            # The new ray must be clearly separate from all existing bonds.
            rays=p[list(adj[i])]-p[i]
            if np.any(rays@(-sign*tangent)>.71*np.linalg.norm(rays,axis=1)):break
            explicit=(sym=='C' and gap[i]>.218 and len(adj[i])==2 and
                      any(pts[t][0]=='O' and z==2 for t,z in adj[i].items()))
            if explicit:
                # A written carbonyl carbon can interrupt an otherwise
                # continuous macrocycle. Verify the printed C independently.
                x0,y0=xy[i]
                x1=max(0,round(x0-1.8*L));y1=max(0,round(y0-1.8*L))
                _,dx,dy,_,labels=ink_labels(im.crop((x1,y1,round(x0+1.8*L),round(y0+1.8*L))))
                explicit=any(ch=='C' and q*score>.58 and
                             np.hypot(x+dx+x1-x0,y+dy+y1-y0)<.14*L
                             for ch,x,y,_,_,q,score in labels)
            edge=(.43 if explicit else .105)if sym=='C'else .51
            lo=sign*axes[i]-edge
            sample=center+sign*np.linspace(.0,lo,max(63,int(lo*L)))[:,None,None]*tangent*L
            sample=sample+np.linspace(-.038,.038,9)[:,None]*off*L
            if (cv2.remap(ink,sample.astype('float32'),None,cv2.INTER_LINEAR).max(axis=1)<54).any():break
            hits.append(i)
        if len(hits)!=2:continue
        i,j=sorted(hits)
        if j in adj[i] or not 1.45*L<np.linalg.norm(p[i]-p[j])<24.5*L:continue
        if set(adj[i])&set(adj[j]):continue
        e.append((i,j,1));adj[i][j]=adj[j][i]=1
        e.review='识别到连续的长键，请核对两端原子。'
    if any(max(st[j,2:4])>3.55*L and min(st[j,2:4])<.16*L for j in ids if j):
        amide_return_path(im,res,ink,free)


def shaded_chairs(im,res):
    """Read perspective shading of chair-form six-membered rings.

    A bold front edge is not a wedge in isolation. Require two flanking
    tapers, a matching parallel back edge and a fitted chair projection.
    Flag these projected configurations for manual confirmation.
    """
    n,e,L=res
    if L<22 or len(n)>650 or len(n)<22:return
    p=np.array([a[1:]for a in n])
    adj=[set()for _ in n]
    for i,j,o in e:
        if o==1:adj[i].add(j);adj[j].add(i)
    ink=None
    frame=np.array([[0,0],[.50,.866],[1.466,.608],[2.432,.866],
                    [1.932,0],[.966,.258]])
    transform=np.column_stack((frame,np.ones(6)))
    for o,(s,*_)in enumerate(n):
        if s not in ('C','O') or len(adj[o])!=2:continue
        for f in adj[o]:
            d=next(v for v in adj[o]if v!=f)
            for a in adj[f]-{o}:
                for c in adj[d]-{o}:
                    for b in adj[a]&adj[c]:
                        ring=[a,b,c,d,o,f]
                        if len(set(ring))!=6 or any(n[v][0]!='C'for v in (a,b,c,d,f)):continue
                        if any(len(adj[v])!=3 for v in (a,b,d)):continue
                        if s=='C' and any(e.stereo.get(tuple(sorted((u,v))))!=(u,1)for u,v in ((a,b),(d,c))):continue
                        xy=p[ring]
                        fit=np.linalg.lstsq(transform,xy,rcond=None)[0]
                        sv=np.linalg.svd(fit[:2],compute_uv=False)
                        if not .66*L<min(sv)<=max(sv)<1.67*L or max(sv)>1.29*min(sv):continue
                        scale=sv.mean();P=transform@fit
                        if np.max(np.linalg.norm(P-xy,axis=1))>.115*scale:continue
                        if ink is None:ink=255-_min_channel(im)
                        def widths(i,j):
                            ray=P[j]-P[i]
                            ofs=np.linspace(-.225,.225,55)
                            side=ray[::-1]*[-1.,1.]*scale/np.linalg.norm(ray)
                            coords=P[i]+np.linspace(.21,.78,21)[:,None,None]*ray+ofs[:,None]*side
                            values=cv2.remap(ink,coords.astype('float32'),None,cv2.INTER_LINEAR)
                            return (values>110).sum(axis=1)*.45/54.
                        mid=widths(1,2);back=widths(5,0)
                        if not .104<np.median(mid)<.24 or min(mid)<.079 or not .015<np.median(back)<.56*np.median(mid):continue
                        left,right=widths(0,1),widths(3,2)
                        if any(np.median(z[-6:])<max(.093,1.28*np.median(z[:6]))for z in (left,right)):continue
                        pairs=[(a,b),(d,c),(b,c)]
                        wanted={tuple(sorted((u,v))):(u,1)for u,v in pairs}
                        if any(i in (a,d,b)and wanted.get(k)!=(i,tag)for k,(i,tag) in e.stereo.items()):continue
                        if any(k in e.stereo and e.stereo[k]!=tag for k,tag in wanted.items()):continue
                        if all(k in e.stereo for k in wanted):continue
                        e.stereo.update(wanted)
                        e.review='椅式六元环的立体构型依据加粗透视边推定，请逐一核对。'


def adjacent_nh_ends(im,res):
    """Follow a short outgoing stroke to the N through the footprint of NH."""
    pts,b,L=res
    if len(pts)<12 or L<19:return
    adj=[{}for _ in pts]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    amines=[i for i,a in enumerate(pts)if a[0]=='N' and list(adj[i].values())==[1]]
    if not amines:return
    p=np.array([a[1:]for a in pts])
    drop=set();labels=None
    for i,(s,*_)in enumerate(pts):
        if s!='C' or i in getattr(b,'props',{})or list(adj[i].values())!=[1]:continue
        k=next(iter(adj[i]))
        if pts[k][0]!='C' or len(adj[k])<2 or tuple(sorted((i,k)))in b.stereo:continue
        v=p[i]-p[k];length=np.linalg.norm(v)
        if not .20*L<length<.63*L:continue
        u=v/length
        choices=[]
        for j in amines:
            delta=p[j]-p[k];d=np.linalg.norm(delta)
            if not .82*L<d<1.42*L or u@delta<.976*d or j in adj[k]:continue
            if len(adj[j])!=1 or abs(delta[0])<.68*d:continue
            if labels is None:
                vals,x,y,h,labels=ink_labels(im)
            hydrogens=[np.array([u0+x,v0+y])for t,u0,v0,_,_,q,c in labels
                       if t=='H' and q*c>.68 and abs(v0+y-p[j,1])<.26*h and
                       .62*h<(p[j,0]-u0-x)*np.sign(delta[0])<1.29*h]
            if len(hydrogens)!=1:continue
            H=hydrogens[0]
            if not .47*h<np.linalg.norm(H-p[i])<1.25*h:continue
            if any(t.isdigit()and np.linalg.norm([u0+x-H[0],v0+y-H[1]])<1.12*h
                   for t,u0,v0,_,_,q,c in labels if q*c>.33):continue
            ray=p[k]-[x,y]+np.linspace(.15,.88,23)[:,None,None]*v
            xy=ray+np.linspace(-.044,.044,9)[:,None]*L*u[::-1]*[-1,1]
            if cv2.remap(vals,xy.astype('float32'),None,cv2.INTER_LINEAR).max(axis=1).min()<91:continue
            choices.append(j)
        if len(choices)!=1:continue
        j=choices[0]
        b.append((min(k,j),max(k,j),1));adj[j][k]=adj[k][j]=1;drop.add(i)
        b.review='发现 NH 文字旁的短笔画，请核对相邻原子。'
    compact_nodes(pts,b,drop)


def split_ring_contacts(im,res):
    """Check for daylight between an alkyl tip and a nearby aromatic vertex."""
    n,e,L=res
    if L<23 or len(n)<16 or not e:return
    p=np.array([row[1:]for row in n])
    adj=[{}for _ in n]
    for a,b,o in e:adj[a][b]=adj[b][a]=o
    L=float(np.median([np.linalg.norm(p[i]-p[j])for i,j,o in e]))
    ink=None
    for k,(a,b,o)in enumerate(e):
        if o!=1 or (a,b)in e.stereo:continue
        i,j=(a,b)if 2 in adj[a].values()else (b,a)
        if len(adj[i])!=3 or sum(adj[i].values())!=4 or n[i][0]!='C':continue
        if (n[j][0],len(adj[j]))not in (('N',3),('C',4)):continue
        if max(adj[j].values())!=1:continue
        if any(len(adj[v])<2 for v in adj[i]if v!=j):continue
        d=p[j]-p[i];dist=np.linalg.norm(d)
        if not 1.075*L<dist<1.49*L:continue
        if ink is None:ink=255-_min_channel(im)
        axis=d/dist
        t=np.linspace(-.115,.72,110)
        xy=p[i]+L*(t[:,None,None]*axis+np.linspace(-.093,.093,21)[:,None]*axis[::-1]*[-1,1])
        coverage=cv2.remap(ink,xy.astype('float32'),None,cv2.INTER_LINEAR).max(axis=1)
        if max(coverage[:26])<151 or min(coverage[-23:])<126:continue
        edge=int(coverage[:26].argmax())
        empty=edge+np.flatnonzero(coverage[edge:]<32)
        if not len(empty) or min(empty)<2 or len(empty)<13 or max(empty)>71:continue
        if max(empty)-min(empty)+1!=len(empty):continue
        start=t[max(empty)+2]
        if not .68<dist/L-start<1.16:continue
        end=p[i]+start*L*axis
        e[k]=(j,len(n),1);n.append(('C',*map(float,end)))
        e.review='末端笔画与环顶点之间有明显空隙，已拆开，请核对。'


def duplicated_wedge_branches(im,res):
    """Suppress a second tracing of the same taper when it has no separate ink."""
    n,e,L=res
    if not e.stereo or len(n)<42 or L<22:return
    adj=[{}for _ in n]
    for i,j,o in e:adj[i][j]=adj[j][i]=o
    p=np.asarray([v[1:]for v in n])
    drop=set();ink=None
    for key,(i,sign)in e.stereo.items():
        j=sum(key)-i
        if sign!=1 or len(adj[j])<2 or n[j][0]!='C' or len(adj[i])!=4:continue
        d=p[j]-p[i];length=np.linalg.norm(d)
        if not .57*L<length<2.03*L:continue
        side=d[::-1]*[-1.,1.]/length
        for k,o in adj[i].items():
            if k==j or o!=1 or len(adj[k])!=1 or n[k][0]!='C' or k in getattr(e,'props',{}):continue
            if e.stereo.get(tuple(sorted((i,k))),(i,1))!=(i,1):continue
            v=p[k]-p[i]
            if not .80*length<np.linalg.norm(v)<1.50*length:continue
            if np.linalg.norm(p[k]-p[j])>.56*L or v@d<.966*length*np.linalg.norm(v):continue
            if ink is None:ink=255-_min_channel(im)
            t=np.linspace(.23,.68,29)
            pos=p[i]+t[:,None,None]*d+np.linspace(-.31,.31,71)[:,None]*side*L
            active=cv2.remap(ink,pos.astype('float32'),None,cv2.INTER_LINEAR)>115
            if np.mean(np.count_nonzero(np.diff(active,axis=1),axis=1)==2)<.96:continue
            w=active.sum(axis=1)
            if w[-6:].mean()<max(10.1,1.36*w[:6].mean()):continue
            if w.max()>30 or np.corrcoef(w,t)[0,1]<.82:continue
            drop.add(k)
            e.review='实楔键的外缘与邻键重叠，请核对宽端和支链。'
    compact_nodes(n,e,drop)


def amide_return_path(im,res,ink,free):
    """Long rectangular macrocycle closures sometimes have an isolated NH corner."""
    pts,e,L=res
    p=np.array([row[1:]for row in pts])
    adj=[{}for _ in pts]
    for i,j,o in e:adj[i][j]=adj[j][i]=o
    carbonyl={i for i,a in enumerate(pts)if a[0]=='C' and sum(adj[i].values())<=3 and
              any(v==2 and pts[k][0]=='O'for k,v in adj[i].items())}
    if not carbonyl:return
    _,x,y,h,labels=ink_labels(im)
    for name,u,v,w,z,q,c in labels:
        if name!='N' or q*c<.62:continue
        loc=np.array([u+x,v+y])
        gaps=p-loc
        lengths=np.linalg.norm(gaps,axis=1)
        if min(lengths)<.67*L:continue
        if not any(s=='H' and .61*h<np.hypot(u-a,v-b)<1.36*h and r*t>.54
                   for s,a,b,ww,hh,r,t in labels):continue
        if any(s.isdigit()and np.hypot(u-a,v-b)<1.9*h for s,a,b,*_ in labels):continue
        anchors=[]
        for j in np.flatnonzero((lengths>1.42*L)&(lengths<45*L)&(np.abs(gaps).min(axis=1)<.13*L)):
            j=int(j)
            if pts[j][0]!='C' or sum(adj[j].values())>3:continue
            dist=lengths[j];d=gaps[j]/dist;vside=d[::-1]*[-1.,1.]
            proj=gaps@d
            if np.any((proj>.26*L)&(proj<dist-.29*L)&(np.abs(gaps@vside)<.14*L)):continue
            coord=np.linspace(.44*L,dist-.13*L,max(23,int(dist)))
            xy=(loc+coord[:,None,None]*d+np.linspace(-.057,.057,13)[:,None]*L*vside).astype('float32')
            signal=cv2.remap(ink,xy,None,cv2.INTER_LINEAR).max(axis=1)>72
            unused=cv2.remap(free,xy,None,cv2.INTER_NEAREST).max(axis=1)>0
            if signal.mean()<.986 or unused.mean()<.795:continue
            anchors.append(j)
        if len(anchors)!=2 or len(set(anchors)&carbonyl)!=1:continue
        i,j=anchors
        if abs(gaps[i]@gaps[j])>.092*lengths[i]*lengths[j] or max(lengths[i],lengths[j])<4*L:continue
        idx=len(pts);pts.append(('N',*map(float,loc)))
        e.extend([(i,idx,1),(j,idx,1)])
        e.review='通过印刷 NH 和两条长实线连接了大环，请核对闭合位置。'
        return


def projected_hatches(im,res):
    """An intact train of detached bars can survive even at a crowded junction."""
    n,e,L=res
    if not 21<L<122 or not 60<=len(n)<700 or im.width*im.height>7000000:return
    adj=[{}for _ in n]
    for k,(i,j,o) in enumerate(e):adj[i][j]=adj[j][i]=k
    live={k for k,_ in e.stereo.values()}
    possible=[i for i,(ch,*_)in enumerate(n)if ch=='C' and i not in live
              and len(adj[i])in(3,4)and all(e[k][2]==1 for k in adj[i].values())]
    if not possible:return
    p=np.array([z[1:]for z in n])
    ink=255-_min_channel(im)
    _,cc,st,centers=cv2.connectedComponentsWithStats((ink>111).astype('uint8'))
    extent=np.maximum(st[:,2],st[:,3])
    bars=np.flatnonzero((extent<.37*L)&(st[:,4]>=2)&(st[:,4]<.032*L*L))
    if len(bars)<3 or len(bars)>3200:return
    separate={}
    for h,(x,y,w,z,num) in enumerate(st):
        if not .25*L<z<.59*L or not .62*z<w<1.29*z:continue
        if np.linalg.norm(p-centers[h],axis=1).min()<.37*L:continue
        # A detached H and a neighboring carbon must be on the same ray.
        glyph=(cc[y:y+z,x:x+w]==h)
        col=glyph.mean(axis=0);row=glyph.mean(axis=1)
        if max(col[:w//3])<.78 or max(col[-w//3:])<.78 or max(row[z//3:2*z//3])<.59:continue
        if np.mean(glyph[:z//3,w//3:2*w//3])>.20 or np.mean(glyph[-z//3:,w//3:2*w//3])>.20:continue
        separate[h]=centers[h]
    hydrogens=[i for i,r in enumerate(n)if r[0]=='H'and len(adj[i])==1 and not getattr(e,'props',{}).get(i)]
    coords={}
    def train(u,to,symbol,near):
        ray=to-u;dist=np.linalg.norm(ray)
        if not .58*L<dist<2.13*L:return False
        d=ray/dist;v=d[::-1]*[-1,1]
        vec=centers[near]-u
        loc=vec@d
        cand=near[(loc>.065*L)&(loc<dist-(.206*L if symbol!='C'else .025*L))&(np.abs(vec@v)<.125*L)]
        steps=[]
        for h in cand:
            if h not in coords:
                x,y,w,z,_=st[h]
                coords[h]=np.column_stack(np.where(cc[y:y+z,x:x+w]==h))[:,::-1]+[x,y]
            dots=coords[h]
            along=np.ptp(dots@d)+1.;across=np.ptp(dots@v)+1.
            if along>max(.112*L,3.8)or along>1.8*across:continue
            steps.append(((centers[h]-u)@d,(centers[h]-u)@v,across,along))
        if not 3<=len(steps)<=19:return False
        tx,ty,ww,hh=np.asarray(sorted(steps)).T
        dx=np.diff(tx)
        if tx[0]>.29*L or np.ptp(ty)>.115*L or min(dx)<.071*L or max(dx)>min(.342*L,1.56*min(dx)):return False
        if dist-tx[-1]>(.57 if symbol!='C'else .29)*L or np.ptp(tx)<.26*L:return False
        if ww[-1]<max(1.71*ww[0],.142*L,1.85*hh[-1]) or min(np.diff(ww))<-.045*L:return False
        if np.corrcoef(tx,ww)[0,1]<.89:return False
        return np.std(ty-np.polyval(np.polyfit(tx,ty,1),tx))<.029*L
    for i in possible:
        delta=centers[bars]-p[i]
        near=bars[(delta*delta).sum(axis=1)<(2.18*L)**2]
        if len(near)<3:continue
        options=[(j,k,p[j]) for j,k in adj[i].items()if e[k][:2]not in e.stereo and train(p[i],p[j],n[j][0],near)]
        if len(adj[i])==3:
            for j in hydrogens:
                if j in adj[i]:continue
                old,k=next(iter(adj[j].items()))
                if old not in adj[i] or e[k][:2]in e.stereo:continue
                if train(p[i],p[j],'H',near):options.append((j,k,p[j]))
            for h,to in separate.items():
                if train(p[i],to,'H',near):options.append((-h,None,to))
        if len(options)!=1:continue
        j,k,to=options[0]
        if k is None:
            separate.pop(-j);j=len(n);n.append(('H',*map(float,to)))
            k=len(e);e.append((i,j,1))
        elif j not in adj[i]:
            old=next(iter(adj[j]))
            del adj[old][j];del adj[j][old]
            adj[j][i]=adj[i][j]=k;e[k]=(min(i,j),max(i,j),1)
        e.stereo[e[k][:2]]=(i,6)
        e.review='根据连续变宽的虚线判定了楔键，请核对手性。'


def iminium_rings(im,res):
    """Verify a double stroke ending at the printed plus of a ring nitrogen."""
    nodes,b,L=res
    if L<17 or len(nodes)<12:return
    adj=[{}for _ in nodes]
    for k,(u,v,o)in enumerate(b):adj[u][v]=adj[v][u]=k
    pos=np.array([a[1:]for a in nodes])
    props=getattr(b,'props',{})
    drop=set();features=None
    for n,row in enumerate(nodes):
        if row[0]!='N'or len(adj[n])not in (2,3) or any(b[k][2]!=1 for k in adj[n].values()):continue
        dists=np.linalg.norm(pos-pos[n],axis=1)
        for i in np.flatnonzero((dists>.74*L)&(dists<1.39*L)):
            i=int(i)
            if nodes[i][0]!='C' or len(adj[i])!=3:continue
            k=adj[n].get(i);tip=None
            if k is None:
                ends=[a for a,t in adj[i].items()if len(adj[a])==1 and nodes[a][0]=='C' and
                      b[t][2]==2 and .28*L<dists[a]<.72*L and a not in props]
                if len(ends)!=1 or len(adj[n])!=2:continue
                tip=ends[0];k=adj[i][tip]
            elif len(adj[n])!=3 or b[k][:2]not in b.stereo:continue
            if any(b[t][2]!=1 for t in adj[i].values()if t!=k):continue
            # Require an independently closed return path of length four.
            left={w for j in adj[n]if j!=i for w in adj[j] if w not in (n,i)}
            right={w for j in adj[i]if j not in (n,tip)for w in adj[j]if w not in (i,n)}
            if not left.intersection(right):continue
            if features is None:features=ink_labels(im)
            ink,x,y,h,letters=features
            if props.get(n,(0,))[0]!=1 and not any(sign==1 and letters[t][0]=='N'and np.linalg.norm(np.array(letters[t][1:3])+[x,y]-pos[n])<.22*L
                for t,sign in letters.charges.items()):continue
            d=pos[n]-pos[i];v=d[::-1]*[-1.,1.]
            points=pos[i]-[x,y]+np.linspace(.20,.39,19)[:,None,None]*d+np.linspace(-.23,.23,53)[:,None]*v
            mask=cv2.remap(ink,points.astype('float32'),None,cv2.INTER_LINEAR)>105
            if np.mean(np.count_nonzero(np.diff(mask,axis=1),axis=1)==4)<.82:continue
            b.stereo.pop(b[k][:2],None);b.drawn.discard(b[k][:2])
            b[k]=(min(n,i),max(n,i),2)
            if tip is not None:drop.add(tip);del adj[i][tip];adj[tip].clear()
            adj[n][i]=adj[i][n]=k
            props[n]=(1,props.get(n,(0,0))[1]);b.props=props
            b.review='N 的正号紧邻双键端点，请核对电荷与环键。'
            break
    compact_nodes(nodes,b,drop)


def long_amide_midpoint(im,res):
    """Discard a collinear pseudo-vertex between an amide N and a wedged C."""
    pts,e,L=res
    if L<23 or not 68<=len(pts)<480:return
    adj=[{}for _ in pts]
    for a,b,o in e:adj[a][b]=adj[b][a]=o
    p=np.asarray([t[1:]for t in pts])
    centers={i for i,_ in e.stereo.values()}
    drop=set();ink=None
    for i,(tag,*_)in enumerate(pts):
        if tag!='C' or len(adj[i])!=2 or sum(adj[i].values())!=2:continue
        if i in getattr(e,'props',{})or any(i in k for k in e.stereo):continue
        n,j=sorted(adj[i],key=lambda k:pts[k][0]!='N')
        amide=pts[n][0]=='N' and len(adj[n])==2 and pts[j][0]=='C' and j in centers
        alkyl=pts[n][0]==pts[j][0]=='C' and bool({n,j}&centers) and all(len(adj[v])>=2 and max(adj[v].values())==1 for v in (n,j))
        if not (amide or alkyl):continue
        if j in adj[n] or any(v in drop for v in (n,j)):continue
        carbonyl=sum(adj[n])-i
        if amide and not any(t==2 and pts[a][0]=='O'for a,t in adj[carbonyl].items()):continue
        d=p[n]-p[j];length=np.linalg.norm(d)
        if not 1.55*L<length<3.2*L:continue
        u=(p[i]-p[j])/length
        v=d[::-1]*[-1.,1.]/length
        if not .28<u@d/length<.78 or abs(u@v)>.009:continue
        if ink is None:ink=255-_min_channel(im)
        xy=p[j]+np.linspace(.13,.77,73)[:,None,None]*d+np.linspace(-.096,.096,31)[:,None]*v*L
        t=cv2.remap(ink,xy.astype('float32'),None,cv2.INTER_LINEAR)
        if t.max(axis=1).min()<108 or np.any(t[:,[0,-1]]>50):continue
        if np.ptp(t@np.arange(31)/t.sum(axis=1))>3.3:continue
        e.append((min(n,j),max(n,j),1));drop.add(i)
        e.review='长键中间未见折点，请核对链长。'
    compact_nodes(pts,e,drop)


def oxyanion_marks(im,res):
    """Check small rectangular minus signs on explicitly printed terminal oxygens."""
    n,b,L=res
    if L<18:return
    props=getattr(b,'props',{})
    adj=[{}for _ in n]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    for i,(name,u,v)in enumerate(n):
        if name!='O'or props.get(i,(0,))[0]or list(adj[i].values())!=[1]:continue
        j=next(iter(adj[i]))
        if n[j][0]not in ('S','P','C','N')or not any(n[k][0]=='O'and o==2 for k,o in adj[j].items()):continue
        box=(max(0,round(u-.72*L)),max(0,round(v-.53*L)),min(im.width,round(u+.72*L)),min(im.height,round(v+.50*L)))
        if box[2]<=box[0]or box[3]<=box[1]:continue
        mask=(np.asarray(im.crop(box).convert('RGB')).min(axis=2)<164).astype('uint8')
        _,_,st,_=cv2.connectedComponentsWithStats(mask)
        U=u-box[0];V=v-box[1]
        for x,y,w,h,num in st[1:]:
            if not .25*L<h<.58*L or not .53*h<w<1.26*h or num>.70*h*w:continue
            if abs(x+w/2-U)+abs(y+h/2-V)>.27*h:continue
            candidates=0
            for a,c,d,f,size in st[1:]:
                if not .208*h<d<.57*h or f>.475*d or size<.76*d*f:continue
                if not -.04*h<c+f/2-y<.337*h:continue
                gap=a-x-w if a>x else x-a-d
                if not .041*h<gap<.478*h:continue
                # Ignore adjacent hatch marks and adjacent glyph strokes.
                if a<=0 or a+d>=mask.shape[1]or c<=0:continue
                if mask[max(0,c-round(.22*h)):c+f+round(.26*h),a:a+d].sum()!=size:continue
                candidates+=1
            if candidates==1:
                props[i]=(-1,props.get(i,(0,0))[1]);b.props=props
            break


def recover_terminal_h_groups(im,res):
    """Check apparent terminal carbons for a separately printed H, HO or HN."""
    n,b,L=res
    if len(n)<22 or not 18<L<105:return
    pos=np.array([a[1:]for a in n])
    adj=[{}for _ in n]
    for i,j,o in b:adj[i][j]=adj[j][i]=o
    for i,(tag,x,y) in enumerate(n):
        if tag!='C' or len(adj[i])!=1 or i in getattr(b,'props',{}):continue
        j=next(iter(adj[i]))
        if n[j][0]!='C' or len(adj[j])<3:continue
        delta=pos[i]-pos[j];dist=np.linalg.norm(delta)
        if not .46*L<dist<1.35*L:continue
        unit=delta/dist
        radius=round(1.36*L)
        origin=np.maximum(0,np.floor(pos[i]-radius)).astype(int)
        end=np.minimum(im.size,np.ceil(pos[i]+radius)).astype(int)
        if np.any(origin>=end):continue
        ink=255-np.min(np.asarray(im.crop((*origin,*end)).convert('RGB')),axis=2)
        _,cc,st,centers=cv2.connectedComponentsWithStats((ink>94).astype('uint8'))
        xy=np.column_stack((st[:,0]+st[:,2]*.5,st[:,1]+st[:,3]*.5))+origin
        for k,(a,c,w,h,size) in enumerate(st):
            if not k or not .24*L<h<.56*L or not .59*h<w<1.26*h:continue
            vec=xy[k]-pos[i]
            if np.linalg.norm(vec)>.63*L or vec@unit<-.09*L:continue
            if abs(vec@np.array([-unit[1],unit[0]]))>.175*L:continue
            mask=cc[c:c+h,a:a+w]==k
            col=mask.mean(0);row=mask.mean(1)
            if min(max(col[:w//3]),max(col[-w//3:]))<.78 or max(row[h//3:h*2//3])<.56:continue
            if max(mask[:h//3,w//3:w*2//3].mean(),mask[-h//3:,w//3:w*2//3].mean())>.16:continue
            # A hydrogen within CH3, NH2 or another existing label is not an atom.
            close=np.flatnonzero((np.linalg.norm(xy-xy[k],axis=1)<1.53*h)&(st[:,3]>.36*h)&(st[:,3]<1.4*h))
            neighbors=[v for v in close if v and v!=k]
            if len(neighbors)>1:continue
            symbol='H'
            if neighbors:
                s=neighbors[0];d=abs(xy[s]-xy[k])
                if not .64*h<d.max()<1.27*h or d.min()>.19*h or not .85*h<st[s,3]<1.18*h:continue
                if formula_net() is None:continue
                options=classify_formulas(ink,[tuple(st[s,:4])],formula_net())
                names=[ch for ch,q,_ in options if ch in ('N','O')and q>.95]
                if not names:continue
                symbol=names[0]
            glyphs=[k]+neighbors
            if any(np.linalg.norm(np.delete(pos,i,axis=0)-xy[g],axis=1).min()<.48*L for g in glyphs):continue
            if adj[i][j]!=1 and (symbol!='N' or adj[i][j]!=2):continue
            if symbol=='H' and (len(adj[j])!=4 or sum(adj[j].values())!=4):continue
            n[i]=(symbol,*map(float,xy[k]));pos[i]=xy[k]
            b.review='末端笔画旁识别到含氢标签，请核对连接和构型。'
            break


def outer_ring_links(im, res):
    """Trace exceptionally long strokes around a macrocycle, including corners."""
    nodes, e, L = res
    if not 67 < len(nodes) < 610 or L < 18 or im.width * im.height > 8200000:
        return
    adj = [{} for _ in nodes]
    for i, j, o in e:
        adj[i][j] = adj[j][i] = o
    cap = {"C": 4, "S": 2, "N": 3, "O": 2}
    points = np.array([n[1:] for n in nodes])
    limits = [cap.get(s, 0) - sum(adj[i].values()) for i, (s, *_) in enumerate(nodes)]
    if sum(m > 0 for m in limits) < 2:
        return
    L = float(np.median([np.linalg.norm(points[i] - points[j]) for i, j, o in e]))
    if not 18 < L < 125 or max(im.size) < 7.4 * L:
        return
    pix = 255 - _min_channel(im)
    free = (pix > 110).astype("uint8")
    for i, j, o in e:
        cv2.line(
            free,
            tuple(np.rint(points[i]).astype(int)),
            tuple(np.rint(points[j]).astype(int)),
            0,
            round(0.36 * L),
        )
    arcs = cv2.findContours(free, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)[0]
    span = max((max(cv2.boundingRect(a)[2:]) for a in arcs), default=0)
    if span < 2.73 * L:
        return
    # Only independently read, disconnected letters can become additional endpoints.
    _, dx, dy, h, labels = ink_labels(im) if span > 5.4 * L else (None, 0, 0, 0, [])
    extra = []
    for s, x, y, w, z, q, c in labels:
        if s not in ("N", "S", "O") or q * c < 0.66:
            continue
        x += dx
        y += dy
        if np.linalg.norm(points - [x, y], axis=1).min() < 0.63 * L:
            continue
        extra.append((s, x, y))
    if len(extra) > 24:
        return
    orig = len(nodes)
    allpts = nodes + extra
    points = np.array([t[1:] for t in allpts])
    limits.extend([2] * len(extra))
    candidates = []
    for a in arcs:
        box = cv2.boundingRect(a)
        length = max(box[2:])
        if not 0.82 * L < length < 46 * L:
            continue
        path = a.reshape(-1, 2)
        if len(path) < 2 or len(path) > 4900:
            continue
        if cv2.contourArea(a) / max(1, cv2.arcLength(a, True)) > 0.044 * L:
            continue
        src = np.argmax(np.linalg.norm(path - path[0], axis=1))
        dest = np.argmax(np.linalg.norm(path - path[src], axis=1))
        first = np.argmin(np.linalg.norm(points - path[src], axis=1))
        second = np.argmin(np.linalg.norm(points - path[dest], axis=1))
        if first == second or limits[first] < 1 or limits[second] < 1:
            continue
        if first < orig and second in adj[first]:
            continue
        if first >= orig and second >= orig:
            continue
        if any(
            np.linalg.norm(points[i] - path[j]) > (0.36 if allpts[i][0] == "C" else 0.65) * L
            for i, j in ((first, src), (second, dest))
        ):
            continue
        a1 = np.roll(path, -src, axis=0)
        j = (dest - src) % len(path)
        tracks = []
        for raw in (a1[: j + 1], np.vstack([a1[0], a1[j:][::-1]])):
            arr = np.vstack([points[first], raw, points[second]]).astype("float32")
            tracks.append(cv2.approxPolyDP(arr, 0.142 * L, False).reshape(-1, 2))
        left, right = tracks
        if left.shape != right.shape or not 2 <= len(left) <= 5:
            continue
        if np.linalg.norm(left - right, axis=1).max() > 0.16 * L:
            continue
        route = (left + right) * 0.5
        if length > 4.7 * L and min(box[2:]) < 0.080 * L:
            route = np.array([points[first], points[second]])
        if len(route) == 2 and length > 4.7 * L:
            # At one end a nearly vertical carbonyl can bias the vertex
            # toward oxygen. Verify the physical rail along its own axis.
            v = path[dest].astype(float) - path[src]
            v /= np.linalg.norm(v)
            tangent = v[::-1] * [-1, 1]
            offset = (route - path[src]) @ tangent
            if max(abs(offset)) > 0.18 * L:
                continue
            route -= offset[:, None] * tangent
        dif = np.diff(route, axis=0)
        dist = np.linalg.norm(dif, axis=1)
        if min(dist) < 0.68 * L or max(dist) < 1.23 * L:
            continue
        if len(route) > 2 and np.min(np.linalg.norm(route[1:-1, None] - points, axis=2)) < 0.57 * L:
            continue
        valid = True
        for k, (i, v) in enumerate(zip(route, dif)):
            along = v / dist[k]
            c = 0.45 if k == 0 and allpts[first][0] != "C" else 0.079
            t = 0.45 if k == len(dif) - 1 and allpts[second][0] != "C" else 0.079
            u = np.linspace(c, dist[k] / L - t, max(32, round(dist[k])))[:, None, None]
            xy = i + L * (
                u * along + np.linspace(-0.065, 0.065, 19)[:, None] * along[::-1] * [-1, 1]
            )
            mark = cv2.remap(pix, xy.astype("float32"), None, cv2.INTER_LINEAR)
            if (mark.max(axis=1) > 82).mean() < 0.992:
                valid = False
                break
            if np.median((mark > 118).sum(axis=1)) > 13:
                valid = False
                break
        stretch = (
            first < orig
            and second < orig
            and len(dist) == 2
            and min(dist) > 1.33 * L
            and max(dist) < 3.04 * L
            and all(adj[v] for v in (first, second))
            and any(nodes[v][0] in ("O", "N") and len(adj[v]) == 1 for v in (first, second))
        )
        if valid:
            candidates.append(
                (int(first), int(second), route[1:-1], max(dist) > 4.7 * L or stretch)
            )
    # Missing heteroatoms need exactly two incident strokes, including
    # an unusually long one. Never join dangling lines through whitespace.
    remap = {i: i for i in range(orig)}
    for i, row in enumerate(extra, orig):
        hits = [(u + v - i, long) for u, v, _, long in candidates if i in (u, v)]
        if len(hits) != 2 or hits[0][0] == hits[1][0] or not any(z[1] for z in hits):
            continue
        if any(sum(j in (u, v) for u, v, _, _ in candidates) > limits[j] for j, _ in hits):
            continue
        remap[i] = len(nodes)
        nodes.append(row)
    for u, v, path, long in candidates:
        if not (u in remap and v in remap):
            continue
        if max(u, v) < orig and not long:
            continue
        if limits[u] <= 0 or limits[v] <= 0:
            continue
        limits[u] -= 1
        limits[v] -= 1
        i, j = remap[u], remap[v]
        for xy in path:
            nxt = len(nodes)
            nodes.append(("C", *map(float, xy)))
            e.append((i, nxt, 1))
            i = nxt
        e.append((min(i, j), max(i, j), 1))
        e.review = "沿图外缘的长笔画连通了环，请核对转角数量和印刷字母。"


def directed_conjugation(im, res):
    """Read conjugated exocyclic double bonds from parallel lines and substituents."""
    n, e, L = res
    if L < 12 or len(n) < 8 or not e:
        return
    adj = [{} for _ in n]
    for i, j, o in e:
        adj[i][j] = adj[j][i] = o
    p = np.array([a[1:] for a in n])
    ink = None

    def rails(i, j, doubled):
        nonlocal ink
        if ink is None:
            ink = 255 - _min_channel(im)
        d = p[j] - p[i]
        length = np.linalg.norm(d)
        if not 0.69 * L < length < 1.80 * L:
            return False
        normal = d[::-1] * [-1.0, 1.0] / length
        lo = 0.23 if n[i][0] == "C" else 0.39
        hi = 0.77 if n[j][0] == "C" else 0.61
        cross = np.linspace(-0.236, 0.236, 51)
        xy = p[i] + np.linspace(lo, hi, 31)[:, None, None] * d + cross[:, None] * L * normal
        values = cv2.remap(ink, xy.astype("float32"), None, cv2.INTER_LINEAR)
        marks = values > max(65, values.max() * 0.36)
        keep = (
            (np.sum(np.diff(marks, axis=1), axis=1) == (4 if doubled else 2))
            & (~marks[:, 0])
            & (~marks[:, -1])
        )
        if keep.mean() < 0.90 or not keep[15]:
            return False
        pos = cross[np.where(np.diff(marks[keep], axis=1))[1]].reshape(-1, 4 if doubled else 2)
        if np.max(np.ptp(pos, axis=0)) > 0.074:
            return False
        if doubled and (
            np.ptp(pos[:, 2] - pos[:, 0]) > 0.049 or np.min(pos[:, 2] - pos[:, 1]) < 0.037
        ):
            return False
        return True

    for i, j, o in e:
        if o != 2 or (i, j) in e.drawn or (i, j) in e.stereo:
            continue
        if any(n[k][0] not in ("N", "C") or len(adj[k]) not in (2, 3) for k in (i, j)):
            continue
        if n[i][0] != "C" or n[j][0] != "C":
            a = i if n[i][0] == "N" else j
            if not any(
                n[t][0] == "N" and val == 1 and len(adj[t]) == 2 for t, val in adj[a].items()
            ):
                continue
        elif not any(2 in adj[t].values() for k in (i, j) for t in adj[k] if t not in (i, j)):
            continue
        # Never assign a configuration to a closed ring here.
        seen = {i}
        queue = [i]
        for k in queue:
            for t in adj[k]:
                if t in seen or (k, t) == (i, j):
                    continue
                seen.add(t)
                queue.append(t)
        if j in seen or not rails(i, j, True):
            continue
        accepted = True
        for k, t in ((i, j), (j, i)):
            d = p[t] - p[k]
            seen = []
            votes = 0
            for u, z in adj[k].items():
                if u == t:
                    continue
                v = p[u] - p[k]
                scale = np.linalg.norm(d) * np.linalg.norm(v)
                if scale <= 0 or abs(d @ v) > 0.93 * scale or z != 1:
                    accepted = False
                    break
                seen.append(np.sign(d[0] * v[1] - d[1] * v[0]))
                votes += int(rails(k, u, False))
            if votes < 1 or len(seen) != len(set(seen)):
                accepted = False
                break
        if accepted:
            e.drawn.add((i, j))


def duplicate_long_ray(im, res):
    """A single long ink line can yield a second, truncated segment."""
    n, b, L = res
    if len(n) < 36 or L < 15:
        return
    p = np.array([a[1:] for a in n])
    near = [{} for _ in n]
    for i, j, o in b:
        near[i][j] = near[j][i] = o
    drop = set()
    ink = None
    for i, (s, *_) in enumerate(n):
        if s != "C" or list(near[i].values()) != [1] or i in getattr(b, "props", {}):
            continue
        j = next(iter(near[i]))
        if tuple(sorted((i, j))) in b.stereo or n[j][0] != "C" or len(near[j]) < 3:
            continue
        for k, o in near[j].items():
            if k == i or o != 1 or n[k][0] != "C" or len(near[k]) < 2:
                continue
            d = p[k] - p[j]
            dist = np.linalg.norm(d)
            if not 1.47 * L < dist < 3.71 * L:
                continue
            t = d / dist
            s = t[::-1] * [-1, 1]
            if abs((p[i] - p[j]) @ s) > 0.056 * L or not 0.25 < (p[i] - p[j]) @ t / dist < 0.81:
                continue
            if ink is None:
                ink = 255 - _min_channel(im)
            xy = (
                p[j]
                + np.linspace(0.14, 0.87, 53)[:, None, None] * d
                + np.linspace(-0.16, 0.16, 41)[:, None] * s * L
            )
            signal = cv2.remap(ink, xy.astype("float32"), None, cv2.INTER_LINEAR)
            active = signal > 100
            if np.mean(np.count_nonzero(np.diff(active, axis=1), axis=1) == 2) < 0.985:
                continue
            if np.max(active.sum(axis=1)) > 13 or signal.max(axis=1).min() < 140:
                continue
            if np.ptp(signal @ np.arange(41) / signal.sum(axis=1)) > 5.7:
                continue
            drop.add(i)
            b.review = "长键上有重叠笔画，请核对是否存在支链。"
            break
    compact_nodes(n, b, drop)


def valence_contact(im, res):
    """Detach an overvalent label from a stroke belonging to a closer vertex."""
    n, b, L = res
    if not 13 < L < 145 or len(n) > 660:
        return
    adj = [{} for _ in n]
    for k, (i, j, o) in enumerate(b):
        adj[i][j] = adj[j][i] = k
    p = np.asarray([r[1:] for r in n])
    ink = None

    def valence(i):
        return sum(b[v][2] for v in adj[i].values())

    for i, (s, *_) in enumerate(n):
        maxval = {"O": 2, "F": 1, "Cl": 1, "Br": 1}.get(s)
        if not maxval or valence(i) != maxval + 1 or i in getattr(b, "props", {}):
            continue
        options = []
        for j, k in adj[i].items():
            if b[k][2] != 1 or b[k][:2] in b.stereo:
                continue
            a = p[j]
            ray = p[i] - a
            norm = np.linalg.norm(ray)
            if not 0.94 * L < norm < 1.76 * L:
                continue
            normal = ray[::-1] * [-1, 1] / norm
            dist = np.linalg.norm(p - p[i], axis=1)
            for t in np.flatnonzero((dist > 0.205 * L) & (dist < 0.598 * L)):
                t = int(t)
                if n[t][0] != "C" or not adj[t] or t in adj[j] or t in adj[i] or valence(t) > 3:
                    continue
                d = p[t] - a
                if not 0.73 * L < np.linalg.norm(d) < 1.38 * L or abs(d @ normal) > 0.077 * L:
                    continue
                if not 0.48 < ray @ d / norm**2 < 0.89:
                    continue
                if ink is None:
                    ink = 255 - _min_channel(im)
                grid = (
                    a
                    + np.linspace(0.34, 0.99, 35)[:, None, None] * d
                    + np.linspace(-0.042, 0.042, 11)[:, None] * L * normal
                )
                if (
                    cv2.remap(ink, grid.astype("float32"), None, cv2.INTER_LINEAR).max(axis=1) > 76
                ).mean() < 0.97:
                    continue
                # Near the letter, the line must end before touching it.
                grid = (
                    p[t]
                    + np.linspace(0.05, 0.69, 21)[:, None, None] * (p[i] - p[t])
                    + np.linspace(-0.024, 0.024, 5)[:, None] * L * normal
                )
                if (
                    cv2.remap(ink, grid.astype("float32"), None, cv2.INTER_LINEAR).max(axis=1) < 26
                ).sum() < 4:
                    continue
                options.append((j, k, t))
        if len(options) != 1:
            continue
        j, k, t = options[0]
        del adj[i][j]
        del adj[j][i]
        adj[j][t] = adj[t][j] = k
        b[k] = (min(j, t), max(j, t), 1)
        b.review = "元素标签靠近另一处折点，请核对该处连接。"


def faint_terminal_oxygen(im, res):
    """Resolve compressed double lines by ink mass, calibrated on this drawing."""
    nodes, b, L = res
    if not 10.5 < L < 26 or len(nodes) < 8:
        return
    adj = [{} for _ in nodes]
    for k, (a, c, o) in enumerate(b):
        adj[a][c] = adj[c][a] = o
    p = np.array([a[1:] for a in nodes])
    L = float(np.median([np.linalg.norm(p[i] - p[j]) for i, j, o in b])) if b else L
    singles = []
    targets = []
    for k, (a, c, o) in enumerate(b):
        if o != 1 or (a, c) in b.stereo:
            continue
        if not 0.74 * L < np.linalg.norm(p[a] - p[c]) < 1.26 * L:
            continue
        if nodes[a][0] == nodes[c][0] == "C":
            singles.append((a, c))
        i, j = (a, c) if nodes[c][0] == "O" else (c, a)
        if nodes[j][0] != "O" or len(adj[j]) != 1 or j in getattr(b, "props", {}):
            continue
        if nodes[i][0] != "C" or len(adj[i]) not in (2, 3) or max(adj[i].values()) != 1:
            continue
        targets.append((i, j, k))
    if not targets or len(singles) < 4:
        return
    edges = singles[:32] + [(i, j) for i, j, k in targets]
    if len(edges) > 170:
        return
    start, end = np.asarray(edges).T
    d = p[end] - p[start]
    u = d[:, ::-1] * [-1, 1] / np.linalg.norm(d, axis=1)[:, None]
    off = np.linspace(-0.255, 0.255, 39) * L
    along = np.linspace(0.21, 0.57, 23)
    xy = (
        p[start, None, None]
        + along[None, :, None, None] * d[:, None, None, :]
        + off[None, None, :, None] * u[:, None, None, :]
    )
    ink = 255 - _min_channel(im)
    vals = cv2.remap(ink, xy.reshape(-1, 39, 2).astype("float32"), None, cv2.INTER_LINEAR).reshape(
        len(edges), 23, 39
    )
    mass = vals.sum(axis=2).astype(float)
    mean = (vals @ off) / np.maximum(mass, 1)
    spread = np.sqrt(np.maximum(0.0001, vals @ (off * off) / np.maximum(mass, 1) - mean**2))
    clean = (
        (vals[:, :, [0, -1]].max(axis=(1, 2)) < 40)
        & (vals.max(axis=2).min(axis=1) > 43)
        & (mean.std(axis=1) < 0.031 * L)
    )
    good = np.flatnonzero(clean[: len(edges) - len(targets)])
    if len(good) < 3:
        return
    norm = mass[good].mean(axis=1)
    sigma = spread[good].mean(axis=1)
    base = np.median(norm)
    width = np.median(sigma)
    if (abs(norm - base) < 0.19 * base).mean() < 0.66:
        return
    for t, (i, j, k) in enumerate(targets, len(edges) - len(targets)):
        if not clean[t] or max(adj[i].values()) > 1:
            continue
        r = mass[t] / base
        w = spread[t] / width
        uniform = r.std() < 0.095 and w.std() < 0.10 and 1.69 < w.mean() < 2.49
        if not 1.66 < r.mean() < (3.16 if uniform else 2.38) or not 1.42 < w.mean() < 2.93:
            continue
        if r.std() > 0.29 or w.std() > 0.31 or abs(mean[t].mean()) > 0.086 * L:
            continue
        if abs(r[:8].mean() - r[-8:].mean()) > 0.32:
            continue
        if not 0.057 * L < spread[t].mean() < 0.117 * L:
            continue
        if vals[t].max() > min(237, 1.50 * np.median(vals[good].max(axis=(1, 2)))):
            continue
        b[k] = (*b[k][:2], 2)
        adj[i][j] = adj[j][i] = 2
        b.review = "疑似受压缩的双键，请核对末端氧的键级。"


def complete_heteroring(im, res):
    """Read very short N–N and N–O strokes in projected aromatic polygons."""
    n, e, L = res
    if L < 9 or not e:
        return
    adj = [{} for _ in n]
    for u, v, o in e:
        adj[u][v] = adj[v][u] = o
    ends = {
        j
        for j, a in enumerate(n)
        if a[0] in ("N", "O", "S") and 1 <= sum(adj[j].values()) < (3 if a[0] == "N" else 2)
    }
    if len(ends) < 2:
        return
    p = np.array([a[1:] for a in n])
    ink = None
    for start in sorted(ends):
        routes = [[start]]
        for size in range(2, 7):
            routes = [
                q + [i]
                for q in routes
                for i, o in adj[q[-1]].items()
                if i not in q and o <= 2 and n[i][0] in ("C", "N", "O", "S")
            ]
            if len(routes) > 160:
                break
            if size < 5:
                continue
            for q in routes:
                u, v = start, q[-1]
                if v not in ends or v in adj[u] or u >= v:
                    continue
                dbl = sum(adj[a][c] == 2 for a, c in zip(q, q[1:]))
                order = 1 + size // 2 - dbl
                if order not in (1, 2) or any(
                    sum(adj[j].values()) + order > (3 if n[j][0] == "N" else 2) for j in (u, v)
                ):
                    continue
                xy = p[q]
                t = np.arange(size) * 2 * np.pi / size
                basis = np.column_stack((np.cos(t), np.sin(t), np.ones(size)))
                fit = np.linalg.lstsq(basis, xy, rcond=None)[0]
                lengths = np.linalg.svd(fit[:2], compute_uv=False)
                if (
                    lengths[0] > 1.33 * lengths[1]
                    or np.linalg.norm(xy - basis @ fit, axis=1).max() > 0.128 * L
                ):
                    continue
                d = p[v] - p[u]
                span = np.linalg.norm(d)
                if not 0.69 * L < span < 1.28 * L:
                    continue
                if ink is None:
                    ink = 255 - _min_channel(im)
                off = np.linspace(-0.247, 0.247, 47)
                points = (
                    p[u]
                    + np.linspace(0.411, 0.589, 23)[:, None, None] * d
                    + off[:, None] * d[::-1] * [-1, 1]
                )
                vals = cv2.remap(ink, points.astype("float32"), None, cv2.INTER_CUBIC)
                threshold = max(35, vals.max() * 0.41)
                dark = vals > threshold
                votes = (
                    (np.count_nonzero(np.diff(dark, axis=1), axis=1) == order * 2)
                    & (~dark[:, 0])
                    & (~dark[:, -1])
                )
                if votes.mean() < 0.72 or not votes[11]:
                    continue
                bands = off[np.where(np.diff(dark[votes], axis=1))[1]].reshape(-1, order, 2)
                if (
                    np.max(bands[:, :, 1] - bands[:, :, 0]) > 0.127
                    or np.max(np.ptp(bands, axis=0)) > 0.067
                ):
                    continue
                if abs(bands.mean()) > 0.109 or np.abs(bands).max() > 0.232:
                    continue
                e.append((u, v, order))
                mol = Chem.MolFromMolBlock(block(*res), removeHs=False)
                if not mol or not mol.GetBondBetweenAtoms(u, v).GetIsAromatic():
                    e.pop()
                    continue
                adj[u][v] = adj[v][u] = order
                e.review = "根据相邻字母之间的笔画补全了杂环，请核对闭合处。"


def oxygen_partner(im, res):
    """Check short sulfonyl rails and printed OH on an undulating stroke."""
    nodes, b, L = res
    if L < 10 or len(nodes) > 640:
        return
    adj = [{} for _ in nodes]
    for k, (i, j, o) in enumerate(b):
        adj[i][j] = adj[j][i] = k
    p = np.array([a[1:] for a in nodes])
    ink = None
    for i, a in enumerate(nodes):
        if a[0] != "O" or len(adj[i]) != 1 or i in getattr(b, "props", {}):
            continue
        j, k = next(iter(adj[i].items()))
        u, v, order = b[k]
        sulfur = order == 1 and nodes[j][0] == "S" and len(adj[j]) == 4
        wavy = order == 2 and nodes[j][0] == "C" and len(adj[j]) == 3
        if not sulfur and not wavy:
            continue
        if sulfur and not any(nodes[t][0] == "O" and b[z][2] == 2 for t, z in adj[j].items()):
            continue
        d = p[i] - p[j]
        distance = np.linalg.norm(d)
        if not 0.70 * L < distance < 1.42 * L:
            continue
        if ink is None:
            ink = 255 - _min_channel(im)
        side = d[::-1] * [-1.0, 1.0]
        off = np.linspace(-0.241, 0.241, 61)
        t = np.linspace(0.398, 0.59, 31) if sulfur else np.linspace(0.085, 0.62, 52)
        coords = p[j] + t[:, None, None] * d + off[:, None] * side
        marks = cv2.remap(ink, coords.astype("float32"), None, cv2.INTER_CUBIC)
        active = marks > max(52, marks.max() * 0.41)
        isolated = ~(active[:, 0] | active[:, -1])
        bands = np.count_nonzero(np.diff(active, axis=1), axis=1)
        if sulfur:
            clean = (bands == 4) & isolated
            if clean.mean() < 0.66:
                continue
            peaks = off[np.where(np.diff(active[clean], axis=1))[1]].reshape(-1, 4)
            if abs(peaks.mean()) > 0.085 or np.max(np.ptp(peaks, axis=0)) > 0.074:
                continue
            if np.median(peaks[:, 2] - peaks[:, 1]) < 0.034:
                continue
            b[k] = (u, v, 2)
            b.stereo.pop((u, v), None)
        else:
            if np.mean((bands == 2) & isolated) < 0.62 or np.mean(bands == 4) > 0.32:
                continue
            axis = marks @ off / np.maximum(1, marks.sum(axis=1))
            diff = axis - np.polyval(np.polyfit(t, axis, 1), t)
            z = diff[abs(diff) > 0.012]
            if diff.std() < 0.022 or np.count_nonzero(z[1:] * z[:-1] < 0) < 3:
                continue
            # A wavy bond by itself does not establish a hydroxyl.
            if glyph_net() is None:
                continue
            x, y = p[i]
            left, top = max(0, round(x - 1.48 * L)), max(0, round(y - 1.37 * L))
            cropped = im.crop((left, top, round(x + 1.48 * L), round(y + 1.37 * L)))
            _, a, c, h, labels = ink_labels(cropped)
            if not any(
                ch == "H"
                and q * score > 0.62
                and 0.58 * h < abs(s + a + left - x) < 1.33 * h
                and abs(b0 + c + top - y) < 0.31 * h
                for ch, s, b0, _, _, q, score in labels
            ):
                continue
            b[k] = (u, v, 1)
            b.drawn.discard((u, v))
            b.stereo.pop((u, v), None)
            b.review = "羟基前有波浪键，构型未指定，请核对。"


def faint_hash_end(im, res):
    """Recover unresolved methyl wedges from a regularly spaced train of bars."""
    n, b, L = res
    if not 10.9 < L < 30 or not b or im.width * im.height > 2500000:
        return
    assigned = {k for k, code in b.stereo.values()}
    adj = [{} for _ in n]
    for i, j, o in b:
        adj[i][j] = adj[j][i] = o
    sites = [
        i
        for i, z in enumerate(adj)
        if i not in assigned and n[i][0] == "C" and len(z) in (2, 3) and max(z.values()) == 1
    ]
    if not sites:
        return
    ink = 255 - _min_channel(im)
    p = np.array([v[1:] for v in n])
    for level in (73, 123):
        _, cc, st, mid = cv2.connectedComponentsWithStats((ink > level).astype("uint8"))
        bars = np.flatnonzero((st[:, 4] < 0.042 * L * L) & (st[:, 2:4].max(axis=1) < 0.31 * L))
        if len(bars) < 4:
            continue
        mids = mid[bars]
        for i in sites:
            if i in assigned:
                continue
            delta = (mids - p[i]) / L
            d = np.linalg.norm(delta, axis=1)
            for k in np.flatnonzero((d > 0.76) & (d < 1.39) & (st[bars, 4] >= 2)):
                u = delta[k] / d[k]
                v = u[::-1] * [-1.0, 1.0]
                x = delta @ u
                js = np.flatnonzero((x > 0.062) & (x < 1.44) & (abs(delta @ v) < 0.060))
                if len(js) < 4:
                    continue
                js = js[np.argsort(x[js])]
                t = x[js]
                spacing = np.diff(t)
                if (
                    js[-1] != k
                    or t[0] > 0.32
                    or t[-1] - t[0] < 0.54
                    or spacing.std() > 0.27 * spacing.mean()
                ):
                    continue
                w = st[bars[js], 4]
                if np.mean(w[-2:]) < 1.56 * np.mean(w[:2]) or np.corrcoef(t, w)[0, 1] < 0.80:
                    continue
                rel = (p - p[i]) / L
                if np.any((rel @ u > 0.16) & (rel @ u < t[-1] + 0.53) & (abs(rel @ v) < 0.36)):
                    continue
                # Check the direction of the thickest two bars and reject a following label.
                aligned = True
                for r in bars[js[-2:]]:
                    a, c, h, f, _ = st[r]
                    xy = np.column_stack(np.where(cc[c : c + f, a : a + h] == r)[::-1])
                    if np.ptp(xy @ v) < max(0.056 * L, 1.30 * np.ptp(xy @ u)):
                        aligned = False
                if not aligned:
                    continue
                test = mids[k] + L * (
                    np.linspace(0.082, 0.39, 11)[:, None, None] * u
                    + np.linspace(-0.19, 0.19, 11)[:, None] * v
                )
                if cv2.remap(ink, test.astype("float32"), None, cv2.INTER_LINEAR).max() > 65:
                    continue
                j = len(n)
                n.append(("C", *mids[k]))
                b.append((i, j, 1))
                b.stereo[i, j] = (i, 6)
                assigned.add(i)
                p = np.vstack((p, mids[k]))
                break


def inspect_wedge_ends(im, res):
    """Distinguish filled triangles from parallel rails and nearby ring atoms."""
    nodes, b, L = res
    if L < 12 or not b:
        return
    adj = [{} for _ in nodes]
    for k, (i, j, o) in enumerate(b):
        adj[i][j] = adj[j][i] = o
    p = np.array([r[1:] for r in nodes])
    ink = None
    off = np.linspace(-0.22, 0.22, 45)
    for k, (i, j, o) in enumerate(b):
        wedge = b.stereo.get((i, j))
        if wedge and wedge[1] == 1:
            a = wedge[0]
            c = i + j - a
            if nodes[a][0] == "O" and len(adj[a]) == 1 and nodes[c][0] == "C" and len(adj[c]) == 4:
                if not any(source == c for source, _ in b.stereo.values()):
                    b.stereo[i, j] = (c, 1)
                continue
            # Require a saturated stereocenter and a separate unsaturated ring vertex.
            if len(nodes) < 45 or nodes[a][0] != "C" or nodes[c][0] != "C":
                continue
            if len(adj[c]) != 3 or 2 not in adj[c].values() or len(adj[a]) != 3:
                continue
        elif o == 2 and not wedge:
            if nodes[i][0] != nodes[j][0] or nodes[i][0] != "C":
                continue
            a, c = (i, j) if len(adj[i]) >= len(adj[j]) else (j, i)
            if len(adj[a]) != 3 or len(adj[c]) not in (1, 2) or sum(adj[a].values()) != 4:
                continue
            if not any(nodes[m][0] in ("N", "O", "S") for m in adj[a]):
                continue
        else:
            continue
        d = p[c] - p[a]
        r = np.linalg.norm(d)
        if not 0.74 * L < r < 1.41 * L:
            continue
        if ink is None:
            ink = 255 - _min_channel(im)
        if wedge:
            # The angular bisector of the remaining two rays predicts the true
            # axis of an implicit methyl wedge only for an evenly spaced tripod.
            rays = p[[m for m in adj[a] if m != c]] - p[a]
            rays = rays / np.maximum(np.linalg.norm(rays, axis=1, keepdims=True), 1.0)
            axis = -rays.sum(axis=0)
            if not 0.85 < np.linalg.norm(axis) < 1.21:
                continue
            axis /= np.linalg.norm(axis)
            if not 0.902 < axis @ d / r < 0.990:
                continue
            d = axis * L
        normal = d[::-1] * [-1, 1]
        t = np.linspace(0.18, 1.30, 113) if wedge else np.linspace(0.17, 0.84, 46)
        xy = p[a] + t[:, None, None] * d + off[:, None] * normal
        pix = cv2.remap(ink, xy.astype("float32"), None, cv2.INTER_LINEAR)
        if wedge:
            gaps = np.flatnonzero(pix.max(axis=1) < 53)
            if not len(gaps):
                continue
            end = gaps[0]
            if not 0.69 < t[end] < 1.12 or t[end] > r / L - 0.13:
                continue
            if (pix[end : end + 5].max(axis=1) > 62).any():
                continue
            tip = p[a] + (t[end] - 0.044) * d
            pix = pix[: end - 6]
        if pix.max(axis=1).min() < 149 or pix[:, [0, -1]].max() > 86:
            continue
        fill = pix > 104
        if (np.sum(np.diff(fill, axis=1), axis=1) != 2).any():
            continue
        widths = pix.sum(axis=1) * 0.01 / 255
        first, last = widths[:5].mean(), widths[-5:].mean()
        if first > 0.16 or last < max(0.15, first * 1.56, first + 0.075):
            continue
        if np.corrcoef(np.arange(len(widths)), widths)[0, 1] < 0.94:
            continue
        centers = pix @ off / pix.sum(axis=1)
        if np.max(abs(centers)) > 0.084 or np.ptp(centers) > 0.045:
            continue
        if wedge:
            tip = tip + centers[-3:].mean() * normal
            if np.linalg.norm(p - tip, axis=1).min() < 0.25 * L:
                continue
            dest = len(nodes)
            nodes.append(("C", *tip))
            b[k] = (a, dest, 1)
            b.stereo.pop((i, j))
            b.stereo[a, dest] = (a, 1)
            b.review = "实楔末端与附近环顶点之间有空隙，请核对末端连接。"
        else:
            b.drawn.discard((i, j))
            b[k] = (i, j, 1)
            b.stereo[i, j] = (a, 1)


def straight_ring_spans(im, res):
    """Remove false vertices on straight macrocycle and inter-ring spans."""
    n, e, L = res
    if not 11 <= len(n) < 510 or L < 14:
        return
    adj = [{} for _ in n]
    for i, j, o in e:
        adj[i][j] = adj[j][i] = o
    p = np.array([r[1:] for r in n])
    ink = None
    removed = set()
    for k, row in enumerate(n):
        if row[0] != "C" or list(adj[k].values()) != [1, 1] or k in getattr(e, "props", {}):
            continue
        i, j = adj[k]
        if i in removed or j in removed or j in adj[i]:
            continue
        if any(n[a][0] != "C" or len(adj[a]) < 2 or max(adj[a].values()) == 3 for a in (i, j)):
            continue
        if any(k in bond and narrow != k for bond, (narrow, _) in e.stereo.items()):
            continue
        u = p[j] - p[i]
        d = np.linalg.norm(u)
        if not 1.62 * L < d < 2.93 * L:
            continue
        v = u[::-1] * [-1.0, 1.0] / d
        fraction = (p[k] - p[i]) @ u / d**2
        # A direct link between two unsaturated ring junctions may have
        # been split off-centre. Require a straight, unbranched ink trace.
        ring_link = (all(sorted(adj[a].values()) == [1, 1, 2] for a in (i, j))
                     and not any(k in pair for pair in e.stereo)
                     and not any(row is atom for atom in getattr(e, "printed_carbons", ()))
                     and abs((p[k] - p[i]) @ v) < 0.024 * L
                     and 0.27 < fraction < 0.73)
        macrocycle = len(n) >= 76 and 0.36 < fraction < 0.65 and abs((p[k] - p[i]) @ v) <= 0.038 * L
        if not (ring_link or macrocycle):
            continue
        dist = {i: 0}
        todo = [i]
        for t in todo:
            for a in adj[t]:
                if a != k and a not in dist:
                    dist[a] = dist[t] + 1
                    todo.append(a)
        if j not in dist and ring_link:
            # Verify that the other two neighbours of each endpoint
            # close a five- or six-membered ring without this bridge.
            def in_ring(a):
                left, right = set(adj[a]) - {k}
                front = {left}
                seen = {left, a}
                for steps in range(1, 5):
                    front = {t for z in front for t in adj[z]} - seen
                    if right in front:
                        return steps >= 3
                    seen.update(front)
                return False
            if not in_ring(i) or not in_ring(j):
                continue
        elif not macrocycle or dist.get(j, 0) < 9:
            continue
        if ink is None:
            ink = 255 - _min_channel(im)
        cross = np.linspace(-0.11, 0.11, 31)
        xy = p[i] + np.linspace(0.10, 0.90, 81)[:, None, None] * u + cross[:, None] * v * L
        pix = cv2.remap(ink, xy.astype("float32"), None, cv2.INTER_LINEAR)
        if pix.max(axis=1).min() < 111:
            continue
        axis = cross[np.argmax(np.median(pix, axis=0))]
        near = abs(cross - axis) < 0.045
        if (pix[:, near].max(axis=1) < 111).any():
            continue
        mid = cross[near][np.argmax(pix[:, near], axis=1)]
        if np.ptp(mid) > 0.075 or abs(mid).max() > 0.078:
            continue
        if np.median((pix > 90).sum(axis=1)) * (cross[1] - cross[0]) > 0.112:
            continue
        e.append((min(i, j), max(i, j), 1))
        removed.add(k)
        e.review = "环间直键中间没有可辨折点，请核对链长。" if j not in dist else "大环直键中间没有可辨折点，请核对链长。"
    compact_nodes(n, e, removed)


def resolve_blurred_hexagons(im, res):
    """Read unresolved alternating rails by calibrated cross-sectional ink.

    At low resolution two close parallel rails may merge into one. Require
    separate evidence on all three alternating edges, including the increase
    in ink mass and lateral spread relative to *this same ring*.
    """
    nodes, e, L = res
    if not 8.4 < L < 27 or not e or len(nodes) > 420:
        return
    adj = [{} for _ in nodes]
    for k, (i, j, o) in enumerate(e):
        adj[i][j] = adj[j][i] = k
    banned = {i for i, _ in e.stereo.values()}
    ok = {
        i
        for i, (tag, *_) in enumerate(nodes)
        if (tag == "C" and len(adj[i]) in (2, 3) or tag == "N" and len(adj[i]) == 2)
        and i not in banned
        and i not in getattr(e, "props", {})
    }

    def rings(path):
        end = path[-1]
        if len(path) == 6:
            if path[0] in adj[end] and path[1] < end:
                yield path
            return
        for t in adj[end]:
            if t in ok and t > path[0] and t not in path:
                yield from rings(path + [t])

    pos = np.array([t[1:] for t in nodes])
    ink = None
    cross = np.linspace(-0.32, 0.32, 65)
    for i in sorted(ok):
        for ring in rings([i]):
            kk = [adj[u][v] for u, v in zip(ring, ring[1:] + ring[:1])]
            if sum(e[k][2] for k in kk) >= 9 or any(e[k][:2] in e.stereo for k in kk):
                continue
            if any(e[k][2] > 1 for s in ring for j, k in adj[s].items() if k not in kk):
                continue
            p = pos[ring]
            d = np.roll(p, -1, axis=0) - p
            lengths = np.linalg.norm(d, axis=1)
            basic = lengths.mean()
            if (
                not 0.76 * L < basic < 1.36 * L
                or lengths.min() < 0.81 * basic
                or lengths.max() > 1.19 * basic
            ):
                continue
            radii = np.linalg.norm(p - p.mean(axis=0), axis=1)
            if radii.min() < 0.83 * basic or radii.max() > 1.17 * basic:
                continue
            if ink is None:
                ink = 255 - _min_channel(im)
            norm = d[:, ::-1] * [-1.0, 1.0] * basic / lengths[:, None]
            v = np.array(
                [
                    np.linspace(
                        0.43 if nodes[k][0] == "N" else 0.25,
                        0.57 if nodes[ring[(m + 1) % 6]][0] == "N" else 0.75,
                        21,
                    )
                    for m, k in enumerate(ring)
                ]
            )
            pt = (
                p[:, None, None, :]
                + d[:, None, None, :] * v[:, :, None, None]
                + cross[None, None, :, None] * norm[:, None, None, :]
            )
            pix = cv2.remap(
                ink, pt.reshape(-1, 65, 2).astype("float32"), None, cv2.INTER_CUBIC
            ).reshape(6, 21, 65)
            if np.min(pix.max(axis=2)) < 43:
                continue
            mass = pix.sum(axis=2)
            center = (pix @ cross) / mass
            std = np.sqrt(np.maximum(0, pix @ (cross * cross) / mass - center**2))
            m = np.median(mass, axis=1)
            spread = np.median(std, axis=1)
            side = 0 if m[::2].sum() > m[1::2].sum() else 1
            hi = slice(side, None, 2)
            lo = slice(1 - side, None, 2)
            if any(e[k][2] != 1 for k in kk[lo]):
                continue
            if m[hi].min() < 1.48 * m[lo].max() or m[hi].max() > 2.75 * m[lo].min():
                continue
            if spread[hi].min() < spread[lo].max() * 1.13 or spread[hi].min() < 0.047:
                continue
            if (np.ptp(center, axis=1) > 0.096).any() or np.max(np.std(mass, axis=1) / m) > 0.154:
                continue
            for k in kk[hi]:
                a, b, _ = e[k]
                e[k] = (a, b, 2)


def read_occluded_amines(im, res):
    """Verify a short remaining stroke when NH text hides most of an edge."""
    nodes, b, L = res
    if L < 21 or len(nodes) < 26 or glyph_net() is None:
        return
    adj = [{} for _ in nodes]
    for i, j, o in b:
        adj[i][j] = adj[j][i] = o
    p = np.array([r[1:] for r in nodes])
    for i, (sym, x, y) in enumerate(nodes):
        if sym != "N" or list(adj[i].values()) != [1] or i in getattr(b, "props", {}):
            continue
        a = next(iter(adj[i]))
        if nodes[a][0] != "C":
            continue
        near = np.linalg.norm(p - p[i], axis=1)
        ends = [
            int(r)
            for r in np.flatnonzero((near > 0.89 * L) & (near < 1.36 * L))
            if r != a
            and nodes[r][0] == "C"
            and list(adj[r].values()) == [1]
            and a not in adj[r]
            and nodes[next(iter(adj[r]))][0] == "C"
        ]
        if not ends:
            continue
        left, top = max(0, round(x - 2.3 * L)), max(0, round(y - 2.3 * L))
        ink, dx, dy, h, rows = ink_labels(
            im.crop((left, top, round(x + 2.3 * L), round(y + 2.3 * L)))
        )
        if not 0.27 * L < h < 0.57 * L:
            continue
        origin = np.array([left + dx, top + dy])
        chars = [(ch, origin + [s, t]) for ch, s, t, _, _, q, c in rows if c * q > 0.56]
        if not any(ch == "N" and np.linalg.norm(u - p[i]) < 0.24 * h for ch, u in chars):
            continue
        hyd = [u for ch, u in chars if ch == "H" and 0.73 * h < np.linalg.norm(u - p[i]) < 1.4 * h]
        if len(hyd) != 1 or any(
            ch.isdigit() and np.linalg.norm(u - hyd[0]) < 1.07 * h for ch, u in chars
        ):
            continue
        chosen = []
        for j in ends:
            k = next(iter(adj[j]))
            d = p[j] - p[i]
            u = d / near[j]
            v = u[::-1] * [-1.0, 1.0]
            if (p[a] - p[i]) @ u > 0.18 * np.linalg.norm(p[a] - p[i]):
                continue
            right = p[k] - p[j]
            if not 0.15 < right @ u / max(1, np.linalg.norm(right)) < 0.81:
                continue
            toward = (hyd[0] - p[i]) / h
            if abs(toward @ v) > 0.69 or toward @ u < 0.69:
                continue
            off = np.linspace(-0.15, 0.15, 43)
            xy = (
                p[i]
                - origin
                + np.linspace(0.77, 0.94, 23)[:, None, None] * d
                + L * off[:, None] * v
            )
            pix = cv2.remap(ink, xy.astype("float32"), None, cv2.INTER_LINEAR)
            mask = pix > 96
            if pix.max(axis=1).min() < 111 or np.any(np.sum(np.diff(mask, axis=1), axis=1) != 2):
                continue
            centers = pix @ off / pix.sum(axis=1)
            if np.ptp(centers) > 0.036 or abs(centers).max() > 0.102:
                continue
            if np.max(mask.sum(axis=1)) > 17:
                continue
            chosen.append(j)
        if len(chosen) == 1:
            j = chosen[0]
            adj[i][j] = adj[j][i] = 1
            b.append((min(i, j), max(i, j), 1))
            b.review = "短键紧邻 NH 标签，请核对连接位置。"


def descreen_drawing(im):
    """Remove periodic optical screening only after measuring both lattice axes."""
    if min(im.size) < 40 or im.width * im.height > 750000:
        return
    v = 255 - np.asarray(im.convert("L"), np.float32)
    if np.count_nonzero(v > 100) < 400:
        return

    def blur(a, s):
        return cv2.GaussianBlur(a, (0, 0), s)

    residual = v - blur(v, 0.85)
    scale = np.abs(residual).sum()
    if scale < 1:
        return
    H, W = [cv2.getOptimalDFTSize(z) for z in v.shape]
    # Short padded uniform margins improve FFT efficiency.
    field = np.zeros((H, W), np.float32)
    field[: im.height, : im.width] = residual
    ft = cv2.dft(field, flags=cv2.DFT_COMPLEX_OUTPUT)
    power = cv2.magnitude(ft[:, :, 0], ft[:, :, 1]) / scale
    u, w = map(np.fft.fftfreq, (H, W))
    power[abs(u) < 0.13, :] = 0
    power[:, abs(w) < 0.13] = 0
    i, j = np.unravel_index(power.argmax(), power.shape)
    a, b = u[i], w[j]
    if min(abs(a), abs(b)) < 0.174 or max(abs(a), abs(b)) > 0.373 or abs(abs(a) - abs(b)) > 0.025:
        return
    if power[i, j] < 0.088 or power[i - 2 : i + 3, W - j - 2 : W - j + 3].max() < 0.052:
        return
    if power[i, j] < 3.6 * np.quantile(power[i - 6 : i + 7, j - 6 : j + 7], 0.65):
        return
    s = float(0.26 / abs(b))
    Y, X = np.indices(v.shape, dtype=np.float32)
    envelope = blur(v, 13 * s) + 2
    bias = np.zeros_like(v)
    # Estimate the phase locally so tiny variations in screen pitch do not
    # accumulate across a long structure.
    for x, y in [(a, b), (a, -b)]:
        angle = 2 * np.pi * (Y * float(x) + X * float(y))
        for carrier in (np.cos(angle), np.sin(angle)):
            bias += 2 * blur(v * carrier, 13 * s) / envelope * carrier
    z = v / (1 + bias.clip(-0.62, 0.77))
    base = blur(z, 0.48 * s)
    gx = cv2.Sobel(base, cv2.CV_32F, 1, 0)
    gy = cv2.Sobel(base, cv2.CV_32F, 0, 1)
    xx = blur(gx * gx, 1.73 * s)
    xy = blur(gx * gy, 1.73 * s)
    yy = blur(gy * gy, 1.73 * s)
    angle = 0.5 * np.arctan2(2 * xy, xx - yy)
    c = np.sqrt(4 * xy * xy + (xx - yy) ** 2) / (xx + yy + 5)
    nx = np.sin(angle) * s
    ny = -np.cos(angle) * s
    along = (
        sum(cv2.remap(base, X + t * nx, Y + t * ny, cv2.INTER_CUBIC) for t in (-2, -1, 0, 1, 2))
        * 0.2
    )
    out = c * along + (1 - c) * blur(z, 0.67 * s)
    pix = (out * 1.42 - blur(out, 1.65 * s) * 0.42 - 16) * 1.65
    return Image.fromarray((255 - pix.clip(0, 255)).astype("uint8")).convert("RGB")


def graph(im):
    token = _raster.set(())
    try:
        return _recognize_graph(im)
    finally:
        _raster.reset(token)


def _recognize_graph(im):
    if im.width * im.height > 32000000:
        raise ValueError("选区超过 3200 万像素，请缩小选区")
    cage = crossed_cage(im)
    if cage is not None:
        return cage
    screened = descreen_drawing(im)
    if screened is not None:
        raw = None
        try:
            raw = drawing_graph(im)
        except (RuntimeError, ValueError, cv2.error):
            pass
        try:
            result = drawing_graph(screened)
            m = Chem.MolFromMolBlock(block(*result))
            if m and len(Chem.GetMolFrags(m)) == 1 and m.GetNumHeavyAtoms() > 5:
                if raw is not None:
                    original = Chem.MolFromMolBlock(block(*raw))
                    if original is not None:
                        if Chem.MolToSmiles(m) == Chem.MolToSmiles(original):
                            return raw
                        # Smoothing can erase a narrow wedge. Keep the original
                        # configuration when the connectivity has not changed.
                        if Chem.MolToSmiles(m, False) == Chem.MolToSmiles(original, False):
                            return raw
                        if any(a.GetFormalCharge() or a.GetIsotope() for a in original.GetAtoms()):
                            return raw
                result[1].review = "图中有周期网点，预览已经去网点，请核对文字和立体键。"
                return result
        except (RuntimeError, ValueError, cv2.error):
            pass
        if raw is not None:
            return retry_disconnected(im, raw)
    return retry_disconnected(im, drawing_graph(im))


def retry_disconnected(im, res):
    """Recheck a fragmented raster once. Keep isolated ions and real mixtures."""
    n, b, L = res
    if not 7 <= len(n) < 260 or im.width * im.height > 3900000 or min(im.size) < 42:
        return res
    if any(s in ("Na", "Li", "K", "*", "Ag", "Zn", "Mg", "Ca", "Pt") for s, x, y in n):
        return res
    links = [set() for _ in n]
    for i, j, o in b:
        links[i].add(j)
        links[j].add(i)
    if any(not z for z in links):
        return res
    unseen = set(range(len(n)))
    groups = []
    while unseen:
        group = [unseen.pop()]
        for i in group:
            hits = unseen.intersection(links[i])
            group.extend(hits)
            unseen.difference_update(hits)
        groups.append(group)
    if len(groups) == 1:
        if not b.review or Chem.MolFromMolBlock(block(*res)) is not None:
            return res
    else:
        # Do not join components separated by a wide blank region.
        groups.sort(key=len, reverse=True)
        coords = np.array([a[1:] for a in n])
        primary = coords[groups[0]]
        if any(
            np.linalg.norm(coords[q, None, :] - primary[None, :, :], axis=2).min() > 1.76 * L
            for q in groups[1:]
            if len(q) > 4
        ):
            return res
        if any(getattr(b, "props", {}).get(i, (0, 0))[0] for i in range(len(n))):
            return res
    scale = 1.86 if max(im.size) < 780 else 0.77
    w, h = round(scale * im.width), round(scale * im.height)
    try:
        candidate = drawing_graph(im.resize((w, h), Image.Resampling.LANCZOS))
        pts, other, new_length = candidate
        if not 0.58 * len(n) <= len(pts) <= 1.65 * len(n):
            return res
        m = Chem.MolFromMolBlock(block(*candidate))
        if m is None or len(Chem.GetMolFrags(m)) != 1:
            return res
        # Resampling must not change the coordinate system of the user's crop.
        pts = [
            (s, (x + 0.5) * im.width / w - 0.5, (y + 0.5) * im.height / h - 0.5) for s, x, y in pts
        ]
        other.review = "原图可能有断键，已重采样识别，请核对片段和连接键。"
        return pts, other, new_length / scale
    except (RuntimeError, ValueError, cv2.error):
        return res


@lru_cache(1)
def index_net():
    from pathlib import Path

    path = Path(__file__).with_name("ocsr_indices.onnx")
    if not path.is_file():
        return None
    try:
        return cv2.dnn.readNetFromONNX(np.frombuffer(path.read_bytes(), np.uint8))
    except (OSError, cv2.error):
        return None


def numbered_groups(im, res):
    """Read R subscripts only at already detected generic group sites."""
    nodes, e, L = res
    sites = [i for i, (s, _, _) in enumerate(nodes) if s == "*"]
    if not sites or len(sites) > 40:
        return
    net = index_net()
    if net is None:
        return
    ink = 255 - _min_channel(im)
    h = type_size(ink)
    if not 0.18 * L < h < 0.92 * L:
        return
    grades = index_score_at(ink, h, [nodes[i][1:] for i in sites], net)
    if not hasattr(e, "props"):
        e.props = {}
    for i, row in zip(sites, grades):
        q, previous = e.props.get(i, (0, 0))
        number = int(row.argmax()) + 1
        if not q and row[number - 1] > 0.70:
            e.props[i] = (0, number)


def tapered_single(im, res):
    """Read short filled wedges with independent estimates at both ends."""
    n, e, L = res
    if not e or L < 12 or len(n) > 560:
        return
    adj = [{} for _ in n]
    for i, j, o in e:
        adj[i][j] = adj[j][i] = o
    marked = {i for i, c in e.stereo.values()}
    found = []
    pts = np.asarray([u[1:] for u in n])
    for i, a in enumerate(adj):
        if i in marked or n[i][0] != "C" or len(a) < 3 or max(a.values()) != 1:
            continue
        for j in a:
            if (i, j) in e.stereo or (j, i) in e.stereo:
                continue
            if n[j][0] not in ("C", "N", "H", "O", "F", "Cl"):
                continue
            if 0.75 * L < np.linalg.norm(pts[i] - pts[j]) < 1.38 * L:
                found.append((i, j))
    if not found:
        return
    ink = 255 - _min_channel(im)
    cross = np.linspace(-0.24, 0.24, 49)
    hits = {}
    for base in range(0, len(found), 96):
        candidates = found[base : base + 96]
        start, end = np.asarray(candidates).T
        d = pts[end] - pts[start]
        normal = d[:, ::-1] * [-1.0, 1.0]
        ratio = np.array([0.745 if n[k][0] == "C" else 0.435 for k in end])
        t = np.stack([np.full(len(start), 0.205), ratio], axis=1)
        xy = (
            pts[start, None, None, :]
            + d[:, None, None, :] * t[:, :, None, None]
            + normal[:, None, None, :] * cross[None, None, :, None]
        )
        tiny = cv2.remap(ink, xy.reshape(-1, 49, 2).astype("float32"), None, cv2.INTER_LINEAR)
        probe = tiny.reshape(-1, 2, 49).sum(axis=2) / 25500.0
        for t0, (i, j) in enumerate(candidates):
            first, last = probe[t0]
            if not first < 0.121 or not max(0.098, 1.38 * first) < last < 0.31:
                continue
            far = 0.815 if n[j][0] == "C" else 0.506
            along = np.linspace(0.202, far, 37)
            xy = pts[i] + d[t0] * along[:, None, None] + normal[t0] * cross[:, None]
            z = cv2.remap(ink, xy.astype("float32"), None, cv2.INTER_LINEAR)
            if z.max(axis=1).min() < 120 or z[:, [0, -1]].max() > 70:
                continue
            if (np.sum(np.diff(z > 90, axis=1), axis=1) != 2).any():
                continue
            w = z.sum(axis=1) / 25500.0
            if w[-5:].mean() < max(0.104, w[:5].mean() * 1.60, w[:5].mean() + 0.059):
                continue
            if np.corrcoef(w, along)[0, 1] < 0.947:
                continue
            axis = z @ cross / z.sum(axis=1)
            if np.max(abs(axis)) > 0.127 or np.ptp(axis) > 0.094:
                continue
            if np.std(axis - np.polyval(np.polyfit(along, axis, 1), along)) > 0.011:
                continue
            hits.setdefault(i, []).append(j)
    for i, j, o in e:
        if hits.get(i) == [j]:
            e.stereo[i, j] = (i, 1)
        elif hits.get(j) == [i]:
            e.stereo[i, j] = (j, 1)


def two_crossings(im, res):
    """Trace a through-stroke crossing two edges, one of which is double."""
    nodes, b, L = res
    if L < 20 or len(nodes) < 32:
        return
    adj = [{} for _ in nodes]
    for i, j, o in b:
        adj[i][j] = adj[j][i] = o
    avoid = {z for pair in b.stereo for z in pair} | set(getattr(b, "props", {}))
    pos = np.asarray([n[1:] for n in nodes])
    drop = set()

    def opposite(k, u, v):
        x = pos[u] - pos[k]
        y = pos[v] - pos[k]
        return x @ y < -0.983 * np.linalg.norm(x) * np.linalg.norm(y)

    def pair(k, through):
        if k in avoid or k in drop or nodes[k][0] != "C" or len(adj[k]) != 4:
            return
        if not all(0.25 * L < np.linalg.norm(pos[t] - pos[k]) < 1.17 * L for t in adj[k]):
            return
        follow = [t for t in adj[k] if t != through and opposite(k, t, through) and adj[k][t] == 1]
        if len(follow) != 1:
            return
        t = follow[0]
        a, c = [t0 for t0 in adj[k] if t0 not in (t, through)]
        if adj[k][a] != adj[k][c] or not opposite(k, a, c):
            return
        return t, (a, c, adj[k][a])

    for i, j, o in list(b):
        if o != 1 or len(adj[i]) != 4 or len(adj[j]) != 4:
            continue
        if max(sum(adj[t].values()) for t in (i, j)) <= 4:
            continue
        a = pair(i, j)
        c = pair(j, i)
        if a is None or c is None or a[1][2] + c[1][2] != 3:
            continue
        if not opposite(i, a[0], c[0]) or not opposite(j, a[0], c[0]):
            continue
        links = [a[1], c[1], (a[0], c[0], 1)]
        if any(u == v or v in adj[u] or u in drop or v in drop for u, v, o in links):
            continue
        if len({tuple(sorted((u, v))) for u, v, o in links}) != 3:
            continue
        drop.update((i, j))
        for u, v, o in links:
            b.append((min(u, v), max(u, v), o))
            adj[u][v] = adj[v][u] = o
        b.review = "同一条线穿过两条键，请核对交叉处。"
    compact_nodes(nodes, b, drop)


def short_colored_exit(im, res):
    """A label can hide most of a short bond. Check both halves by colour."""
    n, e, L = res
    if L < 28 or len(n) < 25:
        return
    adj = [{} for _ in n]
    for i, j, o in e:
        adj[i][j] = adj[j][i] = o
    p = np.array([t[1:] for t in n])
    rgb = None
    for i, (s, *_) in enumerate(n):
        if s != "C" or list(adj[i].values()) != [1]:
            continue
        d = p - p[i]
        r = np.linalg.norm(d, axis=1)
        for j in np.flatnonzero((r > 0.41 * L) & (r < 0.89 * L)):
            if j in adj[i] or n[j][0] not in ("N", "O") or list(adj[j].values()) != [1]:
                continue
            if set(adj[i]) & set(adj[j]) or j in getattr(e, "props", {}):
                continue
            other = next(iter(adj[i]))
            if d[j] @ d[other] > 0.23 * r[j] * r[other]:
                continue
            normal = d[j, ::-1] * [-1, 1] / r[j]
            cross = np.linspace(-0.058, 0.058, 23)
            xy = (
                p[i]
                + np.linspace(0.07, 0.50, 25)[:, None, None] * d[j]
                + cross[:, None] * normal * L
            )
            if rgb is None:
                rgb = np.asarray(im.convert("RGB"))
            pix = cv2.remap(rgb, xy.astype("float32"), None, cv2.INTER_LINEAR)
            dark = (pix.max(axis=2) < 152).any(axis=1)
            t = 2 if n[j][0] == "N" else 0
            color = ((pix[:, :, t] > 186) & (pix[:, :, 1] < 111)).any(axis=1)
            if not dark[:6].all() or color[-10:].sum() < 4 or np.sum(dark | color) < 22:
                continue
            ink = 255 - pix.min(axis=2)
            centers = ink @ cross / np.maximum(1, ink.sum(axis=1))
            if np.ptp(centers) > 0.051:
                continue
            e.append((min(i, int(j)), max(i, int(j)), 1))
            adj[j][i] = adj[i][j] = 1
            e.review = "彩色标签附近有短键，请核对该连接。"
            break


def compressed_carbonyl(im, res):
    """Recover a tight red O with two short rails at an amide junction."""
    nodes, edges, L = res
    if not 28 <= L <= 240 or not 12 <= len(nodes) <= 640:
        return
    adj = [{} for _ in nodes]
    for i, j, order in edges:
        adj[i][j] = adj[j][i] = order
    pts = np.array([row[1:] for row in nodes])
    for i, row in enumerate(adj):
        if nodes[i][0] != "C" or sorted(row.values()) != [1, 1]:
            continue
        if i in getattr(edges, "props", {}) or any(i in pair for pair in edges.stereo):
            continue
        if sorted(nodes[j][0] for j in row) != ["C", "N"]:
            continue
        v = pts[list(row)] - pts[i]
        lengths = np.linalg.norm(v, axis=1)
        if not (0.51 * L < min(lengths) < 0.88 * L and max(lengths) < 1.18 * L):
            continue
        lo = np.floor(pts[i] - L).astype(int)
        tile = im.crop((*lo, *(lo + round(2 * L))))
        red = cv2.inRange(np.asarray(tile.convert("RGB")), (182, 0, 0), (255, 100, 100))
        contours, tree = cv2.findContours(red, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_SIMPLE)
        for k, contour in enumerate(contours):
            hole = tree[0, k, 2]
            if hole < 0:
                continue
            x, y, w, h = cv2.boundingRect(contour)
            if not (0.23 * L < h < 0.55 * L and 0.65 * h < w < 1.1 * h):
                continue
            if not 0.24 < cv2.contourArea(contours[hole]) / (w * h) < 0.64:
                continue
            center = lo + [x + (w - 1) / 2, y + (h - 1) / 2]
            axis = center - pts[i]
            d = np.linalg.norm(axis)
            if not 0.40 * L < d < 0.82 * L or np.linalg.norm(pts - center, axis=1).min() < 0.31 * L:
                continue
            axis /= d
            if max(v @ axis / lengths) > 0.06:
                continue
            # Probe the red halves of both rails immediately before the O.
            normal = axis[::-1] * [-1, 1]
            offset = np.linspace(-0.18, 0.18, 37)
            start = center - lo - axis * (0.5 * np.linalg.norm(axis * [w, h]))
            grid = start - np.linspace(0.05, 0.13, 9)[:, None, None] * L * axis + offset[:, None] * L * normal
            stripes = cv2.remap(red, grid.astype("float32"), None, cv2.INTER_LINEAR) > 110
            paired = (stripes[:, 5:15].any(1) & stripes[:, 22:32].any(1)
                      & ~stripes[:, 16:21].any(1) & ~stripes[:, [0, -1]].any(1))
            if paired.sum() < 6:
                continue
            edges.append((i, len(nodes), 2))
            nodes.append(("O", *center))
            pts = np.vstack((pts, center))
            edges.review = "短双键紧邻氧标记，请核对羰基。"
            break


def chromatic_oxygen(im, res):
    """Recover an oxygen partly obscured by black ink on a coloured diagram."""
    n, e, L = res
    if L < 26 or len(n) < 24 or not e:
        return
    pts = np.array([row[1:] for row in n])
    a, b = np.array([(i, j) for i, j, o in e], int).T
    L = float(np.median(np.linalg.norm(pts[a] - pts[b], axis=1)))
    adj = [{} for _ in n]
    for i, j, o in e:
        adj[i][j] = adj[j][i] = o
    for i, (s, x, y) in enumerate(n):
        if s != "C" or list(adj[i].values()) != [2]:
            continue
        j = next(iter(adj[i]))
        p = np.array(n[j][1:])
        d = [x, y] - p
        l = np.linalg.norm(d)
        if not 0.46 * L < l < 0.93 * L or n[j][0] not in ("C", "P", "S"):
            continue
        mid = p + d * L / l
        lo = np.floor(mid - 0.54 * L).astype(int)
        tile = im.crop((*lo, *(lo + round(1.08 * L))))
        a = np.array(tile.convert("RGB"))
        red = ((a[:, :, 0] > 190) & (a[:, :, 1] < 87) & (a[:, :, 2] < 87)).astype("uint8")
        count, cc, stats, _ = cv2.connectedComponentsWithStats(red)
        for k, (u, v, w, h, area) in enumerate(stats[1:], 1):
            if (
                not 0.20 * L < h < 0.55 * L
                or not 0.62 * h < w < 1.12 * h
                or not 0.14 < area / (w * h) < 0.54
            ):
                continue
            c = lo + np.array([u + w * 0.5, v + h * 0.5])
            if (
                np.linalg.norm(c - mid) > 0.15 * L
                or min(np.linalg.norm(c - row[1:]) for row in n) < 0.11 * L
            ):
                continue
            sub = cc[v : v + h, u : u + w] == k
            if sub[h // 3 : 2 * h // 3, w // 3 : 2 * w // 3].any():
                continue
            yy, xx = np.where(sub)
            X = (xx + 0.5) / w - 0.5
            Y = (yy + 0.5) / h - 0.5
            if np.percentile(np.hypot(X, Y), 5) < 0.32:
                continue
            sectors = np.floor(np.arctan2(Y, X) * 6 / np.pi).astype(int) % 12
            if len(set(sectors)) < 10:
                continue
            if any(row[0] == "O" and np.linalg.norm(c - row[1:]) < 0.32 * L for row in n):
                continue
            n[i] = ("O", *c)
            e.review = "氧字母与相邻笔画重叠，请核对双键。"
            break


def separate_close_vertices(im, res):
    """Fit stroke intersections to separate nearby, overlapping branch points."""
    from itertools import combinations

    n, e, L = res
    if not 55 <= len(n) <= 480 or L < 29 or not e:
        return
    adj = [{} for _ in n]
    for k, (a, b, o) in enumerate(e):
        adj[a][b] = adj[b][a] = k
    p = np.array([row[1:] for row in n])
    src, dst = np.array([r[:2] for r in e]).T
    L = float(np.median(np.linalg.norm(p[src] - p[dst], axis=1)))
    blocked = {k for pair in e.stereo for k in pair} | set(getattr(e, "props", {}))
    centers = [
        k for k, t in enumerate(n) if t[0] == "C" and k not in blocked and len(adj[k]) in (3, 5)
    ]
    merged = [(i, None) for i in centers if len(adj[i]) == 5]
    if len(centers) > 1:
        C = p[centers]
        pairs = np.where(np.triu(np.linalg.norm(C[:, None] - C[None, :], axis=2) < 0.32 * L, 1))
        merged.extend(
            (centers[i], centers[j])
            for i, j in zip(*pairs)
            if len(adj[centers[i]]) == len(adj[centers[j]]) == 3
            and centers[j] not in adj[centers[i]]
        )
    if not merged:
        return
    ink = 255 - _min_channel(im)

    def line(mid, j):
        delta = (p[j] - mid) / L
        length = np.linalg.norm(delta)
        if not 0.68 < length < 1.39:
            return
        d = delta / length
        v = d[::-1] * [-1.0, 1.0]
        t = np.linspace(0.34, 0.63, 32)
        off = np.linspace(-0.195, 0.195, 53)
        xy = mid + L * (t[:, None, None] * d + off[:, None] * v)
        raw = cv2.remap(ink, xy.astype("float32"), None, cv2.INTER_LINEAR)
        if (raw.max(axis=1) < 107).any() or (raw[:, [0, -1]] > 55).any():
            return
        center = (raw @ off) / raw.sum(axis=1)
        m, c = np.polyfit(t, center, 1)
        if (center - m * t - c).std() > 0.008 or abs(m) > 0.42:
            return
        axis = (v - m * d) / np.hypot(m, 1)
        return axis, c / np.hypot(m, 1)

    changed = set()
    for i, j in merged:
        a = adj[i]
        b = adj[j] if j is not None else {}
        if set(a) & set(b) or ({i, j} | set(a) | set(b)) & changed:
            continue
        edges = {**a, **b}
        if any(e[k][2] > 2 for k in edges.values()):
            continue
        mid = p[i] if j is None else (p[i] + p[j]) * 0.5
        lines = {t: line(mid, t) for t in edges}
        if any(val is None for val in lines.values()):
            continue

        def fit(items):
            if sum(e[edges[t]][2] for t in items) > 4:
                return
            A = np.stack([lines[t][0] for t in items])
            y = np.array([lines[t][1] for t in items])
            point = np.linalg.lstsq(A, y, rcond=None)[0]
            error = np.max(abs(A @ point - y))
            if error > 0.024 or np.linalg.norm(point) > 0.195:
                return
            point = point * L + mid
            vec = p[list(items)] - point
            vec /= np.linalg.norm(vec, axis=1, keepdims=True)
            cos = (vec @ vec.T)[np.triu_indices(len(items), 1)]
            if max(cos) > -0.15 or min(cos) < -0.80:
                return
            return point

        matches = []
        for keep in combinations(sorted(edges), 3):
            other = set(edges) - set(keep)
            if j is not None and len(set(keep) & set(a)) < 2:
                continue
            x = fit(keep)
            y = fit(other)
            if x is None or y is None or not 0.083 * L < np.linalg.norm(x - y) < 0.32 * L:
                continue
            if j is not None and (
                np.linalg.norm(x - p[i]) > 0.143 * L or np.linalg.norm(y - p[j]) > 0.143 * L
            ):
                continue
            matches.append((x, y, keep, other))
        if len(matches) != 1:
            continue
        x, y, keep, other = matches[0]
        if j is not None and set(keep) == set(a):
            continue
        if j is None:
            j = len(n)
            n.append(("C", *y))
        n[i] = ("C", *x)
        n[j] = ("C", *y)
        for t, k in edges.items():
            v = i if t in keep else j
            if v in e[k][:2]:
                continue
            e.drawn.discard(e[k][:2])
            e[k] = (min(t, v), max(t, v), e[k][2])
        changed.update((i, j))
        e.review = "两个分支点非常接近，已按各条键线的交点拆分，请核对。"


def crossed_rails(im, res):
    """A carbon with two opposite double halves and two single halves is a crossing."""
    nodes, e, L = res
    if len(nodes) < 12 or L < 15:
        return
    adj = [{} for _ in nodes]
    for i, j, o in e:
        adj[i][j] = adj[j][i] = o
    p = np.array([t[1:] for t in nodes])
    removed = set()
    avoid = {i for pair in e.stereo for i in pair} | set(getattr(e, "props", {}))
    for i, group in enumerate(adj):
        if i in avoid or nodes[i][0] != "C" or sorted(group.values()) != [1, 1, 2, 2]:
            continue
        if removed & set(group):
            continue
        links = []
        for order in (1, 2):
            a, b = sorted(t for t, x in group.items() if x == order)
            if b in adj[a] or set(adj[a]) & set(adj[b]) != {i}:
                break
            u, v = p[a] - p[i], p[b] - p[i]
            low, high = sorted((np.linalg.norm(u), np.linalg.norm(v)))
            if low < 0.21 * L or high > 1.06 * L or u @ v > -0.968 * low * high:
                break
            links.append((a, b, order))
        if len(links) != 2:
            continue
        a, b = (p[u] - p[v] for u, v, z in links)
        if abs(a @ b) > 0.79 * np.linalg.norm(a) * np.linalg.norm(b):
            continue
        for u, v, z in links:
            e.append((u, v, z))
            adj[u][v] = adj[v][u] = z
        removed.add(i)
        e.review = "一条双键与单键相交，请核对交点和键级。"
    compact_nodes(nodes, e, removed)


def overlapped_fluorine(im, res):
    """Locate a turquoise F and its short coloured stub on top of a ring edge."""
    n, e, L = res
    if L < 28 or len(n) < 24 or not e:
        return
    adj = [{} for _ in n]
    for k, (i, j, o) in enumerate(e):
        adj[i][j] = adj[j][i] = k
    p = np.array([t[1:] for t in n])
    a, b = np.array([t[:2] for t in e]).T
    L = float(np.median(np.linalg.norm(p[a] - p[b], axis=1)))
    for v, row in enumerate(n):
        if row[0] != "C" or len(adj[v]) != 1:
            continue
        j, k = next(iter(adj[v].items()))
        if (
            e[k][2] != 1
            or e[k][:2] in e.stereo
            or not 0.45 * L < np.linalg.norm(p[j] - p[v]) < 0.79 * L
        ):
            continue
        ends = [
            i
            for i in np.flatnonzero(np.linalg.norm(p - p[v], axis=1) < 0.48 * L)
            if i != v
            and len(adj[i]) == 1
            and n[i][0] == "C"
            and e[next(iter(adj[i].values()))][2] == 2
        ]
        if len(ends) != 1:
            continue
        i = int(ends[0])
        if j in adj[i] or not 0.87 * L < np.linalg.norm(p[j] - p[i]) < 1.15 * L:
            continue
        # Demand the other five edges of an alternating ring.
        front = {i}
        for order in (2, 1, 2, 1, 2):
            front = {t for u in front for t, r in adj[u].items() if e[r][2] == order}
        if j not in front:
            continue
        lo = np.floor(p[v] - 0.59 * L).astype(int)
        ink = np.asarray(im.crop((*lo, *(lo + round(1.18 * L)))).convert("RGB"))
        cyan = ((ink[:, :, 0] < 115) & (ink[:, :, 1] > 150) & (ink[:, :, 2] > 150)).astype("uint8")
        _, cc, st, mid = cv2.connectedComponentsWithStats(cyan)
        for g, (x, y, w, h, z) in enumerate(st[1:], 1):
            if not 0.14 * L < h < 0.52 * L or not 0.38 * h < w < 0.82 * h:
                continue
            a = cc[y : y + h, x : x + w] == g
            if a[:, : max(1, w // 3)].mean(axis=0).max() < 0.84:
                continue
            if (
                a[: max(1, h // 4)].mean(axis=1).max() < 0.87
                or a[h // 3 : 2 * h // 3].mean(axis=1).max() < 0.69
            ):
                continue
            if a[-max(1, h // 4) :].mean() > 0.35:
                continue
            q = lo + np.array([x + w * 0.5, y + h * 0.5])
            if np.linalg.norm(q - p[v]) > 0.27 * L:
                continue
            stub = lo + mid[1:]
            if not any(
                t != g
                and np.linalg.norm(u - (p[i] + q) * 0.5) < 0.081 * L
                and max(st[t, 2:4]) > 0.076 * L
                for t, u in enumerate(stub, 1)
            ):
                continue
            n[v] = ("F", *q)
            e[k] = (min(i, v), max(i, v), 1)
            e.append((min(i, j), max(i, j), 1))
            e.review = "氟字母与环边重叠，请核对取代位置。"
            break


def colored_ion_marks(im, res):
    """Read isolated charge marks relative to the printed atom height."""
    n, b, L = res
    if not b or L < 24:
        return
    adj = [[] for _ in n]
    for i, j, o in b:
        adj[i].append(o)
        adj[j].append(o)
    if not hasattr(b, "props"):
        b.props = {}
    for i, (s, x, y) in enumerate(n):
        if b.props.get(i, (0, 0))[0]:
            continue
        if not ((s == "N" and sum(adj[i]) == 4) or (s == "O" and adj[i] == [1])):
            continue
        x0 = max(0, round(x - 0.61 * L))
        y0 = max(0, round(y - 0.59 * L))
        pic = np.asarray(im.crop((x0, y0, round(x + 0.97 * L), round(y + 0.51 * L))).convert("RGB"))
        ch = 2 if s == "N" else 0
        ink = ((pic[:, :, ch] > 180) & (pic[:, :, 1] < 140) & (pic[:, :, 2 - ch] < 135)).astype(
            "uint8"
        )
        if not ink.any():
            continue
        _, cc, st, _ = cv2.connectedComponentsWithStats(ink)
        boxes = [
            z
            for z in st[1:]
            if 0.12 * L < z[3] < 0.63 * L
            and 0.51 * z[3] < z[2] < 1.08 * z[3]
            and abs(z[0] + z[2] / 2 + x0 - x) < 0.097 * L
            and abs(z[1] + z[3] / 2 + y0 - y) < 0.087 * L
        ]
        if len(boxes) != 1:
            continue
        a, c, w, h, _ = boxes[0]
        for t, (u, v, f, g, area) in enumerate(st[1:], 1):
            if (
                not 0.035 * h < u - a - w < 0.39 * h
                or not 0.21 * h < f < 0.64 * h
                or not -0.06 * h < v + g * 0.5 - c < 0.40 * h
            ):
                continue
            if s == "N":
                if not 0.74 * f < g < 1.28 * f or area > 0.60 * f * g:
                    continue
                stamp = cc[v : v + g, u : u + f] == t
                if stamp.mean(axis=1).max() < 0.86 or stamp.mean(axis=0).max() < 0.86:
                    continue
            elif g > 0.29 * f or area < 0.73 * g * f:
                continue
            charge = 1 if s == "N" else -1
            b.props[i] = (charge, b.props.get(i, (0, 0))[1])
            break


def _ring_vertices_at_margin(nodes, edges, crossings, length, axis, reverse, span, offset):
    """A closed polygon can touch a crop at its outermost vertex."""
    if not len(nodes) or not len(edges):
        return False
    xy = np.asarray([(x, y) for _, x, y in nodes])
    depth = span - 1 - xy[:, axis] if reverse else xy[:, axis]
    across = xy[:, 1-axis]
    neighbors = [[] for _ in nodes]
    for a,b,_ in edges:
        neighbors[a].append(b)
        neighbors[b].append(a)
    for lo, hi in zip(crossings[::2], crossings[1::2]):
        if hi-lo > max(3, .24*length):
            return False
        distances = np.hypot(across - (lo+hi-1)/2, depth - offset)
        i = int(distances.argmin())
        if nodes[i][0] != "C" or distances[i] > max(2., .10*length) or len(neighbors[i]) != 2:
            return False
        a,b = neighbors[i]
        if min(depth[a], depth[b]) - depth[i] < .075*length:
            return False
        if (across[a]-across[i])*(across[b]-across[i]) >= 0:
            return False
        seen = {i, a}
        stack = [a]
        while stack and b not in seen:
            for j in neighbors[stack.pop()]:
                if j not in seen:
                    seen.add(j)
                    stack.append(j)
        if b not in seen:
            return False
    return True


def cut_edges(im, L, nodes=(), edges=()):
    """Detect multiple strokes ending at a crop boundary, including desktop padding."""
    w, h = im.size
    if w < 30 or h < 30:
        return False
    for box, transpose, reverse in [
        ((0, 0, w, 7), False, False),
        ((0, h - 7, w, h), False, True),
        ((0, 0, 7, h), True, False),
        ((w - 7, 0, w, h), True, True),
    ]:
        lines = np.min(np.asarray(im.crop(box).convert("RGB")), axis=2) < 150
        if transpose:
            lines = lines.T
        if reverse:
            lines = lines[::-1]
        edge = lines[0] if lines[:6].any() else lines[6]
        crossings = np.where(np.diff(np.r_[False, edge, False]))[0]
        if len(crossings) >= 4 and np.ptp(crossings) > 1.28 * L:
            if _ring_vertices_at_margin(nodes, edges, crossings, L, 0 if transpose else 1,
                                        reverse, w if transpose else h, 0 if lines[:6].any() else 6):
                continue
            # A detached printed border may break into several dark runs.
            # Require a long rule and a full-width clear strip on its inside.
            runs = crossings[1::2] - crossings[::2]
            if max(runs) > 1.6*L and runs.sum() > .70*np.ptp(crossings):
                depth = min(15, h if not transpose else w)
                if transpose:
                    band = im.crop((w-depth if reverse else 0, 0, w if reverse else depth, h))
                else:
                    band = im.crop((0, h-depth if reverse else 0, w, h if reverse else depth))
                dark = np.min(np.asarray(band.convert('RGB')),axis=2)<185
                if transpose:
                    dark = dark.T
                if reverse:
                    dark = dark[::-1]
                offset = 0 if lines[:6].any() else 6
                blank = ~dark[offset+1:offset+8].any(axis=1)
                if np.any(blank[:-1] & blank[1:]):
                    continue
            return True
    return False


def secondary_imines(im, result):
    """Recover imine stereochemistry from two straight rails and the substituent directions."""
    nodes, b, L = result
    pos = np.array([row[1:] for row in nodes])
    adj = [[] for _ in nodes]
    for a, c, o in b:
        adj[a].append(c)
        adj[c].append(a)
    ink = None
    for a, c, o in b:
        if o != 2 or (a, c) in b.drawn:
            continue
        names = sorted([nodes[a][0], nodes[c][0]])
        if names != ["C", "N"]:
            continue
        n, k = (a, c) if nodes[a][0] == "N" else (c, a)
        if len(adj[n]) != 2 or len(adj[k]) not in (2, 3):
            continue
        n2 = next(i for i in adj[n] if i != k)
        if len(adj[n2]) < 1 or nodes[n2][0] not in ("C", "N", "O"):
            continue
        d = pos[c] - pos[a]
        length = np.linalg.norm(d)
        if not 0.66 * L < length < 1.48 * L:
            continue
        u = np.array([-d[1], d[0]])

        # Reject near collinear or overlapping substituents.
        def valid(i, j):
            sides = [(pos[k] - pos[i]) @ u / length**2 for k in adj[i] if k != j]
            return all(abs(t) > 0.29 for t in sides) and (
                len(sides) == 1 or sides[0] * sides[1] < 0
            )

        if not valid(a, c) or not valid(c, a):
            continue
        if ink is None:
            ink = 255 - _min_channel(im)
        ts = np.linspace(-0.24, 0.24, 49)
        t = np.linspace(
            0.39 if nodes[a][0] == "N" else 0.24, 0.61 if nodes[c][0] == "N" else 0.76, 19
        )
        xy = (pos[a] + t[:, None, None] * d + ts[:, None] * u).astype("float32")
        signal = cv2.remap(ink, xy, None, cv2.INTER_LINEAR)
        profile = signal.mean(axis=0)
        peaks = [
            i
            for i in range(1, 48)
            if profile[i] > profile[i - 1]
            and profile[i] >= profile[i + 1]
            and profile[i] > 0.43 * max(30, profile.max())
        ]
        if len(peaks) != 2:
            continue
        i, j = peaks
        if not 0.066 < ts[j] - ts[i] < 0.225:
            continue
        valley = signal[7:12, i : j + 1].mean(axis=0).min()
        peak = min(profile[i], profile[j])
        if valley > (0.83 if length < 15 else 0.78) * peak:
            continue
        b.drawn.add((a, c))


def reread_stacked_atom(im, res):
    """Reread stacked terminal amides and isolated group-IV centres locally."""
    n, b, L = res
    if L < 18 or len(n) < 7 or glyph_net() is None:
        return
    adj = [{} for _ in n]
    for a, c, o in b:
        adj[a][c] = adj[c][a] = o
    p = np.array([u[1:] for u in n])
    for i, (sym, x, y) in enumerate(n):
        if i in getattr(b, "props", {}):
            continue
        silicon = sym == "S" and len(adj[i]) in (3, 4) and max(adj[i].values()) == 1
        terminal = sym == "C" and list(adj[i].values()) == [1]
        if not silicon and not terminal:
            continue
        if terminal:
            j = next(iter(adj[i]))
            if n[j][0] != "C" or not any(o == 2 and n[k][0] == "O" for k, o in adj[j].items()):
                continue
            if not 0.39 * L < np.linalg.norm(p[i] - p[j]) < 1.14 * L:
                continue
            # An isolated methyl has a clean neighbourhood behind its tip.
            direction = (p[i] - p[j]) / np.linalg.norm(p[i] - p[j])
            at = p[i] + 0.42 * direction * L
            region = im.crop(tuple(np.rint(np.r_[at - 0.27 * L, at + 0.27 * L]).astype(int)))
            if np.asarray(region.convert("L")).min() > 175:
                continue
        left = max(0, round(x - 1.9 * L))
        top = max(0, round(y - 1.9 * L))
        ink, dx, dy, h, rows = ink_labels(
            im.crop(
                (left, top, min(im.width, round(x + 1.9 * L)), min(im.height, round(y + 1.9 * L)))
            )
        )
        if not 0.13 * L < h < 0.66 * L:
            continue
        glyphs = [
            (t, np.array([a + dx + left, c + dy + top]), q * f) for t, a, c, w, z, q, f in rows
        ]
        if silicon:
            if any(
                t == "Si" and q > 0.76 and np.linalg.norm(xy - p[i]) < 0.40 * h
                for t, xy, q in glyphs
            ):
                n[i] = ("Si", x, y)
            continue

        def labels(t):
            return [
                xy
                for ch, xy, q in glyphs
                if ch == t and q > 0.59 and np.linalg.norm(xy - p[i]) < 0.932 * L
            ]

        H, N, num = labels("H"), labels("N"), labels("2")
        if any(len(z) != 1 for z in (H, N, num)):
            continue
        dx, dy = (num[0] - H[0]) / h
        if not 0.44 < dx < 1.26 or not 0.08 < dy < 0.68:
            continue
        delta = (N[0] - H[0]) / h
        if abs(delta[0]) > 0.87 or not 0.78 < abs(delta[1]) < 1.76:
            continue
        if min(np.linalg.norm(p - N[0], axis=1)) < 0.33 * L:
            continue
        if (N[0] - p[i]) @ direction < 0.22 * L:
            continue
        n[i] = ("N", *N[0])
        b.review = "端点附近的 H₂ 和 N 分行印刷，请核对酰胺。"


def hashed_corner(im, res):
    """Reject a spurious atom label made entirely of individual hatch strokes."""
    n, e, L = res
    if L < 18 or not e.stereo:
        return
    adj = [{} for _ in n]
    for i, j, o in e:
        adj[i][j] = adj[j][i] = o
    p = np.array([u[1:] for u in n])
    for (i, j), (a, kind) in e.stereo.items():
        t = i + j - a
        if kind != 6 or n[t][0] not in ("S", "N", "O") or t in getattr(e, "props", {}):
            continue
        if list(adj[t].values()) != [1, 1]:
            continue
        k = sum(adj[t]) - a
        if n[k][0] != "C" or n[a][0] != "C":
            continue
        d = (p[a] - p[t]) / L
        dr = np.linalg.norm(d)
        if not 0.63 < dr < 1.05:
            continue
        d /= dr
        v = d[::-1] * [-1, 1]
        lo = np.floor(p[t] - 0.72 * L).astype(int)
        pic = im.crop((*lo, *(lo + round(1.44 * L))))
        gray = np.min(np.asarray(pic.convert("RGB")), axis=2)
        _, turns, st, mid = cv2.connectedComponentsWithStats((gray < 150).astype("uint8"))
        bars = []
        for r, (x, y, w, h, z) in enumerate(st[1:], 1):
            center = (mid[r] + lo - p[t]) / L
            if not -0.17 < center @ d < 0.71 or abs(center @ v) > 0.15:
                continue
            if 0.04 < max(w, h) / L < 0.29 and z >= 2:
                xy = np.column_stack(np.where(turns[y : y + h, x : x + w] == r)[::-1])
                if np.ptp(xy @ v) < 1.51 * np.ptp(xy @ d):
                    continue
                bars.append((center @ d, np.ptp(xy @ v) / L, r))
        if len(bars) < 4:
            continue
        along, width, keys = zip(*sorted(bars))
        if along[0] > 0.039 or along[-1] < 0.35 or width[0] < max(0.127, 1.61 * width[-1]):
            continue
        if np.std(np.diff(along)) > 0.24 * np.mean(np.diff(along)):
            continue
        Y, X = np.nonzero((turns > 0) & ~np.isin(turns, keys))
        xy = lo + np.column_stack([X, Y])
        inside = np.linalg.norm(xy - p[t], axis=1) < 0.31 * L
        if inside.sum() < 4 or len(set(turns[Y[inside], X[inside]])) != 1:
            continue
        # No central letter remains after accounting for the isolated bars.
        ray = xy[inside]
        near = ray[np.linalg.norm(ray - p[t], axis=1).argmin()]
        if np.linalg.norm(near - p[t]) > 0.26 * L:
            continue
        u = p[k] - near
        u = u / max(1, np.linalg.norm(u))
        if max(abs((ray - near) @ (u[::-1] * [-1, 1]))) > 0.066 * L:
            continue
        n[t] = ("C", *map(float, near))
        e.review = "虚楔和相邻短线形成折点，请核对该处是否有元素字母。"


def marginal_strokes(im, res):
    """Exclude isolated slivers of a border or cropped panel, preserving salts."""
    n, b, L = res
    if L < 9 or len(n) < 10 or not b:
        return
    links = [set() for _ in n]
    for a, c, o in b:
        links[a].add(c)
        links[c].add(a)

    def walk(i):
        seen = {i}
        q = [i]
        for t in q:
            fresh = links[t] - seen
            q.extend(fresh)
            seen.update(fresh)
        return q

    main = walk(0)
    if len(main) == len(n):
        return
    groups = [main]
    left = set(range(len(n))) - set(main)
    while left:
        comp = walk(min(left))
        groups.append(comp)
        left.difference_update(comp)
    main = max(groups, key=len)
    if len(main) < 8 or len(main) < 0.57 * len(n):
        return
    p = np.asarray([t[1:] for t in n])
    drop = set()
    for comp in groups:
        if comp is main or not 2 <= len(comp) <= 5:
            continue
        if any(n[u][0] != "C" or u in getattr(b, "props", {}) or len(links[u]) > 2 for u in comp):
            continue
        if sum(len(links[u]) for u in comp) != 2 * (len(comp) - 1):
            continue
        pts = p[comp]
        nearest = np.linalg.norm(pts[:, None] - p[main], axis=2).min() / L
        if nearest < 0.42:
            continue
        if len(comp) > 2:
            _, _, axes = np.linalg.svd(pts - pts.mean(axis=0), full_matrices=False)
            if np.ptp(pts @ axes[1]) > 0.185 * L:
                continue
        bound = np.hstack((pts, [im.width - 1, im.height - 1] - pts))
        small = np.linalg.norm(np.ptp(pts, axis=0)) / L < 0.66
        cropped = bound.min() < 6.5 + 0.061 * L and nearest > 0.76
        border = bound.max(axis=0).min() < 6.5 + 0.14 * L
        if not (cropped or border or (small and bound.min() < 6.5 + 0.31 * L and nearest > 0.72)):
            continue
        drop.update(comp)
    if drop:
        compact_nodes(n, b, drop)
        b.review = "图边有独立短笔画，未纳入结构，请核对是否属于被裁切的片段。"


def crossed_double_strokes(im, res):
    """Recognise an X-shaped double bond and keep its configuration unspecified."""
    n, e, L = res
    if L < 11 or not e:
        return
    adj = [{} for _ in n]
    for i, j, o in e:
        adj[i][j] = adj[j][i] = o
    p = np.array([v[1:] for v in n])
    ink = None
    off = np.linspace(-0.235, 0.235, 65)
    for z, (i, j, o) in enumerate(e):
        if o != 1 or n[i][0] != n[j][0] or n[i][0] != "C" or (i, j) in e.stereo:
            continue
        if max(map(len, (adj[i], adj[j]))) != 3 or min(map(len, (adj[i], adj[j]))) < 2:
            continue
        if max(adj[i].values()) > 1 or max(adj[j].values()) > 1:
            continue
        d = p[j] - p[i]
        length = np.linalg.norm(d)
        if not 0.85 * L < length < 1.23 * L:
            continue
        if ink is None:
            ink = 255 - _min_channel(im)
        normal = d[::-1] * [-1, 1]
        t = np.linspace(0.16, 0.84, 35)
        coord = p[i] + t[:, None, None] * d + off[:, None] * normal
        sig = cv2.remap(ink, coord.astype("float32"), None, cv2.INTER_CUBIC)
        if sig.max(axis=1).min() < 64 or sig[:, [0, -1]].max() > 56:
            continue
        mass = sig.sum(axis=1).astype(float)
        center = sig @ off / mass
        if np.ptp(center) > 0.045 or np.max(abs(center)) > 0.125:
            continue
        var = np.maximum(0, sig @ (off * off) / mass - center**2)
        width = np.sqrt(var)
        # Rms width of two crossing uniform straight strokes has a squared
        # parabolic profile. Its minimum must lie inside the bond.
        fit = np.polyfit(t - 0.5, var, 2)
        if fit[0] < 0.005 or abs(fit[1] / (2 * fit[0])) > 0.109:
            continue
        pred = np.polyval(fit, t - 0.5)
        if np.std(var - pred) > 0.16 * np.ptp(pred):
            continue
        mid = slice(14, 21)
        tips = [s.mean() for s in (width[:5], width[-5:])]
        if min(tips) < max(0.042, 1.28 * width[mid].mean()) or max(tips) > 1.28 * min(tips):
            continue
        if width[mid].mean() > 0.062 or np.std(mass) / mass.mean() > 0.235:
            continue
        wings = min(mass[:5].mean(), mass[-5:].mean()) / mass[mid].mean()
        if not 0.87 < wings < 2.65:
            continue
        # Require actual, separate rails at both ends. At very low resolution
        # the two peaks can blend, but a fragment of each ridge must remain.
        peaks = []
        for indices in (range(5), range(30, 35)):
            found = 0
            for k in indices:
                profile = sig[k]
                maxima = [
                    a
                    for a in range(2, len(off) - 2)
                    if profile[a] >= profile[a - 1]
                    and profile[a] > profile[a + 1]
                    and profile[a] > max(38, profile.max() * 0.43)
                ]
                if any(
                    0.052 < off[c] - off[a] < 0.179
                    and profile[a : c + 1].min() < 0.94 * min(profile[a], profile[c])
                    for m, a in enumerate(maxima)
                    for c in maxima[m + 1 :]
                ):
                    found += 1
            peaks.append(found)
        resolved = min(peaks) >= 2
        blended = (
            11.4 < length < 21
            and min(tips) > 1.56 * width[mid].mean()
            and fit[0] > 0.012
            and np.std(var - pred) < 0.091 * np.ptp(pred)
            and np.ptp(center) < 0.029
            and max(tips) < 1.17 * min(tips)
        )
        if not resolved and not blended:
            continue
        e[z] = (i, j, 2)
        e.drawn.discard((i, j))
        adj[i][j] = adj[j][i] = 2
        e.review = "交叉的两条笔画按双键处理，几何构型未指定。"


def interrupted_ring_bonds(im, res):
    """Trace two collinear stubs up to the white gap at a projected crossing."""
    nodes, edges, nominal = res
    if len(nodes) < 6 or len(nodes) > 350 or nominal < 12 or not edges:
        return
    pos = np.asarray([p[1:] for p in nodes], dtype=float)
    neighbors = [dict() for _ in nodes]
    for i, j, order in edges:
        neighbors[i][j] = neighbors[j][i] = order
    terminals = [
        i for i, (s, *_) in enumerate(nodes) if s == "C" and list(neighbors[i].values()) == [1]
    ]
    if not terminals:
        return
    starts, ends = np.asarray([(a, b) for a, b, o in edges]).T
    stroke = pos[ends] - pos[starts]
    length = float(np.median(np.linalg.norm(stroke, axis=1)))
    if length < 15:
        return
    ink = None

    def cross(a, b):
        return a[..., 0] * b[..., 1] - a[..., 1] * b[..., 0]

    for i in terminals:
        dist = np.linalg.norm(pos - pos[i], axis=1)
        for j in np.flatnonzero((dist > 0.67 * length) & (dist < 1.38 * length)):
            if (
                nodes[j][0] != "C"
                or not 2 <= len(neighbors[j]) <= 3
                or sum(neighbors[j].values()) >= 4
                or j in neighbors[i]
            ):
                continue
            ray = pos[j] - pos[i]
            # The proposed stroke intersects exactly one existing bond away from all endpoints.
            det = cross(ray, stroke)
            valid = np.abs(det) > 0.39 * length * dist[j]
            offset = pos[starts] - pos[i]
            t = np.divide(cross(offset, stroke), det, out=np.zeros_like(det), where=valid)
            u = np.divide(cross(offset, ray), det, out=np.zeros_like(det), where=valid)
            hits = np.flatnonzero(valid & (t > 0.21) & (t < 0.79) & (u > 0.18) & (u < 0.82))
            if len(hits) != 1:
                continue
            at = t[hits[0]]
            axis = ray / dist[j]
            invalid_direction = False
            for end, direction in [(i, axis), (j, -axis)]:
                near = pos[list(neighbors[end])] - pos[end]
                if np.any(near @ direction > 0.83 * np.linalg.norm(near, axis=1)):
                    invalid_direction = True
            if invalid_direction:
                continue
            visited = {i}
            frontier = {i}
            for _ in range(9):
                frontier = {v for k in frontier for v in neighbors[k]} - visited
                visited.update(frontier)
                if j in visited or not frontier:
                    break
            if j not in visited:
                continue
            if ink is None:
                ink = 255 - _min_channel(im)
            normal = np.array([-axis[1], axis[0]])
            fraction = np.linspace(0.055, 0.945, 91)
            across = np.linspace(-0.07, 0.07, 17)
            xy = pos[i] + fraction[:, None, None] * ray + across[None, :, None] * length * normal
            patch = cv2.remap(ink, xy.astype("float32"), None, cv2.INTER_LINEAR)
            center = patch[:, 5:12].max(axis=1)
            supported = center > 85
            left = fraction < at - 0.17
            right = fraction > at + 0.17
            if (
                min(left.sum(), right.sum()) < 5
                or min(supported[left].mean(), supported[right].mean()) < 0.91
            ):
                continue
            if min(np.median(center[left]), np.median(center[right])) < 140:
                continue
            # Both white clearances must flank the foreground stroke. The
            # isolated white spans distinguish a bridge from stray parallel ink.
            blank = patch[:, 4:13].max(axis=1) < 62
            if not all(
                np.any(blank & (d * (fraction - at) > 0.024) & (d * (fraction - at) < 0.19))
                for d in (-1, 1)
            ):
                continue
            wings = patch[left | right]
            if np.mean(wings[:, [0, -1]].min(axis=1) > 85) > 0.22:
                continue
            edges.append((min(i, int(j)), max(i, int(j)), 1))
            neighbors[i][int(j)] = neighbors[j][i] = 1
            edges.review = "投影交叉处按两段对齐的笔画补全环键，请核对桥环连接。"
            break


def restore_spelled_terminals(result, features):
    """Complete an incompletely expanded terminal group from its individual printed letters."""
    nodes, edges, length = result
    ink, x0, y0, height, rows = features
    if not 3 <= height <= 0.78 * length or not 3 <= len(nodes) <= 600 or len(rows) < 3:
        return result
    patterns = {
        "HOOC": ("C", "O", "acid"),
        "COOH": ("C", "O", "acid"),
        "NHOH": ("N", "O", "amine"),
        "HOHN": ("N", "O", "amine"),
        "MeNH": ("N", "C", "amine"),
        "HNMe": ("N", "C", "amine"),
        "NHMe": ("N", "C", "amine"),
        "MeHN": ("N", "C", "amine"),
        "CH2OH": ("C", "O", "alkyl"),
        "HOH2C": ("C", "O", "alkyl"),
        "OCH3": ("O", "C", "ether"),
        "H3CO": ("O", "C", "ether"),
    }
    letters = sorted(
        (float(x + x0), float(y + y0), ch, float(w), float(conf * quality))
        for ch, x, y, w, h, conf, quality in rows
    )
    if not any(ch in ("O", "Me") and score > 0.72 for _, _, ch, _, score in letters):
        return result
    pos = np.asarray([a[1:] for a in nodes])
    neighbours = [dict() for _ in nodes]
    for i, j, order in edges:
        neighbours[i][j] = neighbours[j][i] = order
    for origin, start in enumerate(letters):
        if start[2] not in ("H", "N", "Me", "C", "O") or start[4] < 0.62:
            continue
        group = [start]
        for nxt in letters[origin + 1 :]:
            prev = group[-1]
            gap = nxt[0] - prev[0]
            if gap > max(1.95 * height, 0.5 * (prev[3] + nxt[3]) + 0.48 * height):
                break
            digit = nxt[2] in ("2", "3")
            if abs(nxt[1] - start[1]) > (0.65 if digit else 0.24) * height:
                continue
            if (
                gap < 0.31 * height
                or gap - 0.5 * (prev[3] + nxt[3]) > 0.42 * height
                or nxt[4] < (0.56 if digit else 0.65)
            ):
                break
            group.append(nxt)
            if len(group) > 5:
                break
            word = "".join(r[2] for r in group)
            spec = patterns.get(word)
            if spec is None:
                continue
            atom, missing, mode = spec
            anchor = next(q for q in group if q[2] == atom)
            if np.median([q[4] for q in group]) < 0.76:
                continue
            delta = np.linalg.norm(pos - np.array(anchor[:2]), axis=1)
            idx = int(delta.argmin())
            if (
                nodes[idx][0] != atom
                or delta[idx] > 0.50 * height
                or idx in getattr(edges, "props", {})
            ):
                continue
            adj = neighbours[idx]
            if mode == "acid":
                if sorted(adj.values()) != [1, 2] or not any(
                    nodes[k][0] == "O" and o == 2 and len(neighbours[k]) == 1
                    for k, o in adj.items()
                ):
                    continue
            elif list(adj.values()) != [1] or nodes[next(iter(adj))][0] == "H":
                continue
            directions = pos[list(adj)] - pos[idx]
            directions = directions / np.maximum(0.01, np.linalg.norm(directions, axis=1))[:, None]
            angle = np.linspace(0, 2 * np.pi, 36, endpoint=False)
            rays = np.c_[np.cos(angle), np.sin(angle)]
            pts = pos[idx] + length * rays
            clearance = (
                np.linalg.norm(pts[:, None, :] - pos[None, :, :], axis=2).min(axis=1) / length
            )
            # Prefer normal trigonal bond angles and free space in the expanded drawing.
            scores = np.minimum(clearance, 0.95) - np.abs((rays @ directions.T).max(axis=1) + 0.5)
            best = int(scores.argmax())
            if clearance[best] < 0.45:
                continue
            k = len(nodes)
            point = pts[best]
            nodes.append((missing, float(point[0]), float(point[1])))
            pos = np.vstack((pos, point))
            edges.append((idx, k, 1))
            neighbours.append({idx: 1})
            adj[k] = 1
            edges.review = "按完整的印刷缩写展开了末端基团，请核对连接位置。"
    return result


def four_coordinate_nitrogen(result, features):
    """Recover the conventional charge of a clearly labelled, four-coordinate nitrogen."""
    nodes, edges, length = result
    if not any(s == "N" for s, _, _ in nodes):
        return result
    adjacent = [[] for _ in nodes]
    for i, j, order in edges:
        adjacent[i].append((j, order))
        adjacent[j].append((i, order))
    _, dx, dy, height, letters = features
    props = getattr(edges, "props", {})
    sites = [
        i
        for i, (s, _, _) in enumerate(nodes)
        if s == "N" and i not in props and len(adjacent[i]) == 4
    ]
    if not sites:
        return result
    pos = np.array([a[1:] for a in nodes])
    labels = [
        np.array([x + dx, y + dy]) for s, x, y, _, _, q, c in letters if s == "N" and q * c > 0.68
    ]
    for i in sites:
        if not any(np.linalg.norm(pos[i] - pt) < 0.62 * height for pt in labels):
            continue
        if any(
            order != 1 or nodes[j][0] not in ("C", "N", "O", "H", "S") for j, order in adjacent[i]
        ):
            continue
        if sum(nodes[j][0] == "H" for j, _ in adjacent[i]) > 1:
            continue
        rays = pos[[j for j, _ in adjacent[i]]] - pos[i]
        dist = np.linalg.norm(rays, axis=1)
        if dist.min() < 0.53 * length or dist.max() > 1.65 * length:
            continue
        axes = rays / dist[:, None]
        if np.max((axes @ axes.T) - np.eye(4) * 2) > 0.86:
            continue
        props[i] = (1, 0)
        edges.props = props
        edges.review = "四配位氮按正一价形式电荷处理，请核对原图。"
    return result


# Condensed end groups use the first atom of the returned SMILES as the attachment.
_CHAIN_MIDDLE = {
    "CH2": "C",
    "H2C": "C",
    "CF2": "C(F)(F)",
    "F2C": "C(F)(F)",
    "NH": "N",
    "HN": "N",
    "SO2": "S(=O)(=O)",
    "O2S": "S(=O)(=O)",
    "C(=O)": "C(=O)",
    "O": "O",
    "S": "S",
    "N(CH3)": "N(C)",
    "N(Me)": "N(C)",
    "N(C2H5)": "N(CC)",
}
_CHAIN_END = {
    "CH3": "C",
    "H3C": "C",
    "Me": "C",
    "Et": "CC",
    "C2H5": "CC",
    "H5C2": "CC",
    "CF3": "C(F)(F)F",
    "F3C": "C(F)(F)F",
    "CF2H": "C(F)F",
    "CHF2": "C(F)F",
    "Ph": "c1ccccc1",
    "Bn": "Cc1ccccc1",
    "Boc": "C(=O)OC(C)(C)C",
    "BOC": "C(=O)OC(C)(C)C",
    "Ac": "C(=O)C",
    "tBu": "C(C)(C)C",
    "OH": "O",
    "HO": "O",
    "SH": "S",
    "NH2": "N",
    "H2N": "N",
    "CN": "C#N",
    "CO2H": "C(=O)O",
    "HO2C": "C(=O)O",
    "COOH": "C(=O)O",
    "HOOC": "C(=O)O",
    "CO2Et": "C(=O)OCC",
    "CO2Me": "C(=O)OC",
    "F": "F",
    "Cl": "Cl",
    "Br": "Br",
    "I": "I",
}


@lru_cache(2048)
def condensed_chain(word):
    """Parse legible linear end groups from either attachment direction."""
    import re

    if not 5 <= len(word) <= 24:
        return None
    middle = dict(_CHAIN_MIDDLE)
    for repeat in re.finditer(r"\((CH2|CF2)\)([1-9][0-9]?)", word):
        unit, count = repeat.groups()
        if 2 <= int(count) <= 24:
            middle[repeat.group()] = middle[unit] * int(count)

    def segment(text, reverse):
        result = set()
        if text in _CHAIN_END:
            result.add(_CHAIN_END[text])
        for token, fragment in middle.items():
            if reverse and text.endswith(token):
                rest = text[: -len(token)]
            elif not reverse and text.startswith(token):
                rest = text[len(token) :]
            else:
                continue
            if rest:
                result.update(fragment + s for s in segment(rest, reverse))
        return result

    found = []
    for reverse in (False, True):
        for fragment in segment(word, reverse):
            if word not in _CHAIN_END:
                found.append((fragment, reverse))
    # The printed group must identify its attachment atom unambiguously.
    return found[0] if len(found) == 1 else None


def wedge_to_printed_atom(im, res):
    """Exclude a second terminal carbon traced inside the same wedge to a printed atom."""
    nodes, bonds, length = res
    if not bonds.stereo or length < 13:
        return
    adj = [{} for _ in nodes]
    for a, b, o in bonds:
        adj[a][b] = adj[b][a] = o
    pos = np.array([q[1:] for q in nodes])
    discard = set()
    ink = None
    for pair, (center, code) in bonds.stereo.items():
        target = sum(pair) - center
        if (
            nodes[center][0] != "C"
            or nodes[target][0] not in ("N", "O", "S", "P", "F", "Cl", "Br")
            or len(adj[center]) != 4
        ):
            continue
        ray = pos[target] - pos[center]
        size = np.linalg.norm(ray)
        if not 0.68 * length < size < 1.52 * length:
            continue
        u = ray / size
        v = np.array([-u[1], u[0]])
        for stub, order in adj[center].items():
            if (
                stub == target
                or nodes[stub][0] != "C"
                or order != 1
                or len(adj[stub]) != 1
                or stub in getattr(bonds, "props", {})
            ):
                continue
            hint = bonds.stereo.get(tuple(sorted((center, stub))))
            if hint and hint != (center, code):
                continue
            delta = pos[stub] - pos[center]
            if not 0.4 < delta @ u / size < 0.90 or abs(delta @ v) > 0.195 * length:
                continue
            if ink is None:
                ink = 255 - _min_channel(im)
            t = np.linspace(0.11, 0.65, 69)
            off = np.linspace(-0.29, 0.29, 55)
            xy = pos[center] + t[:, None, None] * ray + off[:, None] * v * length
            pix = cv2.remap(ink, xy.astype("float32"), None, cv2.INTER_LINEAR)
            active = pix > max(55.0, float(np.quantile(pix, 0.965)) * 0.48)
            width = active.sum(axis=1)
            present = width > 0
            if present.sum() < 9 or np.any(active[:, [0, -1]]) or width.max() > 36:
                continue
            clean = np.count_nonzero(np.diff(active[present], axis=1), axis=1) == 2
            if clean.mean() < (0.91 if code == 1 else 0.68 if hint == (center, 6) else 0.94):
                continue
            cent = (active[present] @ off) / width[present]
            if (
                abs(np.median(cent)) > 0.083
                or np.quantile(cent, 0.98) - np.quantile(cent, 0.02) > 0.13
            ):
                continue
            if code == 1:
                first = width[(t < 0.32) & present]
                last = width[(t > 0.48) & present]
                if (
                    present.mean() < 0.8
                    or not first.size
                    or not last.size
                    or np.median(last) < 1.32 * np.median(first)
                ):
                    continue
            elif code == 6:
                marks = np.flatnonzero(present & ~np.r_[False, present[:-1]])
                if not 2 <= len(marks) <= 15 or not 0.12 < present.mean() < 0.79:
                    continue
                first = width[t < 0.32].max()
                last = width[t > 0.45].max()
                if last < max(3, 1.25 * first):
                    continue
            else:
                continue
            discard.add(stub)
            bonds.review = "同一条楔形键的宽端已连接到印刷的原子符号，请核对支链。"
    if discard:
        compact_nodes(nodes, bonds, discard)


def detached_hatch_end(im, res):
    """Separate a terminal hatch from a nearby vertex when its axis and spacing end early."""
    nodes, bonds, L = res
    if not bonds.stereo or L < 15:
        return
    adj = [set() for _ in nodes]
    pos = np.asarray([n[1:] for n in nodes])
    for i, j, o in bonds:
        adj[i].add(j)
        adj[j].add(i)
    ink = None
    for index, (i, j, o) in enumerate(bonds):
        stereo = bonds.stereo.get((i, j))
        if not stereo or stereo[1] != 6:
            continue
        a = stereo[0]
        c = i + j - a
        if nodes[a][0] != "C" or nodes[c][0] != "C" or len(adj[c]) < 3 or len(adj[a]) < 3:
            continue
        direction = pos[c] - pos[a]
        length = np.linalg.norm(direction)
        if not 0.79 * L < length < 1.88 * L:
            continue
        u = direction / length
        side = np.array([-u[1], u[0]])
        if ink is None:
            ink = 255 - _min_channel(im)
        x, y = np.maximum(0, np.floor(np.minimum(pos[a], pos[c]) - 0.39 * L)).astype(int)
        right, bottom = np.ceil(np.maximum(pos[a], pos[c]) + 0.39 * L).astype(int)
        patch = ink[y:bottom, x:right]
        _, labels, st, cent = cv2.connectedComponentsWithStats((patch > 75).astype("uint8"))
        centers = cent + [x, y]
        delta = centers - pos[a]
        ax = delta @ u
        bars = np.flatnonzero(
            (ax > 0.025 * L)
            & (ax < length - 0.06 * L)
            & (abs(delta @ side) < 0.22 * L)
            & (st[:, 4] >= 2)
            & (np.maximum(st[:, 2], st[:, 3]) < 0.41 * L)
        )
        if len(bars) < 4:
            continue
        bars = bars[np.argsort(ax[bars])]
        # Fit the repeated bar positions independently of the suspected distal vertex.
        pts = delta[bars]
        axis = pts[-1] - pts[0]
        axis /= max(np.linalg.norm(axis), 1.0)
        perpendicular = axis[::-1] * [-1.0, 1.0]
        along = pts @ axis
        deviation = pts @ perpendicular
        spacing = np.diff(along)
        pitch = np.median(spacing)
        if (
            pitch < 1.3
            or np.max(abs(spacing / pitch - 1)) > 0.42
            or np.ptp(deviation) > 0.071 * L
            or abs(deviation.mean()) > 0.054 * L
        ):
            continue
        if along[0] > 0.31 * L or along[-1] - along[0] < 0.39 * L:
            continue
        gap = (direction @ axis - along[-1]) / pitch
        offset = abs(direction @ perpendicular - deviation.mean()) / L
        if gap < 1.62 or offset < 0.065 or np.linalg.norm(pos[c] - centers[bars[-1]]) < 0.26 * L:
            continue
        widths = []
        depths = []
        for k in bars:
            x0, y0, w, h, _ = st[k]
            yy, xx = np.where(labels[y0 : y0 + h, x0 : x0 + w] == k)
            coords = np.column_stack((xx, yy))
            widths.append(np.ptp(coords @ perpendicular) + 1)
            depths.append(np.ptp(coords @ axis) + 1)
        if widths[-1] < max(0.11 * L, 1.56 * widths[0]) or np.mean(widths[-2:]) < 1.3 * np.mean(
            depths[-2:]
        ):
            continue
        if np.corrcoef(along, widths)[0, 1] < 0.78:
            continue
        # Inspect the blank area following the final bar along its own centreline.
        target = centers[bars[-1]]
        t = np.linspace(0.58 * pitch, min(1.40 * pitch, 0.22 * L), 13)
        coords = (
            target
            + t[:, None, None] * axis
            + np.linspace(-0.039, 0.039, 9)[:, None] * L * perpendicular
        )
        if cv2.remap(ink, coords.astype("float32"), None, cv2.INTER_LINEAR).max() > 70:
            continue
        # A displaced terminal stub on a folded chain must not disconnect the molecule.
        seen = {a}
        todo = [a]
        for k in todo:
            for v in adj[k] - seen:
                if k == a and v == c:
                    continue
                seen.add(v)
                todo.append(v)
        if c not in seen:
            continue
        dest = len(nodes)
        nodes.append(("C", *map(float, target)))
        bonds[index] = (a, dest, 1)
        bonds.stereo.pop((i, j))
        bonds.stereo[a, dest] = (a, 6)
        adj[a].discard(c)
        adj[c].discard(a)
        bonds.review = "虚楔键末端与附近顶点之间可见空白，请核对支链。"


def overlaid_vertex(im, res):
    """Trace a short straight bond through a projected, overvalent carbon vertex."""
    import itertools

    nodes, bonds, L = res
    if L < 10 or not bonds or len(nodes) > 650:
        return
    adj = [{} for _ in nodes]
    for a, b, o in bonds:
        adj[a][b] = adj[b][a] = o
    pos = np.asarray([v[1:] for v in nodes], float)
    ink = None
    for k, around in enumerate(adj):
        if nodes[k][0] != "C" or len(around) < 5 or not 5 <= sum(around.values()) <= 6:
            continue
        short = [
            a
            for a, o in around.items()
            if o == 1 and nodes[a][0] == "C" and tuple(sorted((a, k))) not in bonds.stereo
        ]
        options = []
        for a, b in itertools.combinations(short, 2):
            if b in adj[a] or min(len(adj[a]), len(adj[b])) < 2:
                continue
            u = pos[a] - pos[k]
            v = pos[b] - pos[k]
            p, q = np.linalg.norm(u), np.linalg.norm(v)
            if not 0.21 * L < min(p, q) <= max(p, q) < 0.82 * L or not 0.72 * L < p + q < 1.32 * L:
                continue
            if u @ v > -0.968 * p * q:
                continue
            options.append((a, b))
        if len(options) != 1:
            continue
        a, b = options[0]
        ray = pos[b] - pos[a]
        dist = np.linalg.norm(ray)
        off = np.array([-ray[1], ray[0]]) / dist
        if ink is None:
            ink = 255 - _min_channel(im)
        at = np.linspace(0.085, 0.915, 55)
        d = np.linspace(-0.095, 0.095, 25)
        coords = pos[a] + at[:, None, None] * ray + d[:, None] * off * L
        pix = cv2.remap(ink, coords.astype("float32"), None, cv2.INTER_LINEAR)
        # Both portions must carry ink on the same axis, including both
        # sides of the crossing. An offset interior rail is insufficient.
        center = pix[:, 9:16].max(axis=1)
        if (center > 100).mean() < 0.94 or np.quantile(center, 0.12) < 129:
            continue
        outer = np.linalg.norm(pos[a] + at[:, None] * ray - pos[k], axis=1) > 0.16 * L
        if (pix[outer][:, [0, -1]].max(axis=1) < 84).mean() < 0.69:
            continue
        pairs = {tuple(sorted((k, a))), tuple(sorted((k, b)))}
        bonds[:] = [item for item in bonds if tuple(sorted(item[:2])) not in pairs]
        bonds.drawn.difference_update(pairs)
        bonds.append((min(a, b), max(a, b), 1))
        adj[a][b] = adj[b][a] = 1
        for end in (a, b):
            del adj[k][end], adj[end][k]
        bonds.review = "投影重叠处的直线按穿过该顶点的独立键处理，请核对连接。"


def colored_bond_ends(im, res):
    """Use the colour transition along a bond to separate a carbon from overlapping text."""
    nodes, edges, L = res
    if L < 18 or len(nodes) > 620:
        return
    adj = [{} for _ in nodes]
    for k, (a, b, o) in enumerate(edges):
        adj[a][b] = adj[b][a] = k
    pos = np.asarray([n[1:] for n in nodes], float)
    contacts = {}
    for n, (s, _, _) in enumerate(nodes):
        if s != "N" or len(adj[n]) < 3:
            continue
        if not any(nodes[m][0] in ("O", "N") for m in adj[n]):
            continue
        distance = np.linalg.norm(pos - pos[n], axis=1)
        close = [
            int(j)
            for j in np.flatnonzero((distance > 0.12 * L) & (distance < 0.53 * L))
            if nodes[j][0] == "C" and j not in adj[n]
        ]
        if close:
            contacts[n] = close
    if not contacts:
        return
    rgb = np.asarray(im.convert("RGB")).astype("int16")
    if np.max(rgb.max(axis=2) - rgb.min(axis=2)) < 100:
        return
    black = (255 - rgb.max(axis=2)).astype("uint8")
    red = (rgb[:, :, 0] - np.maximum(rgb[:, :, 1], rgb[:, :, 2])).clip(0).astype("uint8")
    blue = (rgb[:, :, 2] - np.maximum(rgb[:, :, 0], rgb[:, :, 1])).clip(0).astype("uint8")
    transverse = np.linspace(-0.245, 0.245, 61)
    ts = np.r_[np.linspace(0.24, 0.49, 19), np.linspace(0.60, 0.88, 21)]

    def lines(row, order):
        active = row > 81
        runs = np.flatnonzero(np.diff(np.r_[False, active, False])).reshape(-1, 2)
        mark = [
            transverse[a:b].mean()
            for a, b in runs
            if a > 0 and b < len(active) and 1 <= b - a <= 12
        ]
        if order == 1:
            return [(c, 0.0) for c in mark]
        return [
            ((a + b) * 0.5, b - a)
            for j, a in enumerate(mark)
            for b in mark[j + 1 :]
            if 0.073 < b - a < 0.233
        ]

    def supports(i, c, order, color):
        ray = pos[c] - pos[i]
        length = np.linalg.norm(ray)
        if not 0.71 * L < length < 1.44 * L:
            return False
        side = ray[::-1] * [-1.0, 1.0] / length
        grid = (pos[i] + ts[:, None, None] * ray + transverse[:, None] * L * side).astype("float32")
        dye = cv2.remap(color, grid[:19], None, cv2.INTER_LINEAR)
        neutral = cv2.remap(black, grid[19:], None, cv2.INTER_LINEAR)
        picks = []
        for j, line in enumerate(dye):
            candidates = lines(line, order)
            if candidates:
                center, gap = min(candidates, key=lambda z: abs(z[0]))
                if abs(center) < 0.13:
                    picks.append((ts[j], center, gap))
        if len(picks) < 13:
            return False
        t, center, gap = np.array(picks).T
        slope, intercept = np.polyfit(t, center, 1)
        if (
            abs(slope + intercept) > 0.14
            or np.std(center - (slope * t + intercept)) > 0.023
            or np.std(gap) > 0.022
        ):
            return False
        width = float(np.median(gap))
        good = sum(
            any(
                abs(pos0 - (slope * u + intercept)) < 0.043 and abs(w - width) < 0.046
                for pos0, w in lines(row, order)
            )
            for u, row in zip(ts[19:], neutral)
        )
        return good >= 10

    for marker, candidates in contacts.items():
        initial = list(adj[marker])
        for i in sorted(initial, key=lambda a: nodes[a][0] != "O"):
            if i not in adj[marker]:
                continue
            k = adj[marker][i]
            a, b, old_order = edges[k]
            s = nodes[i][0]
            overloaded = (
                old_order == 2 and s == "O" and sum(edges[x][2] for x in adj[marker].values()) > 4
            )
            if (old_order != 1 and not overloaded) or (a, b) in edges.stereo or s not in ("O", "N"):
                continue
            order = 2 if s == "O" else 1
            if s == "O" and (len(adj[i]) != 1 or i in getattr(edges, "props", {})):
                continue
            if s == "N" and len(adj[i]) > 2:
                continue
            choices = [
                c
                for c in candidates
                if c not in adj[i]
                and sum(edges[k][2] for k in adj[c].values()) + order <= 4
                and supports(i, c, order, red if s == "O" else blue)
            ]
            if len(choices) != 1:
                continue
            c = choices[0]
            edges[k] = (min(i, c), max(i, c), order)
            del adj[marker][i], adj[i][marker]
            adj[c][i] = adj[i][c] = k
            edges.drawn.discard((a, b))
            edges.review = "彩色键线由原子符号的颜色过渡到黑色，请核对重叠处的连接。"


def hydrogen_letter_ends(features, res):
    """Remove terminal branch candidates ending in the strokes of a vertically stacked NH or OH label."""
    nodes, edges, L = res
    ink, dx, dy, h, letters = features
    hydrogens = [r for r in letters if r[0] == "H" and r[-1] * r[-2] > 0.70]
    if not hydrogens or h < 3.5:
        return
    pos = np.array([v[1:] for v in nodes]) - np.array([dx, dy])
    adj = [{} for _ in nodes]
    for a, b, o in edges:
        adj[a][b] = adj[b][a] = o
    drop = set()
    for j, (s, *_) in enumerate(nodes):
        if s != "C" or len(adj[j]) != 1 or j in getattr(edges, "props", {}):
            continue
        k = next(iter(adj[j]))
        owner = nodes[k][0]
        if (
            owner not in ("O", "N", "S")
            or adj[j][k] != 1
            or len(adj[k]) < 2
            or tuple(sorted((j, k))) in edges.stereo
        ):
            continue
        a = pos[k]
        d = pos[j] - a
        length = np.linalg.norm(d)
        if not 0.35 * L < length < 1.20 * L or not 0.80 * h < length < 2.55 * h:
            continue
        if not any(
            t[0] == owner and t[-1] * t[-2] > 0.64 and np.linalg.norm(a - t[1:3]) < 0.42 * h
            for t in letters
        ):
            continue
        u = d / length
        side = np.array([-u[1], u[0]])
        for _, x, y, w, z, *_ in hydrogens:
            p = np.array([x, y])
            v = p - a
            if abs(v[0]) > 0.43 * h or abs(v[1]) < 0.58 * h:
                continue
            if (
                not 0.62 * h < np.linalg.norm(v) < 1.73 * h
                or not 0.32 < v @ u / length < 1.17
                or abs(v @ side) > 0.53 * h
            ):
                continue
            if (
                abs((pos[j] - p)[0]) > 0.5 * w + 0.45 * h
                or abs((pos[j] - p)[1]) > 0.5 * z + 0.45 * h
            ):
                continue
            # Exclude bonds going to another explicit carbon or a second heteroatom label.
            if any(
                t[0] in ("C", "N", "O", "F", "P", "S", "Cl", "Br", "R")
                and t[-1] * t[-2] > 0.57
                and np.linalg.norm(pos[j] - t[1:3]) < 0.81 * h
                for t in letters
            ):
                continue
            # A real segment emerging past H has a directional line. Test the region
            # beyond the printed H rectangle for a continuous run directed at the tip.
            t = np.linspace(0.39, 1.14, 42)
            off = np.linspace(-0.08, 0.08, 5)
            xy = a + t[:, None, None] * d + off[:, None] * side * h
            pix = cv2.remap(ink, xy.astype("float32"), None, cv2.INTER_LINEAR).max(axis=1)
            outside = (abs(xy[:, 2, 0] - x) > w * 0.5 + 0.11 * h) | (
                abs(xy[:, 2, 1] - y) > z * 0.5 + 0.11 * h
            )
            after = (t * length) > v @ u
            if np.count_nonzero(outside & after & (pix > 85)) > 4:
                continue
            drop.add(j)
    if drop:
        compact_nodes(nodes, edges, drop)


def index_letter_strokes(im, res):
    """Exclude a terminal segment traced through the printed digits beside an R group."""
    nodes, edges, L = res
    sites = [i for i, n in enumerate(nodes) if n[0] == "*"]
    if not sites or L < 9:
        return
    adj = [{} for _ in nodes]
    for a, b, o in edges:
        adj[a][b] = adj[b][a] = o
    pos = np.array([v[1:] for v in nodes])
    ink = None
    drop = set()
    for i in sites:
        if len(adj[i]) != 2:
            continue
        for k, o in adj[i].items():
            if (
                nodes[k][0] != "C"
                or len(adj[k]) != 1
                or k in getattr(edges, "props", {})
                or tuple(sorted((i, k))) in edges.stereo
            ):
                continue
            if o not in (1, 2):
                continue
            (other,) = adj[i].keys() - {k}
            if adj[i][other] != 1:
                continue
            dx, dy = pos[k] - pos[i]
            if not 0.25 * L < dx < 0.75 * L or abs(dy) > 0.37 * L:
                continue
            if not getattr(edges, "props", {}).get(i, (0, 0))[1]:
                continue
            if ink is None:
                ink = 255 - _min_channel(im)
                h = type_size(ink)
            if (
                h < 3.7
                or not 0.18 * L < h < 0.62 * L
                or not 0.77 * h < dx < 2.20 * h
                or not 0.17 * h < abs(dy) < 0.91 * h
            ):
                continue
            # Superscripts and subscripts occupy a compact, detached run above or below the R.
            x, y = pos[i]
            ox, oy = int(np.floor(x - 1.1 * h)), int(np.floor(y - 1.7 * h))
            right, bot = int(np.ceil(x + 2.85 * h)), int(np.ceil(y + 1.7 * h))
            if ox < 0 or oy < 0 or right > ink.shape[1] or bot > ink.shape[0]:
                continue
            roi = ink[oy:bot, ox:right]
            wt = roi.max()
            if wt < 70:
                continue
            cc, lab, st, centers = cv2.connectedComponentsWithStats(
                (roi > max(28, 0.38 * wt)).astype("uint8")
            )
            ctr = centers + [ox, oy]
            near = [
                v
                for v in range(1, cc)
                if 0.43 * h < ctr[v, 0] - x < 2.39 * h and abs(ctr[v, 1] - y - dy) < 0.67 * h
            ]
            if not near:
                continue
            mask = np.isin(lab, near)
            yy, xx = np.nonzero(mask)
            xx = xx + ox
            yy = yy + oy
            if np.ptp(yy) + 1 > 1.15 * h or np.ptp(xx) + 1 > 1.98 * h:
                continue
            if not (
                xx.min() - 0.33 * h <= x + dx <= xx.max() + 0.37 * h
                and yy.min() - 0.43 * h <= y + dy <= yy.max() + 0.43 * h
            ):
                continue
            if (np.median(yy) - y) * np.sign(dy) < 0.16 * h:
                continue
            # A single elongated line leading past the printed index is a separate bond.
            if any(
                st[v, 2] > 1.84 * h or st[v, 3] > 1.00 * h or st[v, 4] > 1.12 * h * h for v in near
            ):
                continue
            drop.add(k)
    if drop:
        compact_nodes(nodes, edges, drop)


def extended_silicon_oxygen_bonds(im, res):
    """Trace long, uninterrupted Si–O strokes between two labelled coordination sites."""
    nodes, edges, L = res
    if L < 13 or not any(s == "Si" for s, _, _ in nodes):
        return
    adj = [{} for _ in nodes]
    for a, b, o in edges:
        adj[a][b] = adj[b][a] = o
    props = getattr(edges, "props", {})
    oxy = [
        i
        for i, (s, *_) in enumerate(nodes)
        if s == "O" and len(adj[i]) == 1 and sum(adj[i].values()) == 1 and i not in props
    ]
    silicon = [
        i
        for i, (s, *_) in enumerate(nodes)
        if s == "Si" and len(adj[i]) == 3 and sum(adj[i].values()) == 3 and i not in props
    ]
    if not oxy or not silicon:
        return
    pos = np.array([a[1:] for a in nodes], float)
    ink = None
    choices = []
    for i in silicon:
        for j in oxy:
            if j in adj[i]:
                continue
            delta = pos[j] - pos[i]
            length = np.linalg.norm(delta)
            if not 1.33 * L < length < 3.85 * L:
                continue
            u = delta / length
            v = u[::-1] * [-1.0, 1.0]
            t = (pos - pos[i]) @ u
            off = np.abs((pos - pos[i]) @ v)
            if np.any((t > 0.21 * L) & (t < length - 0.21 * L) & (off < 0.22 * L)):
                continue
            if ink is None:
                ink = 255 - _min_channel(im)
            count = max(34, min(140, round(length * 0.82)))
            along = np.linspace(
                max(0.12, 0.42 * L / length), min(0.88, 1 - 0.40 * L / length), count
            )
            offsets = np.linspace(-0.16, 0.16, 45)
            xy = pos[i] + along[:, None, None] * delta + offsets[:, None] * v * L
            pixels = cv2.remap(ink, xy.astype("float32"), None, cv2.INTER_LINEAR)
            active = pixels > max(48.0, 0.42 * float(pixels.max()))
            sizes = active.sum(1)
            hit = sizes > 0
            single = (
                hit
                & ~active[:, [0, -1]].any(1)
                & (np.count_nonzero(np.diff(active, axis=1), axis=1) == 2)
            )
            if hit.mean() < 0.967 or single.mean() < 0.71 or np.median(sizes[single]) > 15:
                continue
            centers = (active[single] @ offsets) / sizes[single]
            fit = np.polyfit(along[single], centers, 1)
            err = np.abs(centers - np.polyval(fit, along[single]))
            ridge = np.abs(offsets[None, :] - np.polyval(fit, along)[:, None]) < (0.026 + 0.75 / L)
            if (ridge & active).any(1).mean() < 0.972:
                continue
            if (
                np.quantile(err, 0.95) > 0.023 + 0.55 / L
                or np.max(np.abs(np.polyval(fit, [0, 1]))) > 0.132
            ):
                continue
            choices.append((float(np.mean(err) + (1 - hit.mean())), i, j))
    for _, i, j in sorted(choices):
        if len(adj[i]) != 3 or len(adj[j]) != 1:
            continue
        a, b = sorted((i, j))
        edges.append((a, b, 1))
        adj[i][j] = adj[j][i] = 1
        edges.review = "两端印刷的 Si 与 O 之间存在连续长直线，请核对硅氧键。"


def separated_amide_labels(im, res, read_labels=None):
    """Follow a short third stroke from a trigonal carbon up to the gap before a serif N."""
    nodes, edges, L = res
    if L < 13 or len(nodes) > 650:
        return
    adj = [{} for _ in nodes]
    for a, b, o in edges:
        adj[a][b] = adj[b][a] = o
    cs = [
        i
        for i, (s, *_) in enumerate(nodes)
        if s == "C" and len(adj[i]) == 2 and sorted(adj[i].values()) == [1, 2]
    ]
    ns = [
        i
        for i, (s, *_) in enumerate(nodes)
        if s == "N"
        and 1 <= len(adj[i]) <= 2
        and sum(adj[i].values()) == len(adj[i])
        and i not in getattr(edges, "props", {})
    ]
    if not cs or not ns:
        return
    pos = np.array([n[1:] for n in nodes])
    ink = None
    printed = None
    choices = []
    for j in ns:
        for i in cs:
            if j in adj[i]:
                continue
            d = pos[j] - pos[i]
            size = np.linalg.norm(d)
            if not 0.76 * L < size < 1.31 * L:
                continue
            u = d / size
            v = u[::-1] * [-1.0, 1.0]
            dif = pos[list(adj[i])] - pos[i]
            cos = dif @ u / np.linalg.norm(dif, axis=1)
            if np.max(cos) > -0.19 or np.min(cos) < -0.89:
                continue
            dif = pos[list(adj[j])] - pos[j]
            if np.max(dif @ (-u) / np.linalg.norm(dif, axis=1)) > 0.62:
                continue
            along = (pos - pos[i]) @ u
            off = np.abs((pos - pos[i]) @ v)
            if np.any((along > 0.18 * L) & (along < size - 0.18 * L) & (off < 0.22 * L)):
                continue
            if ink is None:
                ink = 255 - _min_channel(im)
            t = np.linspace(0.08, 0.82, 67)
            delta = np.linspace(-0.138, 0.138, 35)
            q = pos[i] + t[:, None, None] * d + delta[:, None] * v * L
            pix = cv2.remap(ink, q.astype("float32"), None, cv2.INTER_LINEAR)
            active = pix > max(50, 0.45 * float(pix.max()))
            w = active.sum(1)
            hit = active[:, 13:22].any(1)
            empty = np.flatnonzero(~hit)
            if not len(empty):
                continue
            end = empty[0]
            if not 0.26 < t[end] < 0.65 or np.count_nonzero(~hit[end : end + 10]) < 6:
                continue
            core = (t > 0.14) & (t < t[end] - 0.018)
            if core.sum() < 7 or np.any(w[core] < 1) or np.median(w[core]) > 16:
                continue
            if (np.count_nonzero(np.diff(active[core], axis=1), axis=1) == 2).mean() < 0.87:
                continue
            centers = (active[core] @ delta) / w[core]
            if max(abs(centers)) > 0.077 or np.ptp(centers) > 0.077:
                continue
            if printed is None:
                _, x0, y0, h, letters = read_labels() if read_labels is not None else ink_labels(im)
                printed = [
                    (np.array([x + x0, y + y0]), w, z)
                    for tag, x, y, w, z, c, p in letters
                    if tag == "N" and c * p > 0.62
                ]
            near = [r for r in printed if np.linalg.norm(pos[j] - r[0]) < 0.22 * L]
            if not near:
                continue
            xy, w0, h0 = min(near, key=lambda r: np.linalg.norm(pos[j] - r[0]))
            # Estimate the nearest face of the glyph along the putative bond.
            face = min(w0 / max(0.02, 2 * abs(u[0])), h0 / max(0.02, 2 * abs(u[1])))
            gap = ((xy - pos[i]) @ u - face) - t[end] * size
            if not -0.11 * L < gap < 0.36 * L:
                continue
            choices.append((max(0.0, gap) / L + np.mean(abs(centers)), i, j))
    for _, i, j in sorted(choices):
        if len(adj[i]) != 2 or sum(adj[j].values()) >= 3:
            continue
        a, b = sorted((i, j))
        edges.append((a, b, 1))
        adj[i][j] = adj[j][i] = 1
        edges.review = "羰基或烯碳的末端笔画指向氮字形，请核对连接。"


def stacked_nh_connections(im, res, read_labels=None):
    """Join a chain kink to the far side of a vertically printed NH when a bond stroke is visible."""
    nodes, bonds, L = res
    if L < 11 or not any(s == "N" for s, _, _ in nodes):
        return
    adj = [{} for _ in nodes]
    for a, b, o in bonds:
        adj[a][b] = adj[b][a] = o
    P = np.asarray([r[1:] for r in nodes], float)
    ns = [
        i
        for i, (s, *_) in enumerate(nodes)
        if s == "N"
        and 1 <= len(adj[i]) <= 2
        and sum(adj[i].values()) == len(adj[i])
        and i not in getattr(bonds, "props", {})
    ]
    cs = np.array(
        [
            i
            for i, (s, *_) in enumerate(nodes)
            if s == "C"
            and len(adj[i]) == 1
            and sum(adj[i].values()) == 1
            and i not in getattr(bonds, "props", {})
        ],
        int,
    )
    if not ns or not len(cs):
        return
    letters = None
    choices = []
    for j in ns:
        ray = P[cs] - P[j]
        can = cs[
            (abs(ray[:, 0]) < 0.28 * L) & (abs(ray[:, 1]) > 0.74 * L) & (abs(ray[:, 1]) < 1.68 * L)
        ]
        if not len(can):
            continue
        if letters is None:
            _, x0, y0, h, letters = read_labels() if read_labels is not None else ink_labels(im)
            if not 0.18 * L < h < 0.87 * L:
                return
            raw = 255 - _min_channel(im)
            tags = [
                (s, np.array([x + x0, y + y0]), w, z)
                for s, x, y, w, z, q, c in letters
                if q * c > 0.63
            ]
        if not any(t == "N" and np.linalg.norm(p - P[j]) < 0.40 * h for t, p, w, z in tags):
            continue
        for tag, at, w, z in tags:
            if (
                tag != "H"
                or abs(at[0] - P[j, 0]) > 0.36 * h
                or not 0.67 * h < abs(at[1] - P[j, 1]) < 1.69 * h
            ):
                continue
            sign = np.sign(at[1] - P[j, 1])
            if any(
                t.isdigit()
                and -0.16 * h < (p[0] - at[0]) < 1.45 * h
                and abs(p[1] - at[1]) < 0.97 * h
                for t, p, _, _ in tags
            ):
                continue
            for i0 in can:
                i = int(i0)
                if i in adj[j] or abs(P[i, 0] - at[0]) > 0.49 * h:
                    continue
                span = sign * (P[i, 1] - at[1]) - z * 0.5
                if not 0.45 * h < span < 1.63 * h:
                    continue
                k = next(iter(adj[i]))
                d = P[k] - P[i]
                v = P[j] - P[i]
                angle = (d @ v) / (np.linalg.norm(d) * np.linalg.norm(v))
                if not -0.93 < angle < 0.09:
                    continue
                if any(
                    (P[q] - P[j]) @ v < -0.69 * np.linalg.norm(P[q] - P[j]) * np.linalg.norm(v)
                    for q in adj[j]
                ):
                    continue
                t = np.linspace(0.025, 0.99, 41)
                off = np.linspace(-0.37, 0.37, 29)
                xy = np.empty((len(t), len(off), 2), "float32")
                xy[:, :, 0] = at[0] + off[None, :] * h
                xy[:, :, 1] = at[1] + sign * (z * 0.5 + t[:, None] * span)
                pix = cv2.remap(raw, xy, None, cv2.INTER_LINEAR)
                active = pix > max(52, 0.44 * float(pix.max()))
                widths = active.sum(1)
                hit = widths > 0
                late = (t > 0.56) & (t < 0.90)
                if (
                    hit[late].mean() < 0.94
                    or np.any(active[late][:, [0, -1]])
                    or np.median(widths[late]) > 14
                ):
                    continue
                if (np.count_nonzero(np.diff(active[late], axis=1), axis=1) == 2).mean() < 0.92:
                    continue
                pos = (active[late] @ off) / np.maximum(1, widths[late])
                if np.ptp(pos) > 0.165 or abs(np.median(pos)) > 0.24:
                    continue
                gap = ~hit[t < 0.54]
                if gap.sum() < 3:
                    continue
                if np.count_nonzero(hit[late]) * 0.026 * span < 0.105 * h:
                    continue
                choices.append((abs(float(np.median(pos))), i, j))
    for _, i, j in sorted(choices):
        if len(adj[i]) != 1 or sum(adj[j].values()) >= 3 or i in adj[j]:
            continue
        a, b = sorted((i, j))
        bonds.append((a, b, 1))
        adj[i][j] = adj[j][i] = 1
        bonds.review = "竖排 NH 的 H 外侧有连接支链的短键，请核对氮原子的连接。"


def reconnect_nitrogen_labels(im, res):
    if not any(s == "N" for s, _, _ in res[0]):
        return

    @lru_cache(1)
    def labels():
        return ink_labels(im)

    separated_amide_labels(im, res, labels)
    stacked_nh_connections(im, res, labels)


def split_hatch_targets(im, res):
    """A terminal hatched bond can align with a more distant ring vertex."""
    nodes, edges, L = res
    if L < 15 or len(edges.stereo) < 2:
        return
    adj = [set() for _ in nodes]
    for a, b, o in edges:
        adj[a].add(b)
        adj[b].add(a)
    by_tip = {}
    for (a, b), (tip, code) in edges.stereo.items():
        if code == 6:
            by_tip.setdefault(tip, []).append(a + b - tip)
    p = np.asarray([n[1:] for n in nodes])
    ink = None
    for tip, targets in by_tip.items():
        if len(targets) != 2 or nodes[tip][0] != "C":
            continue
        close, far = sorted(targets, key=lambda k: np.linalg.norm(p[k] - p[tip]))
        if len(adj[close]) != 1 or len(adj[far]) < 2 or any(nodes[i][0] != "C" for i in targets):
            continue
        a = p[close] - p[tip]
        b = p[far] - p[tip]
        length = np.linalg.norm(a)
        u = a / length
        side = u[::-1] * [-1, 1]
        if (
            not 0.70 * L < length < 1.28 * L
            or not 0.25 * L < (b - a) @ u < 0.90 * L
            or abs(b @ side) > 0.15 * L
        ):
            continue
        if ink is None:
            ink = 255 - _min_channel(im)
        coords = (
            p[tip]
            + np.linspace(0.04, 1.13, 160)[:, None, None] * a
            + np.linspace(-0.13, 0.13, 19)[:, None] * side * L
        )
        signal = cv2.remap(ink, coords.astype("float32"), None, cv2.INTER_LINEAR) > 74
        seen = signal.any(1)
        starts = np.flatnonzero(seen & ~np.r_[False, seen[:-1]])
        if not 4 <= len(starts) <= 15 or np.ptp(np.diff(starts)) > max(
            4, 0.40 * np.median(np.diff(starts))
        ):
            continue
        last_bar = 0.04 + 1.09 * np.flatnonzero(seen)[-1] / (len(seen) - 1)
        if not 0.81 < last_bar < 1.09:
            continue
        coords = (
            p[close]
            + np.linspace(0.15, 0.76, 35)[:, None, None] * (p[far] - p[close])
            + np.linspace(-0.065, 0.065, 11)[:, None] * side * L
        )
        if cv2.remap(ink, coords.astype("float32"), None, cv2.INTER_LINEAR).max() > 65:
            continue
        # The remaining graph must already join the distant vertex by another route.
        seen = {tip}
        todo = [tip]
        for k in todo:
            for j in adj[k] - seen:
                if k == tip and j == far:
                    continue
                seen.add(j)
                todo.append(j)
        if far not in seen:
            continue
        key = tuple(sorted((tip, far)))
        if (*key, 1) not in edges:
            continue
        edges.remove((*key, 1))
        edges.stereo.pop(key)
        edges.drawn.discard(key)
        adj[tip].remove(far)
        adj[far].remove(tip)
        edges.review = "虚楔键的最后一道横线与较远的顶点之间留有空白，请核对。"


def ring_nitrogen_rails(im, res):
    """Two parallel ink ridges pointing into a printed ring nitrogen indicate a double bond."""
    nodes, edges, L = res
    if L < 16 or not edges.stereo:
        return
    adj = [{} for _ in nodes]
    for i, j, o in edges:
        adj[i][j] = adj[j][i] = o
    p = np.asarray([r[1:] for r in nodes])
    ink = None
    for k, (i, j, o) in enumerate(edges):
        hint = edges.stereo.get((i, j))
        if o != 1 or hint is None or hint[1] != 6:
            continue
        n, c = (i, j) if nodes[i][0] == "N" else (j, i)
        if nodes[n][0] != "N" or nodes[c][0] != "C" or n in getattr(edges, "props", {}):
            continue
        if (
            len(adj[n]) != 2
            or len(adj[c]) != 3
            or max(adj[n].values()) != 1
            or max(adj[c].values()) != 1
        ):
            continue
        # A five- or six-membered return path must close through another pi bond.
        todo = [(n, (n,))]
        closed = False
        for a, path in todo:
            for b in adj[a]:
                if b in path or (a == n and b == c):
                    continue
                if b == c:
                    if 4 <= len(path) <= 6 and any(2 in adj[v].values() for v in path):
                        closed = True
                elif len(path) < 6:
                    todo.append((b, (*path, b)))
        if not closed:
            continue
        d = p[n] - p[c]
        length = np.linalg.norm(d)
        if not 0.73 * L < length < 1.32 * L:
            continue
        if ink is None:
            ink = 255 - _min_channel(im)
        side = d[::-1] * [-1, 1] / length
        off = np.linspace(-0.28, 0.28, 71)
        coords = p[c] + np.linspace(0.15, 0.41, 27)[:, None, None] * d + off[:, None] * side * L
        sig = cv2.remap(ink, coords.astype("float32"), None, cv2.INTER_LINEAR)
        mask = sig > 100
        peaks = []
        for row in mask:
            starts = np.flatnonzero(row & ~np.r_[False, row[:-1]])
            ends = np.flatnonzero(row & ~np.r_[row[1:], False])
            if (
                len(starts) != 2
                or starts[0] == 0
                or ends[-1] == len(off) - 1
                or starts[1] - ends[0] < 3
            ):
                continue
            mids = (off[starts] + off[ends]) / 2
            if min(abs(mids)) > 0.068 or not 0.083 < np.diff(mids)[0] < 0.219:
                continue
            peaks.append(mids)
        if len(peaks) < 24 or np.max(np.ptp(peaks, axis=0)) > 0.061:
            continue
        edges[k] = (i, j, 2)
        edges.stereo.pop((i, j))
        edges.drawn.discard((i, j))
        adj[n][c] = adj[c][n] = 2
        edges.review = "环内氮原子旁有两条平行键线，请核对双键。"


def divergent_bond_strokes(im, res):
    """Distinguish two single bonds leaving a vertex at a small angle from a double line."""
    nodes, edges, L = res
    if L < 18 or not edges:
        return
    pos = np.asarray([row[1:] for row in nodes])
    adj = [{} for _ in nodes]
    for i, j, o in edges:
        adj[i][j] = adj[j][i] = o
    ink = None
    for k, (i, j, order) in enumerate(edges):
        if order != 2 or (i, j) in edges.stereo or nodes[i][0] != "C" or nodes[j][0] != "C":
            continue
        for start, end in ((i, j), (j, i)):
            if len(adj[start]) != 3 or len(adj[end]) != 2:
                continue
            d = pos[end] - pos[start]
            length = np.linalg.norm(d)
            if not 0.67 * L < length < 1.23 * L:
                continue
            u = d / length
            side = u[::-1] * [-1.0, 1.0]
            found = False
            for other, bo in adj[start].items():
                if other == end or bo != 1 or len(adj[other]) < 2:
                    continue
                v = pos[other] - pos[start]
                ahead = v @ u
                across = v @ side
                if (
                    not 0.77 * length < ahead < 1.6 * length
                    or not 0.26 < abs(across / ahead) < 0.79
                ):
                    continue
                if ink is None:
                    ink = 255 - _min_channel(im)
                # At three distances both ridges should follow their own rays.
                off = np.linspace(-0.58, 0.58, 145)
                along = np.linspace(0.27, 0.67, 25)
                coords = pos[start] + along[:, None, None] * d + off[:, None] * side * L
                sig = cv2.remap(ink, coords.astype("float32"), None, cv2.INTER_LINEAR)
                verified = 0
                for t, profile in zip(along, sig):
                    row = profile > 88
                    left = np.flatnonzero(row & ~np.r_[False, row[:-1]])
                    right = np.flatnonzero(row & ~np.r_[row[1:], False])
                    if (
                        len(left) != 2
                        or left[0] == 0
                        or right[-1] == len(off) - 1
                        or left[1] - right[0] < 2
                    ):
                        continue
                    if max(off[right] - off[left]) > 0.115:
                        continue
                    actual = (off[left] + off[right]) / 2
                    expected = np.sort([0.0, t * length * across / (L * ahead)])
                    if np.max(np.abs(actual - expected)) < 0.062:
                        verified += 1
                if verified < 23:
                    continue
                # Near the far endpoint the lone central stroke must remain resolved.
                off = np.linspace(-0.22, 0.22, 53)
                coords = (
                    pos[start]
                    + np.linspace(0.73, 0.85, 13)[:, None, None] * d
                    + off[:, None] * side * L
                )
                sig = cv2.remap(ink, coords.astype("float32"), None, cv2.INTER_LINEAR)
                if (
                    not (sig[:, abs(off) < 0.061].max(1) > 110).all()
                    or (sig[:, abs(off) > 0.087] > 90).mean() > 0.016
                ):
                    continue
                edges[k] = (i, j, 1)
                edges.drawn.discard((i, j))
                adj[i][j] = adj[j][i] = 1
                edges.review = "两条键线从同一顶点逐渐分开，按两条单键处理，请核对。"
                found = True
                break
            if found:
                break


def detached_drawing_marks(im, res):
    """Exclude a standalone reaction arrow or table rule mistaken for ethane."""
    nodes, bonds, L = res
    if len(nodes) < 6 or L < 8:
        return
    degree = np.zeros(len(nodes), int)
    for u, v, o in bonds:
        degree[u] += 1
        degree[v] += 1
    marks = [
        (a, b)
        for a, b, o in bonds
        if o == 1 and degree[a] == degree[b] == 1 and nodes[a][0] == nodes[b][0] == "C"
    ]
    if not marks:
        return
    ink = _min_channel(im) < 181
    _, labels, st, _ = cv2.connectedComponentsWithStats(ink.astype("uint8"))
    H, W = ink.shape
    drop = set()
    for a, b in marks:
        ends = np.asarray([nodes[a][1:], nodes[b][1:]])
        cx, cy = np.rint(ends.mean(axis=0)).astype(int)
        if not 0 <= cx < W or not 0 <= cy < H:
            continue
        radius = max(2, round(0.09 * L))
        local = labels[max(0, cy - radius) : cy + radius + 1, max(0, cx - radius) : cx + radius + 1]
        ids = local[local > 0]
        if not len(ids):
            continue
        idx = np.bincount(ids).argmax()
        x, y, w, h, area = st[idx]
        horizontal = w >= h
        length = max(w, h)
        height = min(w, h)
        if length < max(14, 0.78 * L) or length < 4.1 * height or height > 0.37 * L:
            continue
        if np.any(ends < [x - 0.22 * L, y - 0.22 * L]) or np.any(
            ends > [x + w + 0.22 * L, y + h + 0.22 * L]
        ):
            continue
        comp = labels[y : y + h, x : x + w] == idx
        if not horizontal:
            comp = comp.T
        thickness = comp.sum(0)
        if thickness.min() < 1:
            continue
        extent, cross = (W, H) if horizontal else (H, W)
        offset = y if horizontal else x
        rule = (
            length > 0.85 * extent
            and length > 2.85 * L
            and height < 0.145 * L
            and min(offset, cross - offset - height) < max(9, 0.22 * L)
            and np.median(thickness) / height > 0.40
        )
        arrow = False
        for profile in (thickness, thickness[::-1]):
            t = np.arange(length) / length
            shaft = profile[(t > 0.09) & (t < 0.58)]
            base = np.median(shaft)
            peak = profile[(t > 0.60) & (t < 0.83)].max()
            head = profile >= max(base + 1, peak * 0.78)
            if (
                np.ptp(shaft) > max(1, 0.45 * base)
                or peak < max(4, base * 2.23)
                or head[: int(length * 0.58)].any()
            ):
                continue
            headidx = np.flatnonzero(head)
            crest = headidx[np.argmax(profile[headidx])]
            if not 0.59 < crest / length < 0.84 or (len(headidx) / length) < 0.04:
                continue
            tail = profile[crest:]
            if (
                tail[-1] > max(base + 1, 0.56 * peak)
                or np.corrcoef(np.arange(len(tail)), tail)[0, 1] > -0.81
            ):
                continue
            y0, x0 = np.nonzero(comp if profile is thickness else comp[:, ::-1])
            centers = np.bincount(x0, weights=y0, minlength=length) / profile
            if np.ptp(centers[int(length * 0.11) : int(length * 0.93)]) > max(1.6, 0.19 * height):
                continue
            arrow = True
            break
        if rule or arrow:
            drop.update((a, b))
    if drop:
        compact_nodes(nodes, bonds, drop)
        bonds.review = "图中有与分子分离的反应箭头或边框线，请核对选区。"


def index_score_at(ink, h, points, net):
    yy, xx = np.mgrid[0:32, 0:48].astype("float32")
    data = []
    for x, y in points:
        for k in (0.94, 1.07, 1.20):
            for offset in (-0.086, 0, 0.086):
                u = x + (xx - 10.65) * h * k / 13
                v = y + (yy - 15.45) * h * k / 13 + offset * h
                z = cv2.remap(ink, u.astype("float32"), v.astype("float32"), cv2.INTER_CUBIC)
                data.append(z.astype("float32") / max(80, int(z.max())))
    scores = []
    with _net_lock:
        for start in range(0, len(data), 9):
            net.setInput(np.array(data[start : start + 9])[:, None])
            scores.append(net.forward().copy())
    out = np.vstack(scores)

    def prob(x):
        q = np.exp(x - x.max(axis=1, keepdims=True))
        return q / q.sum(axis=1, keepdims=True)

    a, b, c = map(prob, (out[:, :4], out[:, 4:14], out[:, 14:24]))
    single = a[:, 2:3] * b[:, 1:]
    double = (a[:, 3, None, None] * b[:, 1:, None] * c[:, None, :]).reshape(-1, 90)
    grades = np.hstack((single, double)).reshape(len(points), 9, 99).mean(axis=1)
    return grades


def unassigned_numbered_end(im, res):
    """Recover a printed, numbered R next to a carbon endpoint left by contour tracing."""
    nodes, edges, L = res
    if not 9 <= L <= 95 or not edges or len(nodes) > 450:
        return
    adj = [[] for _ in nodes]
    for i, j, o in edges:
        adj[i].append(j)
        adj[j].append(i)
    ends = [
        i
        for i, (s, *_) in enumerate(nodes)
        if s == "C" and len(adj[i]) == 1 and i not in getattr(edges, "props", {})
    ]
    if not ends:
        return
    ink = 255 - _min_channel(im)
    _, _, st, cent = cv2.connectedComponentsWithStats((ink > 63).astype("uint8"))
    x, y, w, h, area = st[1:].T
    valid = (
        (h >= 3)
        & (h > 0.14 * L)
        & (h < 0.85 * L)
        & (w > 0.27 * h)
        & (w < 1.30 * h)
        & (area > 0.22 * w * h)
    )
    if not valid.any():
        return
    ids = np.flatnonzero(valid) + 1
    center = st[ids, :2] + (st[ids, 2:4] - 1) * 0.5
    pos = np.asarray([row[1:] for row in nodes])
    points = []
    owners = []
    cap = type_size(ink)
    if not 0.18 * L < cap < 0.86 * L:
        return
    for i in ends:
        delta = center - pos[i]
        d = np.linalg.norm(delta, axis=1)
        cand = np.flatnonzero(
            (d < 0.99 * cap) & (st[ids, 3] > 0.64 * cap) & (st[ids, 3] < 1.48 * cap)
        )
        if not len(cand):
            continue
        neighbor = adj[i][0]
        axis = pos[i] - pos[neighbor]
        length = np.linalg.norm(axis)
        if length <= 0:
            continue
        axis /= length
        for j in cand:
            if (
                delta[j] @ axis < -0.51 * cap
                or abs(axis[0] * delta[j, 1] - axis[1] * delta[j, 0]) > 0.80 * cap
            ):
                continue
            # A separate subscript or superscript must be visible on the right.
            xx, yy = center[j]
            digit = (
                (x > xx + 0.13 * cap)
                & (x < xx + 1.55 * cap)
                & (y + h > yy - 0.98 * cap)
                & (y < yy + 0.96 * cap)
                & (h > 0.25 * cap)
                & (h < 1.12 * cap)
                & (w < 1.34 * cap)
            )
            if digit.any():
                points.append((xx, yy))
                owners.append(i)
    if not points or len(points) > 80:
        return
    net = index_net()
    if net is None:
        return
    probs = index_score_at(ink, cap, points, net)
    chosen = {}
    for v, pt, pr in zip(owners, points, probs):
        num = int(np.argmax(pr)) + 1
        conf = pr[num - 1]
        if conf > 0.96 and (v not in chosen or conf > chosen[v][0]):
            chosen[v] = (conf, num, pt)
    if not chosen:
        return
    if not hasattr(edges, "props"):
        edges.props = {}
    for i, (_, number, point) in chosen.items():
        nodes[i] = ("*", float(point[0]), float(point[1]))
        edges.props[i] = (0, number)
    edges.review = "键端可见带数字的 R 基，请核对取代基编号。"


WAVE_REVIEW = "检测到波浪形单键，请核对未指定的立体构型。"


def wavy_single_bonds(im, res, collect=False):
    """Follow a continuous undulating ridge misread as a pair of parallel rails."""
    nodes, edges, L = res
    waves = []
    if L < 9 or not edges:
        return waves
    p = np.asarray([v[1:] for v in nodes])
    ink = None
    for k, (i, j, order) in enumerate(edges):
        if order != (1 if collect else 2) or (i, j) in edges.stereo:
            continue
        d = p[j] - p[i]
        length = np.linalg.norm(d)
        if not 0.65 * L < length < 1.65 * L:
            continue
        if ink is None:
            ink = 255 - _min_channel(im)
        t = np.linspace(0.14, 0.86, 73)
        off = np.linspace(-0.20, 0.20, 49)
        side = d[::-1] * [-1.0, 1.0] / length
        q = p[i] + t[:, None, None] * d + off[:, None] * side * length
        stripe = cv2.remap(ink, q.astype("float32"), None, cv2.INTER_CUBIC).astype(float)
        strength = stripe.max(axis=1)
        if np.quantile(strength, 0.06) < 42:
            continue
        ridge = stripe > np.maximum(30, 0.52 * strength[:, None])
        split = np.count_nonzero(ridge[:, 1:] & ~ridge[:, :-1], axis=1)
        if np.mean(split == 1) < 0.90 or ridge[:, [0, -1]].mean() > 0.014:
            continue
        w = np.maximum(0, stripe - 0.26 * strength[:, None])
        center = (w @ off) / np.maximum(1, w.sum(axis=1))
        residual = center - np.polyval(np.polyfit(t, center, 1), t)
        amplitude = np.std(residual)
        if not 0.017 < amplitude < 0.105:
            continue
        extrema = np.where(np.diff(np.sign(np.diff(residual))) != 0)[0] + 1
        peaks = [
            a for a in extrema if residual[a] > 0.68 * amplitude and residual[a] > residual[a - 1]
        ]
        pits = [
            a for a in extrema if residual[a] < -0.68 * amplitude and residual[a] < residual[a - 1]
        ]
        if min(len(peaks), len(pits)) < 2:
            continue
        times = np.sort(peaks + pits)
        if min(np.diff(times)) < 3 or np.ptp(np.diff(times)) > 0.63 * np.median(np.diff(times)):
            continue
        if not np.all(residual[times[1:]] * residual[times[:-1]] < 0):
            continue
        if collect:
            waves.append((int(i), int(j)))
            continue
        edges[k] = (i, j, 1)
        edges.drawn.discard((i, j))
        if not getattr(edges, "review", ""):
            edges.review = WAVE_REVIEW
    return waves

def remove_label_bridge(im, nodes, bonds, length):
    """Reject a spurious fourth ring edge traced through a single detached glyph."""
    if length < 20 or not bonds.stereo:
        return
    adj = [set() for _ in nodes]
    for i, j, _ in bonds:
        adj[i].add(j)
        adj[j].add(i)
    components = None
    for pair, (_, style) in list(bonds.stereo.items()):
        i, j = pair
        if style != 6 or nodes[i][0] != 'C' or nodes[j][0] != 'C':
            continue
        if sorted((len(adj[i]), len(adj[j]))) != [2, 4]:
            continue
        # Both atoms already belong to a three-bond path around the apparent ring.
        if not any(adj[a] & (adj[j] - {i}) for a in adj[i] - {j}):
            continue
        p = np.array(nodes[i][1:])
        d = np.array(nodes[j][1:]) - p
        if not .75 * length < np.linalg.norm(d) < 1.24 * length:
            continue
        if components is None:
            ink = (_min_channel(im) < 176).astype('uint8')
            _, components, stats, _ = cv2.connectedComponentsWithStats(ink)
        t = np.linspace(.12, .88, 61)
        off = np.linspace(-.14, .14, 19)
        xy = np.rint(p + t[:, None, None] * d + off[:, None] * d[::-1] * [-1, 1]).astype(int)
        band = components[xy[:,:,1].clip(0, im.height-1), xy[:,:,0].clip(0, im.width-1)]
        ids = np.unique(band[band > 0])
        if len(ids) != 1:
            continue
        _, _, w, h, area = stats[ids[0]]
        if not (.20*length < h < .52*length and .34*h < w < .97*h and .23*w*h < area < .70*w*h):
            continue
        hits = np.flatnonzero(band.any(axis=1))
        if max(t[hits[0]], 1-t[hits[-1]]) < .38:
            continue
        bonds.remove((i,j,1))
        del bonds.stereo[pair]
        # At the remaining ether hatch, the tetrahedral carbon defines stereo.
        center = i if len(adj[i]) == 4 else j
        for k in adj[center]:
            key = tuple(sorted((center, k)))
            if (nodes[k][0] == 'O' and len(adj[k]) == 2 and
                    bonds.stereo.get(key) == (k, 6) and not getattr(bonds, 'props', {}).get(k)):
                bonds.stereo[key] = (center, 6)

def uniform_bold_bonds(im, nodes, bonds, length):
    """Compare straight ink widths with neighbouring normal single bonds at a junction."""
    if length < 16:
        return []
    adj = [[] for _ in nodes]
    for i,j,o in bonds:
        if o == 1 and (i,j) not in bonds.stereo:
            adj[i].append(j)
            adj[j].append(i)
    ink = None
    pos = np.array([n[1:] for n in nodes])
    bold = []
    for i, neighbours in enumerate(adj):
        if len(neighbours) < 3 or nodes[i][0] != 'C' or not any(nodes[j][0] in ('N','O') for j in neighbours):
            continue
        if ink is None:
            ink = 255 - _min_channel(im)
        widths = {}
        for j in neighbours:
            d = pos[j]-pos[i]
            size = np.linalg.norm(d)
            if not .72*length < size < 1.32*length:
                continue
            side = d[::-1]*[-1,1]/size
            offset = np.linspace(-.15*length, .15*length, 41)
            xy = pos[i] + np.linspace(.30,.56,15)[:,None,None]*d + offset[:,None]*side
            band = cv2.remap(ink, xy.astype('float32'), None, cv2.INTER_LINEAR) > 100
            widths_at = band.sum(axis=1)
            if (not np.all(np.diff(band, axis=1).sum(axis=1)==2) or band[:,[0,-1]].any()
                    or widths_at.min() < .75*widths_at.max()):
                continue
            widths[j] = np.median(widths_at)*.30*length/40
        if len(widths) < 3:
            continue
        ordinary = np.median(list(widths.values()))
        for j,width in widths.items():
            if nodes[j][0] in ('O','N') and max(2.2*ordinary,.085*length) < width < .21*length:
                bold.append((i,j))
    return bold


def recover_span_beside_label(image, nodes, bonds, length):
    """Recover a continuous cage edge passing beside the middle of a printed N."""
    from itertools import combinations

    if not 12 < length < 160:
        return False
    neighbours = [dict() for _ in nodes]
    for a,b,order in bonds:
        neighbours[a][b] = neighbours[b][a] = order
    xy = np.array([node[1:] for node in nodes])
    ink = None
    found = set()
    for n, (symbol, *_) in enumerate(nodes):
        if symbol != "N" or len(neighbours[n]) != 3 or max(neighbours[n].values()) != 1:
            continue
        branches = [i for i in neighbours[n] if nodes[i][0]=="C" and len(neighbours[i])==3
                    and max(neighbours[i].values())==1]
        for a,b in combinations(branches,2):
            # Both bridgeheads also belong to the same ring without this N.
            seen = {n,a}
            frontier = {a}
            for _ in range(6):
                frontier = {q for p in frontier for q in neighbours[p] if q not in seen}
                if b in frontier:
                    break
                seen.update(frontier)
            else:
                continue
            ends = [[q for q in neighbours[t] if nodes[q][0]=="C" and len(neighbours[q])==1
                     and q not in getattr(bonds,"props",{})] for t in (a,b)]
            for i in ends[0]:
                for j in ends[1]:
                    p = xy[i]
                    v = xy[j]-p
                    span = np.linalg.norm(v)
                    if not .75*length < span < 1.28*length:
                        continue
                    normal = v[::-1]*[-1,1]/span
                    label = xy[n]-p
                    if not .33 < label@v/(span*span) < .67 or not .08 < abs(label@normal)/span < .30:
                        continue
                    if any(np.linalg.norm(xy[t]-xy[n])<.72*length for t in (a,b)):
                        continue
                    if ink is None:
                        ink = 255-np.min(np.asarray(image.convert("RGB")),axis=2)
                    along = np.linspace(.06,.94,39)
                    across = np.linspace(-.11,.11,35)
                    coords=p+along[:,None,None]*v+across[None,:,None]*span*normal
                    levels=cv2.remap(ink,coords.astype("float32"),None,cv2.INTER_LINEAR)
                    if levels[:,7:-7].max(axis=1).min()<90:
                        continue
                    # One straight rail must reach both tips. A glyph or a pair
                    # of isolated stubs only fills a fraction of these slices.
                    if np.percentile(levels,12,axis=0).max()<76:
                        continue
                    found.add(tuple(sorted((i,j))))
    if len(found)!=1:
        return False
    i,j=found.pop()
    bonds.append((i,j,1))
    return True

