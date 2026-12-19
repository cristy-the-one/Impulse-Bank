#include "temporal.hpp"
#include <cassert>
#include <cstdio>

namespace {
using namespace ib;
using namespace ib::temporal;

bool close(float a,float b,float tolerance=.00005f) {
    return std::abs(a-b)<tolerance;
}
struct Point {
    float x,y,z,w=1;
    Point operator*(const Matrix& m) const {
        auto apply=[&](int i) {
            return x*m.m[0][i]+y*m.m[1][i]+z*m.m[2][i]+w*m.m[3][i];
        };
        return {apply(0),apply(1),apply(2),apply(3)};
    }
};
void same(Point a,Point b,float tolerance=.00005f) {
    assert(close(a.x,b.x,tolerance)&&close(a.y,b.y,tolerance));
    assert(close(a.z,b.z,tolerance)&&close(a.w,b.w,tolerance));
}
View camera(Vec3 eye={},float yaw=0,float pitch=0,float fov=pi*.4f) {
    auto front=forward(yaw,pitch);
    auto right=norm(cross({0,1,0},front));
    return {eye,right,cross(front,right),front,fov,16.f/9};
}

void reprojection() {
    View old=camera({-1,4,126},.12f,-.2f,1.3f);
    View current=camera({-.92f,4.35f,126.18f},.23f,-.11f,1.24f);
    Point vertex{1,1,137};
    Point view=vertex*worldToView(current);
    Point clip=view*projection(current);
    Point previous=vertex*worldToView(old)*projection(old);
    same(clip*inverseProjection(current),view);
    same(clip*clipToClip(current,old),previous,.0003f);
    same(previous*clipToClip(old,current),clip,.0003f);
    assert(close(clip.z,clip.w-nearPlane));
    assert(close(clip.w,view.z));
    auto p=projection(camera());
    Point near=Point{0,0,nearPlane}*p;
    Point far=Point{0,0,200}*p;
    assert(near.z==0&&far.z/far.w<1&&far.z/far.w>.999f);

    // In a rightward and upward pan a static object moves left and down.
    // Motion points to its prior sample, rightward and upward in screen UV.
    Point center{0,0,8};
    Point before=center*p;
    Point after=center*worldToView(camera({1,1,0}))*p;
    float dx=.5f*(before.x/before.w-after.x/after.w);
    float dy=-.5f*(before.y/before.w-after.y/after.w);
    assert(dx>0&&dy<0);
    assert(close(dx,p.m[0][0]/16)&&close(dy,-p.m[1][1]/16));

    Point ray{1,2,10,0};
    same(ray*worldToView(camera({8,-15,81})),ray);
}

void box(Batch& b,float x) {
    b.add(Mesh::Box,{x,1,5},{1,0,0},{0,1,0},{0,0,1},0xabcdef);
}
struct Break {float seed{},age{};};
struct Scene {
    History history;
    Batch fixed,dynamic,fx,hand;
    Transform previous[32]{};
    Break breaks[4]{};
    Motion advance(View view=camera(),bool active=true,bool reset=false,int width=1280) {
        return history.advance(view,width,720,1920,1080,active,reset,
                               fixed,dynamic,fx,hand,previous,breaks,32);
    }
};
void historyAndJitter() {
    Scene s;
    auto first=s.advance();
    assert(first.reset&&first.gpu.active);
    auto motion=first;
    for(int i=1;i<=18;++i) {
        assert(std::abs(motion.jitterX)<.5f&&std::abs(motion.jitterY)<.5f);
        assert(close(motion.gpu.jitterNdcX*640,motion.jitterX));
        assert(close(-motion.gpu.jitterNdcY*360,motion.jitterY));
        if(i>1)assert(motion.jitterX!=first.jitterX||motion.jitterY!=first.jitterY);
        motion=s.advance();
        assert(!motion.reset);
        // Stationary camera with subpixel sampling still has identity reprojection.
        same(Point{.4f,.3f,.6f}*motion.clipToPrevClip,{.4f,.3f,.6f});
    }
    assert(motion.jitterX==first.jitterX&&motion.jitterY==first.jitterY);
    auto native=s.advance(camera(),false);
    assert(!native.gpu.active&&native.reset&&native.jitterX==0&&native.jitterY==0);
    assert(!s.advance(camera(),false).reset);
    assert(s.advance().reset);
    assert(s.advance(camera(),true,false,1248).reset);
    assert(s.advance().reset);
    assert(s.advance(camera({0,0,50})).reset);
    assert(s.advance(camera({0,0,50},pi)).reset);
    assert(s.advance(camera(),true,true).reset);
    assert(!s.advance(camera({.3f,0,0})).reset);
    s.history.invalidate();
    auto restart=s.advance(camera({.3f,0,0}));
    assert(restart.reset&&close(restart.previous.eye.x,.3f));
}

void objectHistory() {
    Scene s;
    box(s.fixed,0);box(s.fx,9);box(s.hand,1);
    s.dynamic.startBody(2,83);box(s.dynamic,3);
    s.dynamic.startBody(6,84);box(s.dynamic,4);
    s.dynamic.startBody(8,85);box(s.dynamic,5);
    s.breaks[0]={22,.42f};
    auto frame=s.advance();
    assert(frame.gpu.staticCount==1&&frame.gpu.previousAges[0]==.42f);
    assert(s.previous[3].center.x==5&&s.previous[5].center.x==1);

    // The first body vanished. The second moved, the third slot was reused.
    // Neither change may shift a different object's previous transform.
    s.dynamic.clear();
    s.dynamic.startBody(6,84);box(s.dynamic,4.3f);
    s.dynamic.startBody(8,86);box(s.dynamic,5.1f);
    s.breaks[0].age=.45f;
    s.hand.clear();box(s.hand,1.1f);
    frame=s.advance();
    assert(!frame.reset&&s.previous[1].center.x==4);
    assert(s.previous[2].center.x==5.1f);
    assert(s.previous[4].center.x==1);
    assert(frame.gpu.previousAges[0]==.42f);
    s.dynamic.groups[0].front().center.y=14;
    s.breaks[0]={33,.021f};
    frame=s.advance();
    assert(frame.gpu.previousAges[0]==.021f);
    assert(s.previous[1].center.y==14);
    s.hand.clear();box(s.hand,1.5f);
    frame=s.advance(camera(),true,true);
    assert(frame.reset&&s.previous[4].center.x==1.5f);
    for(int i=0;i<32;++i)box(s.dynamic,0);
    bool rejected=false;
    try {s.advance();} catch(const std::runtime_error&) {rejected=true;}
    assert(rejected);
}
void nativeFrameGeneration() {
    Scene s;
    box(s.hand,1);
    auto advance=[&](bool fg) {
        return s.history.advance(camera(),2560,1440,2560,1440,false,false,
                                 s.fixed,s.dynamic,s.fx,s.hand,s.previous,s.breaks,32,fg);
    };
    auto m=advance(true);
    assert(m.gpu.active==2&&m.reset);
    s.hand.clear();box(s.hand,2);
    m=advance(true);
    assert(!m.reset&&m.jitterX==0&&m.jitterY==0);
    assert(s.previous[0].center.x==1);
    assert(advance(false).reset);
}
}
int main() {
    reprojection();
    historyAndJitter();
    objectHistory();
    nativeFrameGeneration();
    std::puts("Temporal input checks passed for matrices, jitter, object identity, cuts and restart.");
}
