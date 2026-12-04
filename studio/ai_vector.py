"""Bounded SVG path data to editable quadratic knots. No XML or external resources."""
import re
import math

def knots(data, limit=128):
    if not isinstance(data,str) or len(data)>128*limit:
        raise ValueError("Invalid path data")
    token=r"[MLHVQCTSAZmlhvqctsaz]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?"
    if re.sub(token,"",data).strip(" ,\t\r\n"):
        raise ValueError("Supported SVG commands: M L H V Q T C S A Z")
    seq=re.findall(token,data)
    points=[];controls=set();closed=False;pos=0j;i=0;cmd=''
    def add(p,control=False):
        if len(points)>=limit or not abs(p)<=200000:
            raise ValueError("Path exceeds editing limits")
        if control:controls.add(len(points))
        points.append([p.real,p.imag])
    def cubic(a,b,c,d,depth=0):
        if abs(d-3*c+3*b-a)<2 or depth>=6:
            add((3*b+3*c-a-d)/4,True);add(d);return
        ab=(a+b)/2;bc=(b+c)/2;cd=(c+d)/2
        u=(ab+bc)/2;v=(bc+cd)/2;m=(u+v)/2
        cubic(a,ab,u,m,depth+1);cubic(m,v,cd,d,depth+1)
    def arc(a,rx,ry,rotation,large,sweep,b):
        if large not in (0,1) or sweep not in (0,1):
            raise ValueError("Arc flags must be 0 or 1")
        rx,ry=abs(rx),abs(ry)
        if min(rx,ry,abs(b-a))<1e-8:
            add(b);return
        angle=math.radians(rotation%360)
        rot=complex(math.cos(angle),math.sin(angle))
        v=(a-b)/2/rot
        u=complex(v.real/rx,v.imag/ry)
        scale=max(1,abs(u))
        rx*=scale;ry*=scale;u/=scale
        offset=(-1 if large==sweep else 1)*(-1j*u)*math.sqrt(max(0,1/abs(u)**2-1))
        def project(z):return rot*complex(z.real*rx,z.imag*ry)
        center=(a+b)/2+project(offset)
        start=u-offset;finish=-u-offset
        diff=finish/start
        delta=math.atan2(diff.imag,diff.real)
        if sweep and delta<0:delta+=2*math.pi
        if not sweep and delta>0:delta-=2*math.pi
        count=max(1,math.ceil(abs(delta)/(math.pi/2)))
        step=delta/count;k=4/3*math.tan(step/4)
        turn=complex(math.cos(step),math.sin(step))
        for j in range(count):
            stop=start*turn
            dest=b if j+1==count else center+project(stop)
            cubic(a,a+project(1j*k*start),dest-project(1j*k*stop),dest)
            a=dest;start=stop
    prior='';last=0j
    while i<len(seq):
        if seq[i].isalpha():cmd=seq[i];i+=1
        op=cmd.upper()
        if (not points and op!='M') or (points and op=='M'):
            raise ValueError("Use one contour per path")
        if op=='Z':
            if i<len(seq):raise ValueError("Z must end the contour")
            closed=True;break
        n={'M':2,'L':2,'H':1,'V':1,'Q':4,'T':2,'C':6,'S':4,'A':7}[op]
        vals=list(map(float,seq[i:i+n]));i+=n
        if len(vals)!=n or not all(math.isfinite(x) and abs(x)<=200000 for x in vals):
            raise ValueError("Invalid SVG coordinates")
        origin=pos if cmd.islower() else 0j
        def pt(j):return origin+complex(vals[j],vals[j+1])
        if op=='H':end=complex(origin.real+vals[0],pos.imag)
        elif op=='V':end=complex(pos.real,origin.imag+vals[0])
        else:end=pt(n-2)
        if op in ('C','S'):
            first=pt(0) if op=='C' else 2*pos-last if prior in ('C','S') else pos
            last=pt(n-4)
            cubic(pos,first,last,end)
        elif op=='A':arc(pos,*vals[:5],end)
        else:
            if op in ('Q','T'):
                last=pt(0) if op=='Q' else 2*pos-last if prior in ('Q','T') else pos
                add(last,True)
            add(end)
        pos=end;prior=op
        if op=='M':cmd='l' if cmd.islower() else 'L'
    if len(points)<2:raise ValueError("Empty path")
    return points,controls,closed
