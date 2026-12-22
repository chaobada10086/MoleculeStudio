// C ABI for the OCSR geometry kernels. All arrays belong to the caller.
// Keep thresholds, candidate order, and rounding in sync with ocsr_geometry.py.
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
struct Point {
    double x,y;
    Point operator+(Point b) const { return {x+b.x,y+b.y}; }
    Point operator-(Point b) const { return {x-b.x,y-b.y}; }
    Point operator*(double a) const { return {x*a,y*a}; }
    Point operator/(double a) const { return {x/a,y/a}; }
    double dot(Point b) const { return x*b.x+y*b.y; }
    double norm() const { return std::sqrt(dot(*this)); }
    Point normal() const { return {-y,x}; }
};
Point read(const double* p) { return {p[0],p[1]}; }
struct Stroke { Point a,b,mid,u; double len; };
Stroke stroke(const double* p,double len) {
    Point a=read(p), b=read(p+2);
    return {a,b,(a+b)*.5,(b-a)/len,len};
}
struct Raster {
    const unsigned char* data;
    int w,h;
    bool ink(Point p) const {
        int x=std::clamp(int(std::nearbyint(p.x)),0,w-1);
        int y=std::clamp(int(std::nearbyint(p.y)),0,h-1);
        return data[y*w+x]!=0;
    }
    int order(const Stroke& line,Point u,double start,double stop) const {
        int runs[3]={};
        const int count=int(std::ceil((stop-start)/.5));
        const double step=(start+.5)-start;
        for(int k=0;k<3;++k) {
            Point p=line.mid+u*((k-1)*.13*line.len);
            bool prev=false;
            for(int t=0;t<count;++t) {
                bool on=ink(p+u.normal()*(start+t*step));
                runs[k]+=on && !prev;
                prev=on;
            }
        }
        std::sort(runs,runs+3);
        return runs[1];
    }
};

// Labels are fixed. Unlabelled junctions track the mean of all attached tips.
struct Junction { Point sum; int count; };
struct Graph {
    const double* labels; // x, y, height, two-letter halogen
    int fixed;
    double L;
    double* xy; // capacity: fixed + 2 * number of strokes
    std::vector<Junction> junctions;
    int endpoint(Point p,Point q) {
        Point dir=(p-q)/(p-q).norm();
        double best=1e100;
        int id=-1;
        for(int j=0;j<fixed;++j) {
            const double* row=labels+4*j;
            Point d=read(row)-p;
            double h=row[2];
            if(row[3] && d.x<0) {
                Point r=d+Point{.54*h,0};
                double t=r.dot(dir), cost=r.norm()+.1*h;
                if(t>-.06*L && t<.46*L && std::abs(r.dot(dir.normal()))<.19*L && cost<best)
                    best=cost,id=j;
            }
            double t=d.dot(dir);
            if((std::abs(d.x)<.42*h && std::abs(d.y)<.52*h) ||
               (t>-.10*L && t<.57*L && std::abs(d.dot(dir.normal()))<.21*L)) {
                double cost=d.norm();
                if(cost<best) best=cost,id=j;
            }
        }
        if(id>=0) return id;
        best=.32*L;
        for(int j=0;j<int(junctions.size());++j) {
            double dist=(read(xy+2*(fixed+j))-p).norm();
            if(dist<best) best=dist,id=j;
        }
        if(id<0) {
            id=int(junctions.size());
            junctions.push_back({{0,0},0});
        }
        auto& node=junctions[id];
        node.sum=node.sum+p;
        Point mean=node.sum/double(++node.count);
        xy[2*(fixed+id)]=mean.x;
        xy[2*(fixed+id)+1]=mean.y;
        return fixed+id;
    }
};
}

extern "C" __declspec(dllexport) int ocsr_bonds_v1(
    const double* lines,const double* lengths,const int* rank,int n,
    const unsigned char* mask,int w,int h,double L,const double* labels,int fixed,
    double* xy,int* edges,int* numVertices) noexcept try {
    if(n<1 || n>8000 || fixed<0 || fixed>32000 || w<=0 || h<=0 ||
       1LL*w*h>32000000 || !(L>=12 && L<=64000000)) return -1;
    Raster raster{mask,w,h};
    Graph graph{labels,fixed,L,xy,{}};
    std::vector<Stroke> strokes;
    std::vector<unsigned char> used(n);
    std::vector<int> group;
    for(int i=0;i<n;++i) {
        if(!(lengths[i]>0) || rank[i]<0 || rank[i]>=n) return -1;
        Stroke line=stroke(lines+4*i,lengths[i]);
        if(!(std::abs(line.u.dot(line.u)-1)<1e-6)) return -1;
        strokes.push_back(line);
    }
    int count=0;
    for(int r=0;r<n;++r) {
        int i=rank[r];
        if(used[i]) continue;
        const auto& s=strokes[i];
        Point u=s.u;
        group.clear();
        int wedge=-1;
        for(int j=0;j<n;++j) {
            if(used[j]) continue;
            const auto& other=strokes[j];
            Point d=other.mid-s.mid;
            double dot=other.u.dot(s.u), side=std::abs(d.dot(s.u.normal()));
            double along=std::abs(d.dot(s.u));
            if(std::abs(dot)>.992) {
                if(side<.32*L && along<.5*s.len-.04*other.len) group.push_back(j);
            } else if(wedge<0 && std::abs(dot)>.92 && side<.19*L &&
                      along<.15*L && other.len>s.len*.69) {
                Point a=dot>0?other.a:other.b, b=dot>0?other.b:other.a;
                double da=(a-s.a).norm(), db=(b-s.b).norm();
                if(std::min(da,db)<.14*L && std::max(da,db)<.4*L) {
                    wedge=j;
                    Point axis=(b-a)/other.len+s.u;
                    u=axis/axis.norm();
                }
            }
        }
        if(wedge>=0) group.push_back(wedge);
        double lo=1e100,hi=-lo,left=lo,right=hi,nearSide=lo,farSide=hi;
        for(int j:group) {
            used[j]=1;
            const auto& other=strokes[j];
            Point d=other.mid-s.mid;
            double side=d.dot(u.normal());
            lo=std::min(lo,side); hi=std::max(hi,side);
            if(other.len<s.len*.90) continue;
            nearSide=std::min(nearSide,side); farSide=std::max(farSide,side);
            left=std::min(left,d.dot(u)-other.len/2);
            right=std::max(right,d.dot(u)+other.len/2);
        }
        if(group.empty() || (group.size()<2 && s.len<.55*L)) continue;
        int order=raster.order(s,u,lo-.045*L,hi+.045*L+.5);
        if(order<1 || order>3) continue;
        Point center=s.mid+u.normal()*((nearSide+farSide)/2);
        Point a=center+u*left,b=center+u*right;
        edges[3*count]=graph.endpoint(a,b);
        edges[3*count+1]=graph.endpoint(b,a);
        edges[3*count+2]=order;
        ++count;
    }
    *numVertices=fixed+int(graph.junctions.size());
    return count;
} catch(...) { return -1; }

// Reconnect a unique aligned pair only if an independent transverse stroke
// crosses its gap. Inactive strokes still contribute crossing evidence.
extern "C" __declspec(dllexport) int ocsr_join_v1(
    double* lines,double* lengths,int n,double L,unsigned char* active) noexcept try {
    if(n<1 || n>8000) return -1;
    std::vector<Stroke> strokes;
    std::vector<int> candidates;
    for(int i=0;i<n;++i) {
        if(!(lengths[i]>0)) return -1;
        strokes.push_back(stroke(lines+4*i,lengths[i]));
        if(lengths[i]>.14*L && lengths[i]<.94*L) candidates.push_back(i);
    }
    if(candidates.size()>3000) return 0;
    for(int i:candidates) {
        if(!active[i]) continue;
        auto& s=strokes[i];
        Point v=s.u.normal();
        int hit=-1;
        for(int j:candidates) {
            const auto& t=strokes[j];
            if(!active[j] || t.u.dot(s.u)<=.996) continue;
            Point gap=t.a-s.b;
            double d=gap.dot(s.u), total=s.len+t.len+d;
            if(d<=0 || d>=.34*L || total<=.75*L || total>=1.35*L ||
               std::abs(gap.dot(v))>=std::max(1.4,.027*L)) continue;
            if(hit>=0) { hit=-1; break; }
            hit=j;
        }
        if(hit<0) continue;
        Point center=(s.b+strokes[hit].a)*.5;
        for(const auto& other:strokes) {
            double slope=other.u.dot(v);
            if(std::abs(slope)<=.40) continue;
            double a=(other.a-center).dot(v),b=(other.b-center).dot(v);
            if(std::min(a,b)>=-.10*L || std::max(a,b)<=.10*L) continue;
            double x=(other.a-center).dot(s.u)-a*other.u.dot(s.u)/slope;
            if(std::abs(x)>.09*L) continue;
            Point end=strokes[hit].b;
            lines[4*i+2]=end.x;
            lines[4*i+3]=end.y;
            lengths[i]=(end-s.a).norm();
            s=stroke(lines+4*i,lengths[i]);
            active[hit]=0;
            break;
        }
    }
    return 0;
} catch(...) { return -1; }
