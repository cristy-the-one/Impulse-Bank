#pragma once
#include "scene.hpp"
#include <stdexcept>

namespace ib::temporal {

// Left-handed view, +Z forward. All SDK matrices operate on row vectors.
// Raster jitter is applied separately so reprojection stays unjittered.
constexpr float nearPlane=.024f;
struct Matrix {
    float m[4][4];
};
inline Matrix operator*(const Matrix& a,const Matrix& b) {
    Matrix result{};
    for(int i=0;i<4;i++)for(int j=0;j<4;j++)for(int k=0;k<4;k++)
        result.m[i][j]+=a.m[i][k]*b.m[k][j];
    return result;
}
inline Matrix worldToView(const View& v) {
    return {{{v.right.x,v.up.x,v.dir.x,0},
             {v.right.y,v.up.y,v.dir.y,0},
             {v.right.z,v.up.z,v.dir.z,0},
             {-dot(v.eye,v.right),-dot(v.eye,v.up),-dot(v.eye,v.dir),1}}};
}
inline Matrix projection(const View& v) {
    float y=std::tan(v.fov*.5f);
    return {{{1/(y*v.aspect),0,0,0},
             {0,1/y,0,0},
             {0,0,1,1},
             {0,0,-nearPlane,0}}};
}
inline Matrix inverseProjection(const View& v) {
    float y=std::tan(v.fov*.5f);
    return {{{y*v.aspect,0,0,0},
             {0,y,0,0},
             {0,0,0,-1/nearPlane},
             {0,0,1,1/nearPlane}}};
}
inline Matrix clipToClip(const View& from,const View& to) {
    // Subtract camera origins before changing basis. In a long hall, two
    // large absolute translations otherwise obscure the subpixel movement.
    Vec3 d=from.eye-to.eye;
    Matrix change={{{dot(from.right,to.right),dot(from.right,to.up),dot(from.right,to.dir),0},
                    {dot(from.up,to.right),dot(from.up,to.up),dot(from.up,to.dir),0},
                    {dot(from.dir,to.right),dot(from.dir,to.up),dot(from.dir,to.dir),0},
                    {dot(d,to.right),dot(d,to.up),dot(d,to.dir),1}}};
    return inverseProjection(from)*change*projection(to);
}

struct Transform {
    Vec3 center,x,y,z;
};
struct Constants {
    Vec3 previousEye; float previousTanX;
    Vec3 previousRight; float previousTanY;
    Vec3 previousUp; uint32_t staticCount;
    Vec3 previousDir; uint32_t active; // bit 0 super resolution, bit 1 frame generation
    float jitterNdcX,jitterNdcY,invWidth,invHeight;
    float previousAges[4];
};
static_assert(sizeof(Transform)==48 && sizeof(Constants)==96);
struct Motion {
    Constants gpu{};
    Matrix cameraViewToClip,clipToCameraView,clipToPrevClip,prevClipToClip;
    View previous;
    float jitterX{},jitterY{};
    bool reset{};
};

inline float halton(unsigned i,unsigned base) {
    float value=0,weight=1;
    while(i>0) {
        weight/=base;
        value+=weight*(i%base);
        i/=base;
    }
    return value;
}

class History {
    View last{};
    int inW{},inH{},outW{},outH{};
    bool ready{};
    uint32_t previousMode{};
    unsigned phase{};
    Batch oldBodies,oldHand;
    float ages[4]{},seeds[4]{};

    static uint32_t count(const Batch& b) {
        uint32_t n=0;
        for(auto& g:b.groups)n+=uint32_t(g.size());
        return n;
    }
    static void copyParts(Transform* destination,const std::vector<Instance>& current,
                          const std::vector<Instance>& previous,uint32_t begin,uint32_t end,
                          uint32_t oldBegin,uint32_t oldEnd) {
        for(uint32_t i=begin;i<end;++i) {
            uint32_t j=oldBegin+i-begin;
            const auto& now=current[i];
            const auto* part=&now;
            if(j<oldEnd) {
                // A reset crane or newly injected shard can teleport. Reject
                // that correspondence rather than streaking across the screen.
                auto delta=previous[j].center-now.center;
                if(dot(delta,delta)<36)part=&previous[j];
            }
            destination[i]={part->center,part->x,part->y,part->z};
        }
    }
    static uint32_t endOf(const Batch& b,size_t k,int m) {
        return k+1<b.bodies.size()?b.bodies[k+1].first[m]:uint32_t(b.groups[m].size());
    }
    void objects(const Batch& current,const Batch& hand,Transform* dst,Transform* armDst,bool reset) {
        // Slots are in simulation order. Match by slot AND unique id to handle
        // activation, destruction, and pooled projectile reuse in linear time.
        for(int m=0;m<int(Mesh::Count);m++) {
            auto& g=current.groups[m];
            auto& old=oldBodies.groups[m];
            size_t previous=0;
            for(size_t k=0;k<current.bodies.size();k++) {
                auto& b=current.bodies[k];
                uint32_t begin=b.first[m],end=endOf(current,k,m);
                if(begin==end)continue;
                while(previous<oldBodies.bodies.size()&&oldBodies.bodies[previous].slot<b.slot)++previous;
                uint32_t oldBegin=0,oldEnd=0;
                if(!reset&&previous<oldBodies.bodies.size()) {
                    auto& p=oldBodies.bodies[previous];
                    if(p.slot==b.slot && p.id==b.id) {
                        oldBegin=p.first[m]; oldEnd=endOf(oldBodies,previous,m);
                        if(end-begin!=oldEnd-oldBegin)oldEnd=oldBegin; // model LOD changed
                    }
                }
                copyParts(dst,g,old,begin,end,oldBegin,oldEnd);
            }
            if(current.bodies.empty())copyParts(dst,g,old,0,uint32_t(g.size()),0,0);
            auto& arm=hand.groups[m];
            auto& priorArm=oldHand.groups[m];
            copyParts(armDst,arm,priorArm,0,uint32_t(arm.size()),0,reset?0:uint32_t(priorArm.size()));
            dst+=g.size(); armDst+=arm.size();
        }
        oldBodies=current;
        oldHand=hand;
    }
public:
    void invalidate() { ready=false; }
    template<typename Rupture>
    Motion advance(const View& view,int renderW,int renderH,int outputW,int outputH,
                   bool active,bool reset,const Batch& world,const Batch& dynamic,
                   const Batch& alpha,const Batch& hand,Transform* dst,const Rupture* breaks,
                   size_t capacity=32768,bool frameGeneration=false) {
        if(renderW<1||renderH<1||outputW<1||outputH<1)throw std::invalid_argument("Invalid render extent");
        Motion result{};
        uint32_t mode=(active?1u:0u)|(frameGeneration?2u:0u);
        result.reset=!ready||reset||mode!=previousMode||renderW!=inW||renderH!=inH||
            outputW!=outW||outputH!=outH||length(view.eye-last.eye)>5||
            dot(view.dir,last.dir)<.65f||std::abs(view.fov-last.fov)>.45f;
        result.previous=result.reset?view:last;
        const auto& prev=result.previous;
        result.cameraViewToClip=projection(view);
        result.clipToCameraView=inverseProjection(view);
        result.clipToPrevClip=clipToClip(view,prev);
        result.prevClipToClip=clipToClip(prev,view);
        if(result.reset)phase=0;
        uint32_t fixed=count(world),armIndex=fixed+count(dynamic)+count(alpha);
        if(armIndex+count(hand)>capacity)throw std::runtime_error("Temporal instance budget exceeded");
        if(active) {
            // Eight samples per output pixel area. At 1.5x scale this gives
            // 18 phases and at 2x scale it gives 32.
            unsigned phases=unsigned(std::ceil(8.*outputW*outputH/(double(renderW)*renderH)));
            result.jitterX=halton(phase+1,2)-.5f;
            result.jitterY=halton(phase+1,3)-.5f;
            phase=(phase+1)%std::max(8u,phases);
        }
        if(mode) {
            if(!dst)throw std::invalid_argument("Missing temporal transform buffer");
            objects(dynamic,hand,dst+fixed,dst+armIndex,result.reset);
        }
        float y=std::tan(prev.fov*.5f);
        result.gpu={prev.eye,y*prev.aspect,prev.right,y,prev.up,fixed,prev.dir,mode,
                    2*result.jitterX/renderW,-2*result.jitterY/renderH,1.f/renderW,1.f/renderH,{}};
        for(int i=0;i<4;i++) {
            result.gpu.previousAges[i]=result.reset||seeds[i]!=breaks[i].seed?breaks[i].age:ages[i];
            ages[i]=breaks[i].age;
            seeds[i]=breaks[i].seed;
        }
        last=view;ready=true;previousMode=mode;
        inW=renderW;inH=renderH;outW=outputW;outH=outputH;
        return result;
    }
};
} // namespace ib::temporal
