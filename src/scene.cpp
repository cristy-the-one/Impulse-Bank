#include "scene.hpp"

namespace ib {
namespace {

constexpr Vec3 X{1,0,0}, Y{0,1,0}, Z{0,0,1};
constexpr float tau = 2*pi;
struct Finish {
    uint32_t rgb;
    Mat mat = Mat::Paint;
    float glow = 0, alpha = 1;
};
constexpr Finish concrete{0xc3bfb6,Mat::Concrete}, cast{0xa4a29b,Mat::Concrete},
    damp{0x929598,Mat::Floor}, graphite{0x253038,Mat::Steel}, black{0x12191e,Mat::Rubber},
    gunmetal{0x4d565b,Mat::Steel}, zinc{0x8e9798,Mat::Steel}, bright{0xcad3d6,Mat::Steel},
    copper{0xbf6d3b,Mat::Copper}, patina{0x40655f,Mat::Copper}, orange{0xe85d04},
    yellow{0xf6af23}, cobalt{0x1d4e89}, midnight{0x143765}, ivory{0xebe6d3},
    glass{0x41616e,Mat::Glass}, lamp{0xfff5dc,Mat::Light,2.4f}, red{0xff4717,Mat::Light,3};
Finish light(uint32_t rgb, float glow, float alpha=1) { return {rgb,Mat::Light,glow,alpha}; }
float clamp01(float x) { return std::clamp(x,0.f,1.f); }
Vec3 radial(float a) { return {std::cos(a),0,std::sin(a)}; }
Vec3 dial(float a) { return {std::sin(a),std::cos(a),0}; }

// Each fixture is modeled in its own orthonormal frame. Dimensions are full lengths.
struct Model {
    Batch& batch;
    Vec3 origin{}, x=X, y=Y, z=Z;
    Vec3 axis(Vec3 p) const { return x*p.x+y*p.y+z*p.z; }
    Vec3 at(Vec3 p) const { return origin+axis(p); }
    Model offset(Vec3 p) const { return {batch,at(p),x,y,z}; }
    Model turn(Vec3 p, float yaw) const {
        Vec3 front = forward(yaw,0);
        return {batch,at(p),axis(cross(Y,front)),y,axis(front)};
    }
    Model roll(Vec3 p, float angle) const {
        Vec3 up = dial(angle);
        return {batch,at(p),axis(cross(up,Z)),axis(up),z};
    }
    void mesh(Mesh shape, Vec3 p, Vec3 a, Vec3 b, Vec3 c, Finish f) const {
        batch.add(shape, at(p), axis(a),axis(b),axis(c),f.rgb,f.mat,f.glow,f.alpha);
    }
    void box(Vec3 p, Vec3 size, Finish f) const {
        mesh(Mesh::Box,p,X*size.x,Y*size.y,Z*size.z,f);
    }
    void ball(Vec3 p, Vec3 size, Finish f) const {
        mesh(Mesh::Sphere,p,X*size.x,Y*size.y,Z*size.z,f);
    }
    void along(Mesh shape, Vec3 p, Vec3 span, float w, float d, Finish f) const {
        Vec3 b = norm(span);
        Vec3 a = norm(cross(b,std::abs(b.z)<.99f? Z : -Y));
        mesh(shape,p,a*w,span,cross(a,b)*d,f);
    }
    void bar(Vec3 a, Vec3 b, float w, Finish f) const {
        along(Mesh::Box,(a+b)*.5f,b-a,w,w,f);
    }
    void pipe(Vec3 a, Vec3 b, float r, Finish f) const {
        along(Mesh::Cylinder,(a+b)*.5f,b-a,2*r,2*r,f);
    }
    void disc(Vec3 p, Vec3 axis, float r, float depth, Finish f) const {
        along(Mesh::Cylinder,p,axis*depth,2*r,2*r,f);
    }
    void ring(Vec3 p, Vec3 axis, float r, Finish f) const {
        along(Mesh::Ring,p,norm(axis)*(2*r),2*r,2*r,f);
    }
};

// Oversize bay numbers in a rectilinear stencil. Front face is local -Z.
void number(Model m, int n, float h, Finish paint) {
    constexpr int mask[]{0x77,0x24,0x5d,0x6d,0x2e,0x6b,0x7b,0x25,0x7f,0x6f};
    for (int digit=0; digit<2; ++digit) {
        int bits=mask[digit?n%10:n/10];
        float u=digit?.34f:-.34f;
        if (bits==0x24) u-=.12f;
        for(int i=0;i<7;++i) {
            if(!(bits&(1<<i))) continue;
            bool horiz=i%3==0;
            float cx=u+(horiz?0:(i%3==1?-.22f:.22f));
            float cy=horiz?.45f*(1.f-i/3.f):(i<3?.225f:-.225f);
            m.box({h*cx,h*cy,0},horiz?Vec3{h*.54f,h*.1f,.012f}:Vec3{h*.1f,h*.34f,.012f},paint);
        }
    }
}

void rail(Model m, float length) {
    for(float y : {.56f,1.08f}) m.bar({-length/2,y,0},{length/2,y,0},.046f,orange);
    int posts=int(length/2)+1;
    for(int h=0;h<=posts;++h) m.box({length*(h/float(posts)-.5f),.54f,0},{.056f,1.1f,.056f},orange);
    m.box({0,.07f,0},{length,.14f,.061f},graphite);
}

void truss(Model m, float length) {
    for(float y : {-.78f,.78f}) {
        m.box({0,y,0},{length,.25f,.76f},midnight);
        m.box({0,y+.105f,0},{length,.096f,.88f},cobalt);
    }
    int count=int(length/1.5f);
    for(int j=0;j<count;++j) {
        float x=length*(float(j)/count-.5f), y=(j&1)?.72f:-.72f;
        m.bar({x,y,0},{x+length/count,-y,0},.21f,cobalt);
        if(j%2==0) m.box({x,0,0},{.115f,1.45f,.34f},midnight);
    }
    m.box({0,-1.02f,0},{length,.22f,.36f},graphite);
    for(float s : {-1.f,1.f}) m.box({s*length*.365f,-1.16f,0},{3.6f,.06f,.18f},lamp);
}

// Stacked wound copper and laminated steel, mounted in a triangulated service cage.
void inductionTower(Model m) {
    m.disc({0,3.8f,0},Y,1.57f,12,graphite);
    m.disc({0,5.5f,0},Y,1.78f,8,patina);
    for(int i=0;i<32;++i) {
        float y=1.65f+.246f*i;
        m.disc({0,y,0},Y,1.87f,.194f,copper);
        m.disc({0,y+.045f,0},Y,1.878f,.041f,{0xe09362,Mat::Copper});
    }
    for(float y : {1.38f,9.52f}) {
        m.disc({0,y,0},Y,2.05f,.33f,gunmetal);
        m.disc({0,y+.1f,0},Y,2.09f,.065f,zinc);
        m.disc({0,y-.1f,0},Y,2.09f,.065f,graphite);
    }
    m.disc({0,-1.24f,0},Y,3.39f,.39f,midnight);
    m.disc({0,-1,0},Y,3.44f,.13f,gunmetal);
    m.ring({0,-.04f,0},Y,3.37f,orange);
    m.disc({0,10.05f,0},Y,1.7f,.76f,gunmetal);
    m.ring({0,10.85f,0},Y,1.9f,graphite);
    m.ring({0,10.31f,0},Y,1.89f,zinc);
    m.disc({0,10.88f,0},Y,1.28f,1.2f,graphite);
    m.disc({0,11.44f,0},Y,1.45f,.21f,cobalt);
    m.disc({0,-16,0},Y,4.52f,15,cast);
    m.disc({0,-8.63f,0},Y,4.75f,.5f,concrete);
    m.disc({0,-4,0},Y,1.95f,8,gunmetal);
    for(int i=0;i<12;++i) {
        Vec3 v=radial(tau*i/12);
        m.bar(v*3.25f-Y,v*3.25f,.062f,orange);
        m.box(v*1.77f+Y*10.4f,{.12f,1.4f,.12f},graphite);
        m.box(v*1.7f+Y*1.32f,{.21f,.54f,.21f},black);
        m.box(v*1.93f+Y*9.51f,{.36f,.61f,.36f},graphite);
        m.disc(v*2.12f+Y*9.52f,v,.082f,.16f,zinc);
        m.disc(v*1.71f+Y*10.01f,v,.067f,.16f,i%2?lamp:orange);
        if(i%2==0) {
            m.bar(v*2.35f-Y*1.39f,v*3.92f-Y*8.46f,.42f,cobalt);
            m.pipe(v*.9f+Y*11.3f,v*.9f+Y*14,.17f,gunmetal);
        }
    }
    m.disc({0,13.63f,0},Y,1.41f,.59f,graphite);
    m.disc({0,13.38f,0},Y,1.43f,.123f,copper);
    m.box({0,14.54f,0},{3.59f,1.4f,3.37f},midnight);
    m.box({0,14.38f,0},{3.66f,.18f,3.44f},orange);
    // Heavy return conductor, with rolled elbows.
    for(float z : {-.31f,.31f}) {
        Vec3 prev={.68f,11,z};
        for(Vec3 next : {Vec3{2.36f,10.95f,z},{3,10.5f,z},{3.35f,9.5f,z},
                        {3.35f,2,z},{3,1,z},{2.36f,.55f,z},{.68f,.55f,z}}) {
            Vec3 overlap=norm(next-prev)*.053f;
            m.pipe(prev-overlap,next+overlap,.19f,copper);
            prev=next;
        }
    }
}

void vault(Model m) {
    // Deep open clerestory on the sunward side, concrete rib arches and roof louvers.
    for(float s : {-1.f,1.f}) {
        m.box({s*23,-6,68},{1,45,158},cast);
        m.box({s*19,23.5f,68},{3,3,155},concrete);
        m.box({s*14.75f,24.5f,68},{.39f,.92f,155},gunmetal);
        m.box({s*8.75f,24.82f,68},{.24f,.6f,155},midnight);
        m.box({s*11.7f,17.2f,68},{2,.48f,153},concrete);
        m.box({s*11,16.9f,68},{.32f,.22f,153},midnight);
        m.box({s*10.79f,17.49f,68},{.08f,.18f,153},orange);
        for(int i=0;i<14;++i) {
            float z=-7+11.5f*i;
            m.box({s*18.5f,-3.6f,z},{2.8f,48,1.8f},concrete);
            m.bar({s*18.5f,19.7f,z},{s*14.3f,24.1f,z},1.82f,concrete);
            m.box({s*18.5f,19.7f,z},{2.78f,2,1.77f},concrete);
            m.box({s*11.8f,19.93f,z},{.71f,5.42f,.66f},midnight);
            m.bar({s*11.8f,20.2f,z},{s*9.3f,22.72f,z},.37f,cobalt);
        }
    }
    for(int i=0;i<53;++i) {
        float z=-7+i*2.875f;
        m.box({0,25,z},{38,.76f,.6f},concrete);
        if(i%4==0) m.box({0,23.56f,z},{37,1.84f,1.15f},concrete);
        m.box({0,25.32f,z+1.4375f},{36,.12f,.09f},gunmetal);
    }
    for(int i=0;i<22;++i) {
        m.box({i*1.6f-16.8f,25.53f,68},{.11f,.16f,155},gunmetal);
    }
    for(float z : {13.f,58.f,98.f,126.f}) truss(m.offset({0,z>120?21.5f:15.5f,z}),36);
}

void deck(Model m, float length) {
    m.box({0,-1.01f,0},{20,2.02f,length},damp);
    m.box({0,-15,0},{19.8f,26,length-.86f},cast);
    for(float s : {-1.f,1.f}) {
        m.box({s*8.4f,.001f,0},{.31f,.004f,length},graphite);
        m.box({s*8.22f,.003f,0},{.032f,.008f,length},zinc);
        m.box({s*8.58f,.003f,0},{.032f,.008f,length},zinc);
        m.box({s*3.35f,.001f,0},{.11f,.006f,length},ivory);
        m.box({s*3.56f,.001f,0},{.044f,.006f,length},ivory);
        for(float t=-length/2+1;t<length/2-.2f;t+=2) {
            m.box({s*3.8f,.001f,t},{.32f,.006f,.065f},ivory);
            m.box({s*8.4f,.005f,t},{.15f,.01f,.75f},lamp);
        }
    }
}

void launchLip(Model m) {
    m.box({0,-.25f,.012f},{20,.48f,.05f},orange);
    m.box({0,-.61f,.014f},{20,.24f,.066f},graphite);
    m.box({0,-1.64f,.023f},{19.94f,.7f,.085f},midnight);
    m.box({0,.005f,-.41f},{20,.018f,.82f},black);
    m.box({0,.009f,-.91f},{20,.017f,.18f},orange);
    m.box({0,.009f,-.056f},{20,.017f,.101f},orange);
    for(int i=-12;i<=12;++i) {
        float x=i*.8f;
        m.turn({x,.018f,-.41f},.52f).box({},{.35f,.008f,.765f},yellow);
        if(i%2==0) m.box({x,-.61f,.06f},{.5f,.064f,.033f},lamp);
        if(i%4==0) {
            m.box({x,-10.6f,-.3f},{.64f,17,.4f},graphite);
            m.box({x,-10.6f,-.053f},{.24f,16.9f,.19f},cobalt);
        }
    }
}

void arrow(Model m, float w) {
    for (float s : {-1.f,1.f}) {
        m.turn({w*.23f*s,.008f,0},-s*.94f).box({},{w*.12f,.01f,w*.56f},ivory);
    }
}

void dropPad(Model m) {
    m.disc({},Y,1.78f,.015f,graphite);
    m.disc({0,.009f,0},Y,1.69f,.009f,gunmetal);
    m.ring({0,.013f,0},Y,1.56f,orange);
    m.disc({0,.016f,0},Y,1.4f,.012f,black);
    m.disc({0,.023f,0},Y,1.32f,.012f,zinc);
    for(int i=0;i<12;++i) {
        auto d=m.turn({},tau*i/12);
        d.box({0,.024f,1.64f},{.074f,.019f,.23f},i%3?ivory:lamp);
    }
    m.box({0,16.74f,0},{2.97f,8,2.97f},graphite);
    m.box({0,12.58f,0},{3.6f,.56f,3.6f},cobalt);
    m.box({0,12.24f,0},{3.23f,.16f,3.23f},orange);
    m.box({0,12.13f,0},{2.94f,.07f,2.94f},black);
    for(int i=0;i<4;++i) {
        auto d=m.turn({},pi*.5f*i);
        d.box({0,12.08f,1.35f},{1.6f,.08f,.1f},lamp);
        d.box({0,17.2f,1.5f},{.89f,8.35f,.29f},midnight);
        d.box({0,22.09f,1.5f},{.33f,3.5f,.31f},gunmetal);
    }
}

void gallery(Model m, float length, int bays, int firstNumber) {
    float width=length/bays;
    m.box({0,2.1f,1.48f},{length,8.2f,2.8f},cast);
    m.box({0,.42f,.03f},{length,.83f,.22f},gunmetal);
    m.box({0,.86f,-.05f},{length,.09f,.12f},orange);
    m.box({0,8.95f,1.51f},{length,.43f,3.54f},concrete);
    m.box({0,9.23f,-.23f},{length,.12f,.27f},cobalt);
    m.box({0,7.35f,2.85f},{length,2.53f,.12f},black);
    rail(m.offset({0,9.16f,-.21f}),length);
    for(int k=0;k<bays;++k) {
        float w=width*.5f;
        auto b=m.offset({(k+.5f)*width-length/2,0,0});
        b.box({0,7.47f,.84f},{width,2.57f,.17f},glass);
        b.box({0,6.17f,.11f},{width,.42f,.79f},graphite);
        b.box({0,7.42f,.686f},{width,.087f,.13f},graphite);
        b.box({0,8.708f,.28f},{width*.36f,.063f,.15f},lamp);
        for(int p=-3;p<=3;++p) b.box({width*p/7,7.47f,.653f},{.068f,2.57f,.22f},graphite);
        b.box({-w+.81f,6.1f,.88f},{1.6f,12.2f,1.95f},concrete);
        b.box({-w+.81f,14.4f,1.32f},{1.38f,4.6f,.87f},concrete);
        b.bar({-w+.81f,14.17f,1.32f},{-w+.81f,16.9f,4.05f},.84f,cast);
        b.box({-w+.81f,1.57f,-.117f},{1.54f,1.19f,.065f},cobalt);
        b.box({-w+.81f,2.26f,-.119f},{1.54f,.105f,.068f},orange);
        b.box({-w+.81f,6.01f,-.111f},{1.52f,.28f,.05f},midnight);
        if(k%3==0) {
            b.box({w-.97f,3.5f,.054f},{1.88f,5.25f,.095f},cobalt);
            for(int t=0;t<10;++t) {
                b.box({w-.33f,1.28f+t*.47f,.001f},{t%2?.54f:.29f,.08f,.041f},ivory);
            }
            int zone=b.origin.z>=105?4:firstNumber;
            number(b.offset({-.12f,3.55f,.054f}),zone,3.75f,midnight);
        } else if(k%3==1) {
            b.box({.78f,2.53f,.035f},{5.71f,5.1f,.12f},graphite);
            for(int t=0;t<13;++t) b.box({.78f,.24f+t*.351f,-.027f},{5.4f,.295f,.07f},gunmetal);
            b.box({.8f,4.79f,-.082f},{2.9f,.082f,.11f},lamp);
            for(float q: {-1.f,1.f}) b.box({.78f+q*2.7f,1.38f,-.079f},{.21f,2.6f,.16f},yellow);
        } else {
            for(int t=0;t<3;++t) {
                float x=.8f+t*.36f;
                b.pipe({x,.4f,-.05f},{x,8.86f,-.05f},.152f,t==2?copper:graphite);
                for(float h : {1.5f,5.1f,8.64f}) b.disc({x,h,-.05f},Y,.183f,.12f,zinc);
            }
            b.box({-1.6f,3,.023f},{1.07f,4.3f,.149f},cobalt);
        }
    }
}

void sectionFace(Model m, int n) {
    // The tall jamb and high lintel frame a clear 20 m passage.
    for(float side : {-1.f,1.f}) {
        auto jamb=m.offset({side*12.7f,0,0});
        jamb.box({0,4,.26f},{5.4f,25,.5f},concrete);
        jamb.box({0,11.44f,0},{5.42f,2.62f,.068f},cobalt);
        jamb.box({0,10.05f,0},{5.42f,.15f,.055f},orange);
        jamb.box({0,1.2f,0},{5.42f,.42f,.055f},midnight);
        number(jamb.offset({0,6,-.015f}),n,3.84f,midnight);
        jamb.box({-side*2.38f,3.6f,0},{.21f,12.7f,.092f},orange);
    }
}

void testShaft(Model m) {
    launchLip(m.offset({0,0,9}));
    launchLip(m.turn({0,0,34},pi));
    sectionFace(m.offset({0,0,33.42f}),2);
    sectionFace(m.turn({0,0,9.25f},pi),1);
    m.box({0,-24.4f,21.5f},{45,.64f,25.4f},glass);
    for(float s : {-1.f,1.f}) {
        auto side=m.turn({s*15.3f,0,21.5f},s*pi/2);
        side.box({0,-6.14f,0},{25,.6f,3},cast);
        rail(side.offset({0,-5.84f,-1.47f}),25);
        for(float t : {-1.f,1.f}) {
            side.pipe({-12.5f,-7,.67f*t},{12.5f,-7,.67f*t},.41f,graphite);
            auto tower=m.turn({s*12.74f,-1,21.5f+t*6.28f},pi/2);
            inductionTower(tower);
            tower.box({0,15.46f,0},{3.8f,.59f,4.24f},gunmetal);
            tower.box({0,15.07f,0},{3.74f,.19f,3.8f},zinc);
            tower.bar({0,15.2f,s*1.53f},{0,18.1f,s*5.7f},.47f,cobalt);
            tower.bar({0,15.2f,s*1.76f},{0,15.2f,s*5.7f},.44f,midnight);
        }
        side.box({0,14.86f,-2.62f},{23.91f,.38f,1.03f},midnight);
        side.box({0,15.07f,-2.62f},{23.91f,.16f,1.32f},cobalt);
        side.bar({-11.78f,15.2f,-2.62f},{-11.78f,11.44f,-2.62f},.44f,cobalt);
        side.bar({11.78f,15.2f,-2.62f},{11.78f,11.44f,-2.62f},.44f,cobalt);
        side.box({0,14.86f,-3.18f},{9.2f,.104f,.12f},lamp);
        for(int i=0;i<5;++i){
            float z=11.4f+i*5.f;
            m.box({s*9.95f,-10.51f,z},{.3f,1.07f,4.99f},midnight);
            m.box({s*9.75f,-10.51f,z},{.12f,.21f,2.9f},lamp);
            m.bar({s*9.95f,-10.5f,z-2.6f},{s*9.95f,-15.f,z+2.6f},.46f,cobalt);
        }
        m.pipe({s*10.1f,-15,9},{s*10.1f,-15,34},.36f,gunmetal);
    }
    number(m.offset({0,-4.75f,34.41f}),25,3.6f,ivory);
    for(float x : {-3.4f,3.4f}) m.box({x,-4.75f,34.4f},{.18f,3.6f,.08f},orange);
}

void shutter(Model m, int numberId) {
    m.box({0,9,1},{44,32,2},cast);
    m.box({0,5,-.05f},{13,11,.17f},graphite);
    for(int i=0;i<22;++i) {
        m.box({0,.235f+i*.46f,-.16f},{12,.413f,.117f},gunmetal);
    }
    for(float s : {-1.f,1.f}) {
        m.box({s*6.2f,2.2f,-.16f},{.29f,4.4f,.31f},orange);
        m.box({s*6.2f,7.2f,-.16f},{.29f,5.6f,.31f},cobalt);
        m.box({s*4.8f,11.73f,-.19f},{4.25f,.17f,.31f},lamp);
    }
    number(m.offset({0,16.5f,-.018f}),numberId,6,midnight);
}

void weightBridge(Model m) {
    m.box({0,11.4f,0},{20,.48f,1.13f},midnight);
    m.box({0,11.7f,0},{20,.14f,1.38f},cobalt);
    for(float s : {-1.f,1.f}) {
        m.bar({s*1.1f,11.55f,0},{s*5.7f,14.56f,0},.46f,graphite);
        m.pipe({s*.59f,11.35f,0},{s*.59f,14.56f,0},.17f,bright);
        m.box({s*5.48f,11.18f,-.58f},{6.66f,.052f,.085f},lamp);
    }
    m.disc({0,11,0},Z,.89f,1.81f,graphite);
    m.disc({0,11,0},Z,.74f,2.14f,zinc);
    m.disc({0,11,0},Z,.5f,2.2f,orange);
    m.disc({0,11,0},Z,.31f,2.25f,black);
}

} // namespace

void buildArena(Batch& world) {
    world.clear();
    Model m{world};
    vault(m);
    deck(m.offset({0,0,2}),14);
    deck(m.offset({0,0,49.5f}),31);
    deck(m.offset({0,3,103.5f}),77);
    for(float s : {-1.f,1.f}) {
        gallery(m.turn({s*10,0,2},s*pi/2),14,1,1);
        gallery(m.turn({s*10,0,49.5f},s*pi/2),31,3,2);
        gallery(m.turn({s*10,3,103.5f},s*pi/2),77,7,3);
    }
    shutter(m.turn({0,0,-5},pi),1);
    shutter(m.offset({0,3,142}),4);
    testShaft(m);
    weightBridge(m.offset({0,0,58}));
    launchLip(m.turn({0,3,65},pi));
    m.box({0,1.13f,65.02f},{20,2.26f,.046f},cast);
    for(int i=-2;i<=2;++i){
        float x=i*3.6f;
        m.bar({x-.73f,.22f,64.974f},{x,.86f,64.974f},.14f,midnight);
        m.bar({x+.73f,.22f,64.974f},{x,.86f,64.974f},.14f,midnight);
    }
    m.box({0,16.05f,105},{22,2.3f,.86f},concrete);
    m.box({0,15,104.55f},{21.7f,.19f,.082f},orange);
    for(float s : {-1.f,1.f}) {
        m.box({s*10,9,105},{.24f,12,.54f},midnight);
        m.box({s*9.9f,9,104.73f},{.093f,12,.21f},orange);
    }
    dropPad(m.offset({0,0,5.5f}));
    dropPad(m.offset({-5,0,5}));
    for(float x : {-4.5f,4.5f}) {
        dropPad(m.offset({x,0,39}));
        dropPad(m.offset({x,3,73}));
        dropPad(m.offset({x,3,110}));
    }
    for(float z : {2.78f,3.54f,53.66f,54.46f,55.26f}) arrow(m.offset({0,0,z}),1.68f);
    for(float z : {67.f,68.f,101.f,102.f,110.f,111.f}) arrow(m.offset({0,3,z}),1.68f);
}

#include "range_architecture.inl"

namespace {

void testMass(Model m, bool pillar, float height, float width) {
    // Chipped aggregate casting inside a minimal bolted frame.
    float r=width*.5f, h=height*.5f;
    m.box({}, {width,height,width}, pillar?concrete:cast);
    for(int q=0;q<4;++q) {
        Model side=m.turn({},q*pi*.5f);
        for(float s : {-1.f,1.f}) {
            side.box({0,s*(h-.17f),-r},{width+.02f,.14f,.042f},pillar?cobalt:gunmetal);
            side.box({s*(r-.06f),0,-r},{.11f,height,.03f},pillar?cast:graphite);
            for(float b : {-1.f,1.f}) {
                side.box({s*(r-.17f),b*(h-.17f),-r-.02f},{.32f,.32f,.058f},pillar?midnight:orange);
                side.disc({s*(r-.17f),b*(h-.17f),-r-.05f},Z,.062f,.044f,graphite);
            }
        }
        if(pillar) {
            side.box({0,-1.31f,-r},{1.6f,.37f,.018f},orange);
            side.box({0,-1.02f,-r},{1.6f,.093f,.021f},orange);
            for(float s : {-1.f,1.f}) {
                side.bar({s*.69f,1.62f,-r},{0,.95f,-r},.124f,midnight);
                side.bar({s*.69f,2.13f,-r},{0,1.46f,-r},.124f,midnight);
            }
        } else {
            side.box({0,0,-r},{.23f,height,.028f},cobalt);
            side.box({.18f,0,-r},{.05f,height,.021f},ivory);
        }
    }
}

void pendulum(Model m, Vec3 pos) {
    Vec3 up=norm(Vec3{0,11,58}-pos);
    Model head{m.batch,pos,cross(up,Z),up,Z};
    float len=length(pos-Vec3{0,11,58});
    for(float side : {-1.f,1.f}) {
        Vec3 joint{0,len,side*.5f};
        head.pipe({0,.74f,side*.5f},joint,.132f,zinc);
        head.pipe({0,len-2.85f,side*.5f},joint,.22f,graphite);
        head.disc({0,len-2.9f,side*.5f},Y,.24f,.18f,orange);
    }
    head.disc({},Y,1.22f,2.4f,gunmetal);
    head.disc({},Y,1.23f,1.65f,zinc);
    head.disc({0,1.3f,0},Y,.87f,.49f,graphite);
    head.disc({0,1.52f,0},Y,.92f,.12f,copper);
    for(float s : {-1.f,1.f}) {
        head.disc({0,s*.83f,0},Y,1.235f,.16f,orange);
        head.disc({0,s*1.07f,0},Y,1.31f,.29f,graphite);
        head.disc({0,s*1.12f,0},Y,1.325f,.081f,bright);
        head.disc({0,s*1.235f,0},Y,1.04f,.092f,gunmetal);
    }
    for(int i=0;i<16;++i) {
        auto p=head.turn({},tau*i/16);
        p.box({0,0,1.224f},{.063f,1.54f,.041f},gunmetal);
        p.box({0,1.04f,1.29f},{.16f,.14f,.11f},copper);
    }
}

void ramRig(Model m, const Body& b, float t) {
    bool charging=b.state==1, stunned=b.state==3 || b.stasis>0;
    float load=charging?clamp01(1-b.timer):(b.state==2?1.f:0.f);
    Finish warning=stunned?light(0xffcc66,4):light(0xff3810,1.6f+load*8);
    for(float s : {-1.f,1.f}) {
        // Twin rubber tracks with exposed transverse drive motors.
        auto track=m.offset({.75f*s,-.69f,-.08f});
        track.box({},{.47f,.84f,1.8f},black);
        for(float z : {-.9f,0.f,.9f}) {
            track.disc({0,0,z},X,.45f,.48f,black);
            track.disc({s*.21f,0,z},X,.325f,.094f,gunmetal);
            track.disc({s*.27f,0,z},X,.247f,.055f,yellow);
            track.disc({s*.31f,0,z},X,.153f,.07f,graphite);
        }
        for(int p=0;p<10;++p) track.box({0,.41f,p*.2f-.89f},{.504f,.059f,.098f},gunmetal);
        track.box({0,.51f,-.09f},{.56f,.127f,1.67f},yellow);
    }
    m.box({0,-.35f,-.08f},{1.34f,.73f,1.98f},graphite);
    Model cab=m.offset({0,.29f-.21f*load+.011f*std::sin(t*43),-.04f});
    cab.box({0,0,-.19f},{1.26f,1.17f,1.77f},gunmetal);
    cab.box({0,.6f,-.27f},{1.28f,.22f,1.55f},yellow);
    cab.box({0,.32f,.799f},{1.08f,.39f,.48f},black);
    cab.box({0,.32f,1.045f},{.72f,.079f,.041f},warning);
    cab.box({0,.32f,1.061f},{.18f,.144f,.079f},graphite);
    cab.disc({0,.32f,1.099f},Z,.058f,.044f,warning);
    for(int i=0;i<6;++i) cab.box({0,.71f,.03f-i*.13f},{.78f,.081f,.069f},graphite);
    cab.box({0,0,-1.09f},{1.12f,.93f,.1f},black);
    for(int p=-4;p<=4;++p) {
        cab.box({p*.107f,0,-1.145f},{.056f,.8f,.14f},stunned?warning:copper);
    }
    for(float s : {-1.f,1.f}) {
        auto shoulder=cab.roll({s*.56f,.62f,.35f},s*.34f);
        shoulder.box({},{.47f,.33f,1.14f},graphite);
        shoulder.box({0,.15f,.08f},{.52f,.18f,1.08f},yellow);
        shoulder.box({0,.06f,.593f},{.28f,.19f,.065f},gunmetal);
        shoulder.box({0,.06f,.633f},{.19f,.061f,.037f},warning);
        auto prong=cab.turn({s*.72f,-.12f,.79f},-s*.12f).roll({},s*.18f);
        prong.box({},{.51f,.74f,1.27f},graphite);
        prong.box({0,.06f,.53f},{.57f,.99f,.26f},yellow);
        for(float y : {-.21f,.31f}) {
            prong.disc({0,y,.67f},Z,.16f,.068f,black);
            prong.disc({0,y,.71f},Z,.112f,.055f,bright);
            prong.disc({0,y,.755f},Z,.071f,.054f,graphite);
        }
        for(float x : {-.253f,.253f}) prong.box({x,.061f,.68f},{.064f,1.03f,.083f},gunmetal);
        prong.box({0,.061f,.67f},{.49f,.11f,.058f},orange);
        prong.disc({0,.03f,-.84f},Z,.193f,.89f,bright);
        prong.disc({0,.03f,-1.36f},Z,.267f,.62f,copper);
        prong.disc({0,.03f,-1.71f},Z,.283f,.27f,graphite);
        cab.box({s*.739f,.477f,-.48f},{.243f,.41f,.84f},yellow);
        cab.box({s*.686f,.701f,-.61f},{.14f,.081f,.45f},warning);
    }
    cab.box({0,-.39f,1.028f},{1.16f,.47f,.55f},gunmetal);
    for(int i=-2;i<=2;++i) cab.box({i*.186f,-.39f,1.309f},{.086f,.418f,.075f},zinc);
    cab.box({0,-.61f,1.31f},{1.32f,.105f,.2f},black);
    cab.box({0,-.65f,1.4f},{1.4f,.073f,.092f},orange);
}

void gyro(Model m, const Body& b, float t) {
    float load=b.state==1?clamp01(1-b.timer):0;
    Finish aperture=light(0xff3710,3+9*load);
    m.disc({0,-1.48f,0},Y,1.24f,.23f,graphite);
    m.disc({0,-1.28f,0},Y,1.1f,.28f,gunmetal);
    m.disc({0,-1.07f,0},Y,.85f,.25f,copper);
    for(float s : {-1.f,1.f}) {
        auto p=m.offset({s*.96f,-.28f,0});
        p.bar({0,.39f,0},{-s*.34f,-1,.1f},.39f,graphite);
        p.box({0,-.48f,0},{.4f,.77f,.58f},yellow);
        p.disc({0,.49f,0},X,.62f,.35f,graphite);
        p.disc({s*.22f,.49f,0},X,.53f,.18f,yellow);
        p.disc({s*.33f,.49f,0},X,.32f,.09f,gunmetal);
        p.box({0,-.57f,.3f},{.22f,.14f,.061f},lamp);
    }
    Model rotor=m.roll({0,.14f,0},t*(1.34f+load));
    rotor.ball({},{2.18f,2.17f,2.19f},graphite);
    rotor.disc({0,0,.62f},Z,.84f,.72f,gunmetal);
    rotor.ring({0,0,.97f},Z,.774f,copper);
    rotor.disc({0,0,1},Z,.53f,.26f,black);
    rotor.disc({0,0,1.14f},Z,.36f,.076f,aperture);
    rotor.disc({0,0,1.193f},Z,.28f,.048f,graphite);
    rotor.disc({0,0,1.24f},Z,.136f,.09f,aperture);
    for(int i=0;i<10;++i) {
        auto vane=rotor.roll({},tau*i/10);
        Vec3 v=norm(Vec3{0,.74f,.67f});
        vane.mesh(Mesh::Box,{0,.912f,.588f},X*.471f,v*.24f,cross(X,v)*.91f,yellow);
        vane.box({0,.63f,.99f},{.213f,.182f,.068f},graphite);
        vane.box({0,.632f,1.031f},{.124f,.043f,.036f},i%2?aperture:bright);
        vane.box({0,-.81f,-.5f},{.45f,.31f,.62f},gunmetal);
    }
}

void colossus(Model m, const Body& b, float spin, bool failed) {
    bool exposed=b.state==2;
    float tension=b.state==1?clamp01(1-b.timer/1.3f):0;
    Finish signal=failed?black:exposed?light(0xffca50,4):light(0xff430f,1.3f+6*tension);
    // The flywheel is cradled between heavy split pylons. Hinged press hammers
    // lift during lock-in, then drop as the shock front leaves the machine.
    m.box({0,1.82f,.62f},{6.2f,9.1f,3.8f},graphite);
    m.box({0,5.08f,-.34f},{6.75f,1.94f,3.83f},gunmetal);
    m.box({0,6.42f,-.09f},{4.24f,1.24f,3.21f},black);
    m.box({0,7.36f,-.95f},{3.59f,2.4f,2.85f},gunmetal);
    m.box({0,8.52f,-1.17f},{3.67f,.54f,2.87f},yellow);
    m.box({0,7.32f,-2.36f},{3.23f,.85f,.48f},black);
    m.box({0,7.33f,-2.64f},{2.62f,.23f,.11f},signal);
    m.box({0,7.33f,-2.72f},{.42f,.69f,.21f},graphite);
    m.disc({0,7.33f,-2.85f},Z,.28f,.22f,gunmetal);
    m.disc({0,7.33f,-2.97f},Z,.18f,.13f,signal);
    for(int i=0;i<7;++i) m.box({.42f*(i-3),6.36f,-2.44f},{.23f,.36f,.26f},graphite);
    for(float s : {-1.f,1.f}) {
        auto side=m.offset({s*3.93f,0,0});
        side.box({0,-8.5f,0},{2.37f,1,5.4f},gunmetal);
        side.box({0,-7.75f,.2f},{2.32f,.48f,3.7f},yellow);
        side.disc({0,-4,.23f},Y,1.16f,7,graphite);
        side.disc({0,-2.4f,.23f},Y,1.18f,2.7f,zinc);
        for(int i=0;i<9;++i) {
            side.disc({0,-7+i*.36f,.23f},Y,1.19f,.24f,copper);
        }
        side.box({0,2.8f,.64f},{2.36f,7.79f,3.3f},graphite);
        side.box({0,5.1f,-.26f},{2.93f,3.87f,3.12f},yellow);
        side.disc({0,5,-1.92f},Z,1.2f,.69f,graphite);
        side.disc({0,5,-2.25f},Z,.92f,.29f,zinc);
        side.disc({0,5,-2.44f},Z,.51f,.38f,gunmetal);
        side.disc({0,5,-2.65f},Z,.37f,.086f,copper);
        for(int k=0;k<8;++k) {
            Vec3 v=dial(k*pi/4);
            side.disc(v*.69f+Vec3{0,5,-2.41f},Z,.112f,.231f,graphite);
        }
        auto plate=side.roll({s*.77f,6.51f,-.78f},s*.72f);
        plate.box({},{1.66f,1.19f,2.38f},graphite);
        plate.box({0,.53f,-.12f},{2.06f,.62f,2.67f},yellow);
        plate.box({0,.51f,-1.47f},{1.66f,.36f,.16f},black);
        plate.box({0,.51f,-1.56f},{1.32f,.14f,.13f},ivory);
        side.pipe({s*.75f,4.3f,-1},{s*1.87f,2.65f,-1},.22f,gunmetal);
        side.pipe({s*1.87f,2.84f,-1},{s*1.87f,.15f,-1},.22f,copper);
        side.pipe({s*1.87f,.29f,-1},{s*.15f,-1.39f,-1},.221f,graphite);
        for(int k=0;k<6;++k) side.disc({s*1.87f,k*.43f+.41f,-1},Y,.28f,.091f,graphite);
        for(int k=0;k<4;++k) side.box({-s*1.96f,k*.41f+4.41f,-2.31f},{1.24f,.22f,.33f},graphite);
        side.bar({-s*1.18f,6.72f,-2.2f},{-s*2.37f,5.91f,-2.2f},.34f,orange);
        side.disc({0,2.27f,-1.51f},Y,.63f,3.3f,gunmetal);
        side.disc({0,-1.97f+tension,-1.51f},Y,.49f,6.35f-2*tension,bright);
        auto hammer=side.offset({0,-6.27f+tension*2,-1.51f});
        hammer.box({},{1.76f,3.42f,1.65f},yellow);
        hammer.box({0,-1.8f,0},{1.91f,.65f,1.89f},graphite);
        hammer.box({0,-1.42f,-.85f},{1.72f,.27f,.15f},signal);
        for(int k=0;k<4;++k) hammer.box({0,k*.46f-.91f,-.85f},{1.22f,.17f,.19f},graphite);
        for(float q : {-1.f,1.f}) {
            hammer.box({q*.86f,0,-.83f},{.14f,3.24f,.12f},gunmetal);
            hammer.disc({q*.53f,1.15f,-.89f},Z,.19f,.22f,graphite);
            hammer.disc({q*.53f,1.15f,-1.04f},Z,.122f,.12f,zinc);
        }
        hammer.box({0,1.8f,0},{1.27f,.37f,1.51f},graphite);
        hammer.disc({0,2.02f,0},Y,.75f,.15f,orange);
        side.box({-s*1.9f,2.47f,-1.68f},{.72f,4.51f,1.12f},yellow);
        for(int i=0;i<9;++i) side.box({-s*1.91f,.71f+i*.41f,-2.27f},{.64f,.18f,.18f},gunmetal);
    }
    for(int i=0;i<3;++i) {
        m.box({.73f*(i-1),2.58f,-1.45f},{.52f,2.23f,.61f},i<b.hp?signal:black);
    }
    if(failed)return;
    auto hub=m.offset({0,-3,0});
    hub.disc({},Z,3.64f,4.03f,gunmetal);
    hub.disc({0,0,-2.09f},Z,3.25f,.53f,graphite);
    hub.ring({0,0,-2.32f},Z,3.06f,copper);
    hub.disc({0,0,-2.49f},Z,2.31f,.51f,black);
    hub.ring({0,0,-2.78f},Z,2.33f,signal);
    hub.disc({0,0,-2.8f},Z,1.37f,.33f,exposed?signal:graphite);
    hub.disc({0,0,-2.97f},Z,.72f,.33f,exposed?lamp:graphite);
    hub.disc({0,0,-3.14f},Z,.51f,.14f,exposed?signal:gunmetal);
    hub.ring({0,0,-3.22f},Z,.4f,exposed?lamp:copper);
    hub.disc({0,0,-3.24f},Z,.27f,.16f,exposed?lamp:black);
    for(int i=0;i<24;++i) {
        auto tooth=hub.roll({},tau*i/24);
        tooth.box({0,3.33f,-2.09f},{.49f,.55f,.49f},i%2?zinc:yellow);
        tooth.disc({0,3.31f,-2.36f},Z,.125f,.14f,black);
        auto clutch=hub.roll({},tau*i/24+spin);
        clutch.box({0,2.61f,-2.49f},{.41f,.6f,.43f},copper);
        clutch.box({0,exposed?1.87f:1.43f,-2.88f},{.37f,exposed?.76f:1.54f,.46f},
                   exposed?yellow:Finish{0x5d686d});
        clutch.box({0,1.93f,-3.14f},{.21f,.42f,.12f},graphite);
        clutch.disc({0,1.93f,-3.22f},Z,.079f,.11f,zinc);
    }
}

void gate(Model m) {
    m.box({},{20,12,.44f},graphite);
    for(int i=0;i<12;++i) m.box({0,i-5.5f,-.21f},{19.74f,.9f,.12f},gunmetal);
    for(float s : {-1.f,1.f}) {
        m.box({s*7.52f,0,-.26f},{.62f,12,.16f},yellow);
        m.box({s*.14f,0,-.26f},{.26f,12,.17f},black);
        m.box({s*.16f,-3.3f,-.38f},{.06f,4.5f,.081f},red);
        m.box({s*4.05f,-4.01f,-.26f},{6.72f,.09f,.14f},red);
    }
    number(m.offset({0,1,-.36f}),4,4.91f,ivory);
}

// Smaller than a mesh torus at game scale, plasma filaments use a variable
// line weight and let the field fall away in short dashes on the outer rail.
void filament(Model m, Vec3 center, Vec3 axis, float radius, float width,
              Finish color, int steps, float phase=0, float arc=tau, bool dash=false) {
    Vec3 a=norm(cross(axis,std::abs(axis.y)>.9f?X:Y))*radius;
    Vec3 b=cross(norm(axis),a);
    auto point=[&](float t) { return center+a*std::cos(t)+b*std::sin(t); };
    Vec3 prev=point(phase);
    for(int i=1;i<=steps;++i) {
        Vec3 next=point(phase+arc*i/steps);
        if(!dash || i%3!=0) m.bar(prev,next,width,color);
        prev=next;
    }
}

void hand(Model wrist, float open) {
    wrist.disc({0,0,.014f},Z,.072f,.058f,black);
    wrist.disc({0,0,.042f},Z,.076f,.014f,gunmetal);
    wrist.ball({0,0,.091f},{.143f,.09f,.154f},black);
    wrist.box({0,.028f,.105f},{.125f,.041f,.097f},gunmetal);
    wrist.box({0,.052f,.105f},{.102f,.011f,.071f},graphite);
    wrist.box({0,.059f,.1f},{.087f,.006f,.012f},orange);
    for(int k=-1;k<=1;++k) wrist.box({k*.026f,.061f,.122f},{.015f,.006f,.018f},gunmetal);
    for(float side : {-1.f,1.f}) {
        wrist.disc({side*.068f,.006f,.08f},X,.032f,.018f,graphite);
        wrist.disc({side*.079f,.006f,.08f},X,.018f,.007f,zinc);
    }
    // Independent metacarpals and three hinged segments per finger. The palm
    // extends only while the arrest field is open.
    constexpr float lengths[]{.099f,.108f,.102f,.085f};
    for(int i=0;i<4;++i) {
        float u=i-1.5f;
        Vec3 knuckle={u*.033f,.014f,.151f-.007f*std::abs(u)};
        wrist.ball(knuckle,{.039f,.055f,.044f},black);
        wrist.disc(knuckle+Y*.027f,Y,.0135f,.008f,i==0?orange:zinc);
        auto finger=wrist.turn(knuckle,u*(.062f+.29f*open));
        Vec3 start{};
        for(int j=0;j<3;++j) {
            float angle=(.26f+.88f*j)*(1-open)-open*(.88f-.146f*j);
            Vec3 v=forward(0,-angle);
            float len=lengths[i]*(j?.29f:.42f);
            Vec3 end=start+v*len;
            finger.pipe(start,end,.0145f,black);
            finger.pipe(start+v*.003f,end-v*.004f,.016f,j==0?gunmetal:graphite);
            finger.ball(end,{.029f,.029f,.029f},black);
            if(j<2) finger.disc(end,X,.008f,.032f,zinc);
            start=end;
        }
    }
    auto thumb=wrist.turn({-.049f,-.008f,.071f},-.34f-open*.9f);
    thumb.ball({0,0,.016f},{.064f,.059f,.078f},black);
    thumb.pipe({0,0,.021f},{0,-.013f,.076f},.023f,gunmetal);
    thumb.disc({0,-.013f,.077f},X,.021f,.046f,black);
    thumb.disc({0,-.013f,.077f},X,.014f,.049f,gunmetal);
    thumb.disc({0,-.013f,.077f},X,.0061f,.053f,copper);
    thumb.pipe({0,-.013f,.077f},{.021f,-.039f,.102f},.019f,graphite);
    thumb.ball({.021f,-.039f,.102f},{.036f,.036f,.036f},black);
}

Vec3 capacitor(Batch& batch, const State& s, const View& view, const std::vector<Fx>& effects) {
    float reach=s.player.grabTime>0?.94f:0, kick=0;
    for(const Fx& fx:effects) {
        if(fx.age>.38f) continue;
        if(fx.event.cue==Cue::Fire || fx.event.cue==Cue::Overheat)
            kick=std::max(kick,std::exp(-fx.age*11));
        if(fx.event.cue==Cue::Catch || fx.event.cue==Cue::Perfect)
            reach=std::max(reach,clamp01(1-fx.age*3.1f));
    }
    float t=s.time;
    float stride=s.player.grounded?clamp01(length(s.player.vel)/10):0;
    float load=clamp01(s.bank.power()/35000), heat=s.bank.heat;
    bool armed=s.bank.power()>0;
    float vent=clamp01((heat-.65f)/.35f);
    float sway=.013f*stride*std::sin(12*t);
    float bob=.004f*std::sin(3*t)+.014f*stride*std::cos(24*t)
              -.022f*std::clamp(s.player.vel.y/12,-1.f,1.f)+vent*.002f*std::sin(t*104);
    float lateral=std::clamp(view.aspect/(16.f/9),.67f,1.08f);
    Model eye{batch,view.eye,view.right,view.up,view.dir};
    Vec3 wrist={(.36f-.119f*reach+.02f*kick+sway)*lateral,
                 -.271f+bob+.049f*reach+.029f*kick+.014f*load,.486f+.101f*reach-.032f*kick};
    Vec3 dir=norm(wrist-Vec3{.563f*lateral,-.44f,.008f});
    Vec3 right=norm(cross(Y,dir));
    auto arm=Model{batch,eye.at(wrist),eye.axis(right),eye.axis(cross(dir,right)),eye.axis(dir)}
        .roll({},.34f-.19f*reach+.069f*std::sin(t*2.7f));
    hand(arm.turn({},-.16f),reach);

    // Armored sleeve, shock isolators and exposed copper windings.
    arm.disc({0,0,-.39f},Z,.104f,.43f,black);
    arm.disc({0,0,-.23f},Z,.12f,.081f,orange);
    arm.disc({0,0,-.135f},Z,.1f,.211f,graphite);
    arm.disc({0,0,-.031f},Z,.089f,.072f,gunmetal);
    for(float z : {-.261f,-.202f,-.057f,-.024f}) {
        arm.disc({0,0,z},Z,z<-.18f?.124f:.108f,.018f,gunmetal);
        arm.disc({0,0,z+.009f},Z,z<-.18f?.121f:.104f,.006f,zinc);
    }
    Finish hot=light(heat>.78f?0xff3714:0xffb636,(1.6f+3*load+3.4f*vent)*(1+.12f*std::sin(t*17)));
    Finish energy=armed?hot:(kick>.13f?light(0x55ccff,6):copper);
    for(int i=0;i<10;++i) {
        float z=-.182f+i*.0128f;
        arm.disc({0,0,z},Z,.105f,.0093f,copper);
        arm.disc({0,0,z+.006f},Z,.103f,.0033f,energy);
    }
    for(int i=0;i<6;++i) {
        auto bus=arm.roll({},i*tau/6);
        bus.box({0,.107f,-.141f},{.036f,.024f,.204f},graphite);
        bus.box({0,.122f,-.141f},{.022f,.009f,.186f},gunmetal);
        bus.box({0,.129f,-.119f},{.009f,.004f,.101f},armed?energy:orange);
        for(float z : {-.218f,-.044f}) bus.disc({0,.127f,z},Y,.0086f,.012f,zinc);
    }
    // Split projection rails bracketing the hand, with a bore light at each tip.
    for(float side : {-1.f,1.f}) {
        auto rail=arm.roll({},side*2.18f);
        rail.box({0,.099f,.001f},{.054f,.041f,.131f},graphite);
        rail.box({0,.119f,-.004f},{.04f,.011f,.085f},orange);
        rail.box({0,.126f,-.004f},{.022f,.005f,.036f},graphite);
        for(float z : {-.031f,.025f}) rail.disc({0,.127f,z},Y,.006f,.009f,zinc);
        rail.disc({0,.099f,.067f},Z,.022f,.049f,zinc);
        for(int i=0;i<4;++i) rail.disc({0,.099f,.049f+i*.011f},Z,.026f,.006f,copper);
        rail.disc({0,.099f,.097f},Z,.024f,.024f,black);
        rail.disc({0,.099f,.113f},Z,.018f,.012f,armed?energy:lamp);
    }
    // Segmented thermal gauge and the direction of the banked vector, resolved
    // into the local plane of the wrist as the player slews or brakes.
    for(int i=0;i<14;++i) {
        auto meter=arm.roll({},-.91f+i*.14f);
        meter.box({0,.129f,-.239f},{.0125f,.004f,.022f},i<heat*14?energy:black);
    }
    if(armed || reach>.2f) {
        float pointer=std::atan2(dot(s.bank.impulse,arm.x),dot(s.bank.impulse,arm.y));
        filament(arm,{0,0,-.015f},Z,.144f,.0028f,hot,42,pointer-1.24f,2.48f);
        arm.roll({},pointer).box({0,.146f,-.015f},{.009f,.023f,.009f},lamp);
    }
    return arm.at({-.044f,.003f,.195f});
}

void containment(Model fx, Vec3 pos, float r, float t) {
    for(int i=0;i<3;++i) {
        Vec3 axis=norm(radial(t*2+i*tau/3)*.65f+Y);
        float speed=i==1?-4.f:3.f;
        filament(fx,pos,axis,r,.009f*r,light(0xffda86,5.2f,.94f),56,t*speed);
        filament(fx,pos,axis,r*1.04f,.004f*r,light(0xfff8e7,7,.85f),34,t*speed,3.8f);
        filament(fx,pos,axis,r*1.085f,.014f*r,light(0xffd166,3,.52f),36,-t*speed,5.1f,true);
    }
    for(int i=0;i<36;++i) {
        Vec3 p=pos+r*(radial(i*2.445f+t*.47f)*(1.09f+.23f*std::sin(i+t*2))
                    +Y*(.83f*std::sin(i*4.38f+t*3)));
        fx.bar(p,p+Y*(r*.038f),r*.009f,light(0xffdf8f,6,.86f));
    }
}

#include "range_machines.inl"

void field(Model fx, const Body& b, const View& view, bool selectable, const State& s) {
    using enum Kind;
    float time=s.time;
    Vec3 p=b.pos;
    float d=length(p-view.eye);
    if(b.stasis>0) {
        containment(fx,p,std::max(.35f,b.half.x*1.58f),time);
        return;
    }
    if(b.friendly || d>34) return;
    Vec3 dir=norm(b.vel);
    if(b.kind==Block) {
        if(b.state==1) return;
        Vec3 pad={p.x,s.level?.073f:b.home.y-11.93f,p.z};
        if(s.level!=1||b.home.z!=12)
            fx.ring(pad,Y,1.58f,light(0xff7816,3,.56f+.34f*std::sin(time*20)));
        if(length(b.vel)<1.5f) return;
        for(float s : {-1.f,1.f}) for(float h : {-1.f,1.f}) {
            Vec3 edge=p+Vec3{s*(b.half.x+.04f),0,h*(b.half.z+.04f)};
            fx.bar(edge,edge+Y*1.78f,.019f,light(0xffc674,2,.56f));
        }
    }
    if(b.kind==Ram && b.state==1) {
        Model lane=fx.turn({p.x,p.y-1.11f,p.z},b.yaw);
        for(float side : {-1.f,1.f}) {
            for(int i=0;i<14;++i) {
                lane.box({side*1.03f,0,1.9f+i*1.58f},{.097f,.039f,1.24f},
                         light(0xff4a0f,2.4f,.55f+.4f*std::sin(i+b.timer*18)));
            }
        }
    }
    if(b.kind==Gyro && s.level && d<40)
        fx.ring(p+forward(b.yaw,0)*1.34f+Y*.14f,forward(b.yaw,0),.48f,light(0xffb455,2.4f,.83f));
    if(b.kind==Gyro && b.state==1) {
        // Stop the sight line short of the near plane, even as the player
        // moves through the locked heading during the one-second wind-up.
        float range=std::hypot(view.eye.x-p.x,view.eye.z-p.z);
        if(range>3) {
            Vec3 end=p+forward(b.yaw,0)*std::min(range-2.2f,26.f);
            end.y=view.eye.y-.72f;
            fx.pipe(p,end,.011f,light(0xff4227,3,.35f));
        }
        fx.ring(p,forward(b.yaw,0),1.42f+.66f*b.timer,light(0xff5422,2,.5f));
    }
    if(b.kind==Boss && b.state==1 && !s.finale) {
        float r=.74f+b.timer*5.2f;
        filament(fx,p-Vec3{0,8.85f,3},Y,r,.086f,light(0xff540f,3,.86f),72,time,tau,true);
    }
    if(b.kind==Boss && b.state==2 && s.level==6 && !s.finale) {
        Vec3 clutch=p-Vec3{0,3,3.4f};
        filament(fx,clutch,Z,2.1f,.07f,light(0xffdd66,4,.78f),72,-time*2,tau,true);
        filament(fx,clutch,Z,1.16f+.15f*std::sin(time*10),.044f,light(0xfffaeb,4,.86f),48);
    }
    if((b.kind==Shard||b.kind==Shell)&&b.tier==1&&!b.friendly&&length(b.vel)>1) {
        fx.bar(p,p-dir*1.84f,.07f,light(0xff4920,5,.83f));
        filament(fx,p,dir,.64f,.038f,light(0xffce48,5,.94f),48,time*3,tau,true);
        fx.ring(p,dir,.7f,light(0xff9d42,4,.77f));
    }
    if(length(b.vel)<1.5f || (b.kind==Shard && !selectable)) return;
    float r=std::max(.21f,b.half.x*1.28f);
    Vec3 lead=p+dir*(b.half.x+.059f);
    if(b.kind==Block || b.kind==Shell || b.kind==Pendulum || b.kind==Ram ||
       b.kind==Girder || (b.kind==Lift&&b.vel.y>0)) {
        fx.ring(lead,dir,r,light(0xffcd6c,2,selectable?.78f:.48f));
        fx.ring(lead-dir*.18f,dir,r*1.06f,light(0xfffae7,2,.22f));
    }
    if(selectable) {
        Vec3 facing=norm(view.eye-p);
        float size=b.kind==Block?r*1.17f:r;
        filament(fx,p,facing,size,.022f,light(0xffcf5a,3.6f,.87f),60,time*2,tau,true);
        filament(fx,p,facing,size*1.045f,.009f,light(0xffefcf,5,.95f),48);
    }
}

void renderBody(Model m, Model fx, const Body& b, const State& s, const View& view, bool target) {
    using enum Kind;
    float t=s.time;
    Model local=m.offset(b.pos);
    float distance=length(view.eye-b.pos);
    switch(b.kind) {
        case Block: case Pillar:
            if(b.kind==Block&&s.level)dropTower(m,fx,b,s.level,t);
            if(b.kind==Pillar&&s.level==5)resonator(local,t,s.pulse);
            else if(distance<51) {
                local.z*=b.half.z/b.half.x;
                testMass(local,b.kind==Pillar,b.half.y*2,b.half.x*2);
            }
            else local.box({},b.half*2,cast);
            break;
        case Pendulum:
            if(s.level==2)surgeWeight(m,b);
            else pendulum(m,b.pos);
            break;
        case Hopper: mortarHopper(m.turn(b.pos,b.yaw),fx,b,t,view); break;
        case Lift: if(distance<84)brakeCarriage(m,fx,b,t); break;
        case Girder: craneGirder(m,fx,b,t); break;
        case Striker: if(distance<92)striker(m,fx,b,t); break;
        case Gyro: gyro(m.turn(b.pos,b.yaw),b,t); break;
        case Ram: ramRig(m.turn(b.pos,b.yaw),b,t); break;
        case Boss:
            colossus(local,b,s.level==6?s.spin:t*(4-b.hp),s.finale>0);
            if(s.finale>0)rotorFailure(local,fx,b.pos-Y*3,s.finale,s.spin);
            break;
        case Gate:
            if(s.level)gateLock(local,b,t,0);
            else gate(local);
            break;
        case Slug: case Shell: {
            float r=b.half.x;
            bool round=b.kind==Shell;
            local.ball({},{2*r,2*r,2*r},round?graphite:lamp);
            if(length(b.vel)>0) {
                Vec3 dir=norm(b.vel);
                if(round) local.disc({},dir,r*1.03f,.083f,red);
                fx.bar(b.pos,b.pos-dir*(round?1.31f:2.55f),r*.65f,
                       b.friendly?light(0x67dcff,8,.93f):light(0xff8234,5,.8f));
            }
            break;
        }
        case Shard:
            local.turn({},b.yaw).roll({},b.yaw*.82f).mesh(Mesh::Chip,{},X*(b.half.x*2),
                Y*(b.half.y*2),Z*(b.half.z*2),b.friendly?lamp:b.tier==1?light(0xffb534,3):(b.id%3?concrete:cast));
            if(distance<6.4f && b.state!=1 && !b.friendly && length(b.vel)>1.5f)
                fx.bar(b.pos,b.pos-norm(b.vel)*.27f,.019f,light(0xffc257,3,.78f));
            break;
        case Wave: {
            float r=std::max(.04f,b.half.x);
            for(int i=0;i<3;++i) {
                float radius=std::max(.04f,r-.105f*i);
                filament(fx,b.pos+Y*(.096f+.226f*i),Y,radius,.089f,
                         light(i?0xff6216:0xffe6a8,4,.9f),120);
            }
            fx.disc(b.pos+Y*.29f,Y,r,.52f,light(0xff6310,2,.094f));
            break;
        }
    }
    if(b.kind!=Wave && b.kind!=Slug && b.kind!=Gate) field(fx,b,view,target,s);
}

// Transients are stateless functions of the simulation event and its age.
// Reloading a checkpoint therefore cannot restore a trail from a prior attempt.
void burst(Model fx, Vec3 p, uint32_t seed, float age, float speed, int count, uint32_t rgb) {
    if(age>=.69f) return;
    for(int i=0;i<count;++i) {
        float phase=(i+seed%17)*2.39996f;
        float lifetime=.3f+.39f*std::abs(std::cos(i*91.13f));
        if(age>lifetime) continue;
        float fade=1-age/lifetime;
        Vec3 v=(radial(phase)+Y*(.17f+std::sin(phase*i)))*(speed*(.67f+.33f*std::cos(i*9.3f)));
        Vec3 q=p+v*age-Y*(age*age*10);
        fx.bar(q,q+norm(v)*(.16f*fade),.026f*fade,light(rgb,5,fade));
    }
}

void discharge(Model fx, const Fx& effect, Vec3 muzzle, const View& view, const std::vector<Fx>& recent,int level) {
    const Event& e=effect.event;
    float age=effect.age;
    if(age>=.31f || length(e.dir)<.1f) return;
    bool fast=e.value>250;
    float glow=clamp01(1-age/.31f);
    Vec3 start=e.kind==Kind::Slug || e.kind==Kind::Shard?muzzle:e.pos;
    float distance=std::min(68.f,std::max(1.35f,e.value*(age+dt)));
    // Clip the trail to the first non-piercing hit and the hall boundaries.
    for(const Fx& hit:recent) {
        if(hit.age>age || (hit.event.cue!=Cue::Hit && hit.event.cue!=Cue::Kill)) continue;
        if(hit.event.kind==Kind::Block || dot(hit.event.dir,e.dir)<.94f) continue;
        float along=dot(hit.event.pos-e.pos,e.dir);
        if(along>0) distance=std::min(distance,along);
    }
    auto clip=[&](float a,float v,float l,float h) {
        if(std::abs(v)>.001f) distance=std::min(distance,((v>0?h:l)-a)/v);
    };
    clip(e.pos.x,e.dir.x,-10,10);
    clip(e.pos.y,e.dir.y,level?-12.f:e.pos.z<65?0.f:3.f,level==4?428.f:25.f);
    clip(e.pos.z,e.dir.z,-5,142);
    Vec3 end=e.pos+e.dir*std::max(distance,.1f);
    if(std::min(dot(start-view.eye,view.dir),dot(end-view.eye,view.dir))<.42f) return;
    Vec3 dir=norm(end-start);
    if(length(dir)<.5f) return;
    float thick=fast?.011f:.007f;
    fx.pipe(start,end,thick*glow,light(0xe8ffff,7,glow));
    fx.pipe(start,end,2*thick*glow,light(0x38bdf8,4,.45f*glow));
    fx.pipe(start,end,4*thick*glow,light(0x39cfff,3,.14f*glow));
    Vec3 right=norm(cross(dir,std::abs(dir.y)<.8f?Y:X));
    Vec3 up=cross(dir,right);
    int n=fast?8:3;
    for(int i=0;i<n;++i) {
        float f=i/float(n);
        float a=tau*f+age*7;
        Vec3 normal=right*std::cos(a)+up*std::sin(a);
        float r=(.145f+age*1.89f)*(1+.12f*i);
        fx.bar(start,end+normal*r,.009f,light(0x4cd5ff,3.5f,glow*.81f));
        if(fast) fx.ring(start+(end-start)*(1-f),dir,r*(.5f+.5f*f),light(0x5bddff,3,glow*.56f));
    }
}

void transient(Model fx, const Fx& effect, Vec3 muzzle, const View& view, const std::vector<Fx>& recent,int level) {
    const Event& e=effect.event;
    float age=effect.age;
    if(age>=.71f) return;
    Vec3 p=e.pos;
    switch(e.cue) {
        case Cue::Perfect: case Cue::Catch:
            if(age<.24f && dot(p-view.eye,view.dir)>.42f) {
                float fade=1-age/.24f;
                fx.pipe(muzzle,p,.007f,light(0xffd985,4,fade));
                fx.ring(p,e.dir,.3f+age*9,light(0xffd166,5,fade));
            }
            burst(fx,p,e.id,age,7,48,0xffd166);
            break;
        case Cue::Fire: discharge(fx,effect,muzzle,view,recent,level); break;
        case Cue::Inject: {
            Vec3 core=p-Z*.38f;
            float fade=clamp01(1-age/.41f);
            if(fade>0) {
                fx.pipe(muzzle,core,.045f*fade,light(0xffedb6,8,fade));
                fx.pipe(muzzle,core,.128f*fade,light(0xffb129,5,.45f*fade));
                for(int k=1;k<=8;++k)
                    fx.ring(muzzle+(core-muzzle)*(k/8.f),Z,.28f*k*fade,light(0xffedcf,5,.85f*fade));
            }
            burst(fx,core,e.id,age,22,121,0xffcb53);
            break;
        }
        case Cue::Deflect: {
            Vec3 hit=p-e.dir*1.31f;
            burst(fx,hit,e.id,age,8,32,0xff9f22);
            if(age<.21f) {
                Vec3 normal=norm(Vec3{-e.dir.x,.56f,-e.dir.z});
                Vec3 skip=e.dir-normal*(2*dot(e.dir,normal));
                fx.bar(hit,hit+skip*(.48f+age*.63f*e.value),.035f,light(0xffb32d,5,1-age/.21f));
            }
            break;
        }
        case Cue::Pulse:
            if(age<.51f)filament(fx,p+Y*.21f,Y,.42f+age*38,.12f,
                light(0xff7c18,2,.75f*(1-age/.51f)),80);
            break;
        case Cue::Arrest:
            if(age<.49f)fx.ring(p-Y*.17f,Y,.32f+age*11,light(0xffdb82,4,.81f*(1-age/.49f)));
            burst(fx,p,e.id,age,11,52,0xffefa0);
            break;
        case Cue::Vent: case Cue::Overheat:
            if(age<.31f) fx.ring(p+Y*.15f,Y,.21f+age*14,
                light(e.cue==Cue::Vent?0x52d2ff:0xff450b,4,1-age/.31f));
            burst(fx,p,e.id,age,9,38,0xffd166);
            break;
        case Cue::Hit: case Cue::Break: case Cue::Kill:
            if(e.kind==Kind::Gate&&level==1) {
                burst(fx,{0,1.65f,p.z-.6f},e.id,age,14,80,0xffc777);
            } else if(e.kind==Kind::Block) {
                if(age<.35f)
                    fx.ring(p-Y*.93f,Y,1+age*4.6f,light(0xffedc9,1,.42f*(1-age/.35f)));
            } else {
                if(e.kind==Kind::Boss) p-={0,3,3};
                if(age<.27f) {
                    Vec3 axis=length(e.dir)>.5f?e.dir:Z;
                    fx.ring(p,axis,.34f+age*11,light(0x5fdcff,5,1-age/.27f));
                    float diameter=.37f+age*4;
                    fx.ball(p,{diameter,diameter,diameter},light(0x68cfff,3,(1-age/.27f)*.13f));
                }
                burst(fx,p,e.id,age,17,e.cue==Cue::Kill?86:39,0xffca78);
            }
            break;
        default: break;
    }
}

} // namespace

void buildFrame(Batch& dynamic, Batch& transparent, Batch& gauntlet, const Game& game,
                const View& view, const std::vector<Fx>& effects) {
    dynamic.clear();
    transparent.clear();
    gauntlet.clear();
    Model world{dynamic}, fx{transparent};
    const Body* target=game.catchTarget();
    for(uint32_t slot=0;slot<game.s.bodies.size();++slot) {
        const Body& body=game.s.bodies[slot];
        if(!body.active&&body.kind==Kind::Gate&&game.s.level==1) {
            for(const auto& e:effects)if(e.age<.62f && e.event.cue==Cue::Hit&&e.event.id==body.id) {
                dynamic.startBody(slot,body.id);
                gateLock(world.offset(body.pos),body,game.s.time,e.age);
                break;
            }
            continue;
        }
        if(!body.active&&!(game.s.finale>0&&body.kind==Kind::Boss))continue;
        if(game.s.finale>0&&(body.kind==Kind::Wave||body.kind==Kind::Shell))continue;
        dynamic.startBody(slot,body.id);
        if(game.s.finale>0&&body.kind==Kind::Shard) {
            // Gameplay freezes on the final injection. Settle the remaining
            // airborne fragments instead of freezing an explosion in midair.
            Body fragment=body;
            float t=game.s.finale;
            fragment.pos+=body.vel*std::min(t,.37f)-Y*(10.5f*t*t);
            fragment.pos.y=std::max(fragment.pos.y,body.half.y);
            fragment.tier=0;
            fragment.stasis=0;
            fragment.vel={};
            renderBody(world,fx,fragment,game.s,view,false);
        } else renderBody(world,fx,body,game.s,view,&body==target);
    }
    if(game.s.level==4||game.s.level==5) {
        dynamic.startBody(uint32_t(game.s.bodies.size()),0);
        for(const auto& b:game.s.bodies)if(b.kind==Kind::Striker)
            strikerMount(world,b,game.s.level);
    }
    if(game.s.level==6) {
        dynamic.startBody(uint32_t(game.s.bodies.size()),0);
        damFace(world,game.s);
    }
    Vec3 emitter=capacitor(gauntlet,game.s,view,effects);
    for(const Fx& effect:effects) transient(fx,effect,emitter,view,effects,game.s.level);
}
} // namespace ib
