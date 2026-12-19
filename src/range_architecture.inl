// K-Range 04. Permanent structure, sightlines and painted test instrumentation.
// Included after the model primitives in scene.cpp. All coordinates in metres.
namespace {
namespace range {
constexpr Finish limestone{0xdad7c3,Mat::Concrete}, shale{0x737979,Mat::Concrete},
    seal{0xb4b7b2,Mat::Floor}, moss{0x456668,Mat::Paint}, steelBlue{0x284552,Mat::Steel},
    safety{0xff710c}, coal{0x19262b}, bone{0xfff4d0}, vermilion{0x9d3020},
    hazardLamp{0xff8e32,Mat::Light,2.1f}, ice{0xadffff,Mat::Light,1.9f},
    go{0x5fffc9,Mat::Light,2.7f};

// A condensed, single-stroke engineering alphabet painted directly on geometry.
// Points are pairs on a 4 by 7 grid. Spaces lift the pen between strokes.
const char* glyph(char c) {
    switch(c) {
    case 'A':return "070310304347 0545";
    case 'B':return "07003041423303 3344463707";
    case 'C':return "42413010010617374645";
    case 'D':return "07002042452707";
    case 'E':return "40000747 0333";
    case 'F':return "400007 0333";
    case 'G':return "41301001061737464424";
    case 'H':return "0007 0343 4047";
    case 'I':return "0040 2027 0747";
    case 'J':return "404637170605";
    case 'K':return "0007 4004 1347";
    case 'L':return "000747";
    case 'M':return "0700234047";
    case 'N':return "07004740";
    case 'O':case '0':return "100106173746413010";
    case 'P':return "07003041433404";
    case 'Q':return "100106173746413010 2547";
    case 'R':return "07003041423303 2347";
    case 'S':return "413010010213334446371706";
    case 'T':return "0040 2027";
    case 'U':return "000617374640";
    case 'V':return "0003274340";
    case 'W':return "00071723374740";
    case 'X':return "0047 0740";
    case 'Y':return "002340 2327";
    case 'Z':return "00400747";
    case '1':return "022027 0747";
    case '2':return "0201103041420747";
    case '3':return "004023334446371706";
    case '4':return "300444 3037";
    case '5':return "400003334446371706";
    case '6':return "40300106173746443303";
    case '7':return "004017";
    case '8':return "130201103041423313041737464433";
    case '9':return "07444341301001021343";
    case '-':return "0343";
    case '+':return "0343 2125";
    case '/':return "0740";
    case '.':return "2627";
    default:return "";
    }
}
float textWidth(const char* label) {
    float w=0;
    for(;*label;++label) w+=*label==' '?3.6f:6.25f;
    return w-2.25f;
}
void paint(Model m,const char* label,float h,float maxWidth,Finish ink) {
    float span=textWidth(label),sx=std::min(h/7,maxWidth/span),sy=h/7;
    float w=.91f*std::min(sx,sy);
    float start=-span*.5f;
    for(;*label;++label) {
        const char* pt=glyph(*label);
        Vec3 last{};
        bool stroke=false;
        for(;*pt;) {
            if(*pt==' ') {stroke=false;++pt;continue;}
            Vec3 next{sx*(start+pt[0]-'0'),sy*(3.5f-(pt[1]-'0')),0};
            if(stroke) {
                Vec3 step=next-last,dir=norm(step);
                m.mesh(Mesh::Box,(next+last)*.5f,cross(dir,Z)*w,step+dir*(.77f*w),Z*.012f,ink);
            }
            last=next;stroke=true;pt+=2;
        }
        start+=*label==' '?3.6f:6.25f;
    }
}
Model horizontal(Model m,Vec3 p) {
    return {m.batch,m.at(p),m.x,m.z,-m.y};
}
// A suspended destination board with two enamel strips and four mounting bolts.
void board(Model m,const char* title,const char* state,float width,Finish tag) {
    float h=width*.212f;
    m.box({0,0,.12f},{width,h,.24f},graphite);
    m.box({0,.165f*h,-.014f},{width*.982f,h*.59f,.04f},coal);
    m.box({0,-.292f*h,-.014f},{width*.982f,h*.33f,.04f},tag);
    paint(m.offset({0,h*.167f,-.049f}),title,h*.34f,width*.88f,bone);
    paint(m.offset({0,-h*.296f,-.049f}),state,h*.164f,width*.89f,ivory);
    for(float side:{-1.f,1.f}) {
        m.box({side*width*.477f,h*.16f,-.041f},{width*.009f,h*.33f,.028f},lamp);
        for(float t:{-1.f,1.f})m.disc({side*width*.495f,t*h*.437f,-.003f},-Z,.033f,.025f,zinc);
    }
}
float irregular(unsigned i) {
    i+=0x62be9acdu;
    i^=i>>17; i*=0xed5ad4bbu; i^=i>>11; i*=0xac4c1b51u; i^=i>>15;
    return float(i&65535)/65535;
}
void crack(Model m,float run,int seed,Finish ink=black) {
    Vec3 a{};
    for(int i=1;i<=12;++i) {
        Vec3 b{run*i/12,(irregular(i+seed)-.5f)*run*.096f,0};
        auto fissure=[&](Vec3 start,Vec3 end,float w) {
            Vec3 d=end-start;
            m.mesh(Mesh::Box,(start+end)*.5f,cross(norm(d),Z)*w,d*1.022f,Z*.008f,ink);
        };
        fissure(a,b,.007f+run*.006f*(1.f-i/14.f));
        if((i+seed)%3==0) {
            float s=i%2?-1.f:1.f;
            Vec3 c=b+Vec3{.036f,s*.061f,0}*run;
            fissure(b,c,.004f+.0026f*run);
            fissure(c,c+Vec3{.068f,s*.036f,0}*run,.003f+.0017f*run);
        }
        a=b;
    }
}
void stripes(Model m,float width,float depth) {
    m.box({},{width,depth,.028f},black);
    int n=int(width/depth*.84f);
    for(int i=0;i<n;++i) {
        auto stripe=m.roll({width*((i+.5f)/n-.5f),0,-.018f},.41f);
        stripe.box({},{.61f*depth,.83f*depth,.015f},yellow);
    }
}
void track(Model m,float begin,float end,Finish surface,Finish color) {
    float d=end-begin;
    auto model=m.offset({0,0,(begin+end)*.5f});
    model.box({0,-.86f,0},{20,1.72f,d},surface);
    for(float side:{-1.f,1.f}) {
        model.box({side*9.76f,0,0},{.48f,.029f,d},color);
        model.box({side*9.42f,0,0},{.123f,.019f,d},graphite);
        model.box({side*7.23f,0,0},{.36f,.016f,d},gunmetal);
        for(float t:{-.2f,.2f})model.box({side*7.23f+t,.006f,0},{.05f,.018f,d},zinc);
        model.box({side*3.23f,0,0},{.058f,.013f,d},ivory);
        model.box({side*3.39f,0,0},{.153f,.013f,d},color);
        for(float z=begin+.55f;z<end-.3f;z+=1) {
            m.box({side*3.64f,.004f,z},{.17f,.015f,.033f},ivory);
            if(int(z-begin)%4==0) {
                m.box({side*7.23f,.017f,z},{.26f,.015f,.5f},black);
                m.box({side*7.23f,.026f,z},{.177f,.009f,.41f},lamp);
            }
        }
    }
}
void exitBay(Model m,float line,float back,int n,const char* destination) {
    // The opening remains clear all the way through the level trigger.
    Model p=m.offset({0,0,back});
    p.box({0,-.65f,10},{12,1.3f,21},seal);
    p.box({0,18,1},{50,20,2},limestone);
    for(float side:{-1.f,1.f}) {
        p.box({side*15.25f,3,1},{19.5f,12,2},cast);
        p.box({side*5.6f,3.98f,9},{.87f,8,18},concrete);
        p.box({side*5.55f,3.93f,-.25f},{.9f,8.12f,.64f},steelBlue);
        p.box({side*5.23f,3.91f,-.64f},{.22f,7.77f,.18f},go);
        p.box({side*7.96f,4.2f,-.06f},{3.29f,7.26f,.24f},cobalt);
        number(p.offset({side*7.96f,4.73f,-.21f}),n,2.15f,ivory);
        p.box({side*7.96f,3.02f,-.209f},{2.54f,.22f,.13f},safety);
        for(int i=0;i<5;++i) {
            p.box({side*5.11f,3.93f,2.f+i*3},{.35f,8,.27f},i==4?go:lamp);
            p.box({0,7.86f,2.f+i*3},{10,.2f,.28f},lamp);
        }
        m.box({side*6.67f,.009f,line},{6.66f,.028f,.4f},moss);
        m.box({side*6.67f,.023f,line},{6.66f,.019f,.09f},go);
    }
    p.box({0,7.96f,-.06f},{11,.18f,.89f},go);
    p.box({0,8.9f,10},{11,2,20},graphite);
    p.box({0,4,19},{12,9,1},black);
    board(p.offset({0,9.33f,-.4f}),destination,"TRANSFER",11,moss);
    for(int i=0;i<3;i++)arrow(m.offset({0,0,line+.85f*i}),2.52f);
    paint(horizontal(m,{0,.015f,line-1.42f}),"EXIT",1.14f,5.55f,ivory);
}
void entryBay(Model m,int n,const char* name) {
    auto entry=m.turn({0,0,-5},pi);
    entry.box({0,6,1},{46,32,2},concrete);
    entry.box({0,3,-.05f},{9.5f,6,.24f},graphite);
    for(int i=0;i<13;++i) entry.box({0,.22f+i*.453f,-.22f},{9.32f,.411f,.22f},gunmetal);
    for(float side:{-1.f,1.f}) {
        number(entry.offset({side*7.5f,3.4f,-.04f}),n,3.22f,midnight);
        entry.box({side*4.85f,3,-.2f},{.32f,6,.42f},safety);
    }
    board(entry.offset({0,7.2f,-.4f}),name,"K-RANGE 04",10.35f,midnight);
}
void accessBridge(Model m,float span,Finish web) {
    m.box({0,.42f,0},{span,.28f,1},web);
    m.box({0,-.42f,0},{span,.22f,1},web);
    m.box({},{span,.72f,.24f},graphite);
    for(float x=-span/2+.5f;x<span*.5f;x+=1.46f) {
        m.box({x,0,0},{.13f,.87f,.95f},web);
        if(int(x)%2==0)m.box({x,-.561f,0},{.74f,.042f,.67f},lamp);
    }
    rail(m.offset({0,.56f,-.48f}),span);
}

// Travertine arrival atrium. The gapped test span interrupts the original
// polished instrument lane. Abandoned witness marks continue across the gap.
void atrium(Model m) {
    entryBay(m,1,"CALIBRATION 01");
    exitBay(m,56,62,2,"SPILLWAY");
    track(m,-5,8,seal,cobalt);
    track(m,16,62,seal,cobalt);
    launchLip(m.offset({0,0,8}));
    launchLip(m.turn({0,0,16},pi));
    for(int dir:{-1,1}) {
        float s=float(dir);
        auto face=m.turn({s*10.4f,0,28},s*pi/2);
        // Recessed gallery glazing sits behind a rhythm of arch piers.
        face.box({0,2.52f,1},{68,6.6f,2},limestone);
        face.box({0,6.77f,1.42f},{68,2.31f,.18f},glass);
        face.box({0,7.99f,.87f},{68,.34f,2.8f},limestone);
        face.box({0,5.52f,.87f},{68,.62f,2.82f},cast);
        face.box({0,5.4f,-.58f},{68,.15f,.12f},cobalt);
        face.box({0,.69f,-.1f},{68,.81f,.23f},cast);
        face.box({0,1.17f,-.15f},{68,.086f,.15f},safety);
        rail(face.offset({0,8.16f,-.51f}),68);
        for(int i=0;i<42;++i) {
            face.box({-33+1.6f*i,6.83f,1.23f},{.114f,2.1f,.33f},midnight);
        }
        face.box({0,6.96f,1.23f},{68,.092f,.18f},zinc);
        face.box({0,s<0?6.31f:14.3f,9.62f},{68,s<0?20.f:36.f,2.6f},cast);
        face.box({0,16.5f,9.62f},{68,.74f,3.01f},cobalt);
        face.box({0,18.49f,s<0?8.7f:6.9f},{68,.24f,s<0?1.87f:6.78f},concrete);
        face.box({0,17.92f,3.49f},{68,.59f,.31f},midnight);
        for(int i=0;i<=8;++i) {
            auto pier=face.offset({i*8.15f-32.6f,0,0});
            pier.box({0,i%2?8.8f:4.48f,.98f},{1.37f,i%2?23.f:10.73f,2.63f},limestone);
            // Alternating tall piers admit bands of direct light to deck level.
            if(i%2) {
                pier.bar({0,12.5f,.98f},{0,18.44f,6.42f},1.29f,limestone);
                pier.bar({0,19.97f,.98f},{0,23.72f,4.81f},1.42f,limestone);
                pier.box({0,21.08f,7.12f},{1.98f,6.76f,2.34f},concrete);
                pier.bar({0,24,7.12f},{0,31.9f,-1.34f},1.98f,limestone);
                pier.box({0,20.36f,3.49f},{1.52f,1.5f,6.22f},limestone);
            }
            pier.box({0,3,-.36f},{1.39f,5.8f,.13f},midnight);
            pier.box({0,9.82f,-.36f},{1.39f,.66f,.13f},cobalt);
            for(int j=0;j<14;++j) {
                pier.box({-.26f,1.5f+j*.269f,-.441f},{j%4?.34f:.73f,.064f,.056f},ivory);
            }
            pier.box({.46f,3.18f,-.431f},{.17f,5.49f,.011f},safety);
            if(i==8) break;
            auto cell=pier.offset({4.075f,0,0});
            cell.box({0,17.86f,3.31f},{4.28f,.09f,.07f},lamp);
            if(i%4==0) {
                cell.box({0,3.1f,-.065f},{4.55f,3.7f,.17f},midnight);
                number(cell.offset({0,3.13f,-.172f}),1,3.02f,ivory);
            } else if(i%2==1) {
                cell.box({0,2.4f,-.1f},{4.27f,4.8f,.28f},graphite);
                for(int j=0;j<14;++j)
                    cell.box({0,.18f+j*.321f,-.256f},{4.08f,.293f,.14f},zinc);
                cell.box({0,4.68f,-.299f},{3.29f,.08f,.12f},hazardLamp);
            } else {
                paint(cell.offset({0,3.56f,-.028f}),dir>0?"MAX TEST":"EVAC",.97f,5.6f,midnight);
                paint(cell.offset({0,2.57f,-.028f}),dir>0?"04 SEC":"CREW 00",.51f,5.31f,vermilion);
            }
            for(float q:{-1.f,1.f}) {
                cell.pipe({q*3.14f,0,-.153f},{q*3.14f,5.32f,-.153f},.093f,patina);
                cell.box({q*3.14f,4.5f,-.179f},{.27f,.16f,.29f},zinc);
            }
        }
        for(float t:{-1.f,1.f})
            m.pipe({s*15.3f+t*.3f,18.88f,-5},{s*15.3f+t*.3f,18.88f,62},.21f,copper);
        // The breach exposes the compression frame and instrument cables.
        auto pit=m.turn({s*9.84f,0,12},s*pi/2);
        pit.box({0,-9,1},{9,18,2},cast);
        for(int k=0;k<4;++k) {
            pit.box({0,-3.3f-k*3.9f,0},{9,.38f,.46f},midnight);
            pit.box({0,-3.5f-k*3.9f,-.15f},{5.26f,.13f,.19f},ice);
        }
        for(float z:{8.f,16.f})m.box({s*5,-10,z+(z==8?-.64f:.64f)},{10,18,1.27f},cast);
    }
    m.box({0,-18,12},{24,1,16},glass);
    number(m.offset({0,-4,16}),1,3.27f,ivory);
    // Louver blades and daylight slots above the fixed drop rails.
    for(float side:{-1.f,1.f}) {
        m.box({side*9.54f,31.19f,28},{1.6f,2.23f,69},limestone);
        m.box({side*4.86f,30.23f,28},{.43f,.74f,69},midnight);
    }
    for(int i=0;i<22;++i) {
        float z=i*3.31f-5;
        m.box({0,31.8f,z},{42,.68f,.84f},limestone);
        m.box({0,32.24f,z+.74f},{42,.22f,.33f},zinc);
        if(i%3==0)m.box({0,30.5f,z},{36,1.69f,.92f},limestone);
    }
    for(float z : {0.f,12.f,22.f,31.f,44.f,55.f})
        truss(m.offset({0,19.67f,z}),30.3f);
    for(float x : {-6.f,0.f,6.f}) {
        m.box({x,18.51f,28.5f},{1.31f,.86f,67},cobalt);
        m.box({x,18.29f,28.5f},{1.52f,.19f,67},midnight);
    }
    m.box({0,18.34f,21},{14,.53f,1.82f},cobalt);
    for(int i=0;i<13;++i) {
        float x=-7.2f+1.17f*i;
        float z=i<4?5.36f:24.51f;
        crack(horizontal(m,{x,.037f,z}).roll({},i%2?.83f:1.55f),1.2f+1.47f*irregular(i),57*i);
    }
    for(int i=0;i<4;++i) {
        auto check=horizontal(m,{-5.88f+3.86f*i,.036f,5.01f});
        check.box({},{.8f,.031f,.009f},bone);
        check.box({},{.041f,.7f,.009f},bone);
        for(float s:{-1.f,1.f})check.box({s*.21f,0,0},{.028f,.19f,.009f},bone);
    }
    paint(horizontal(m,{0,.021f,3.21f}),"DROP 01",.94f,5.6f,midnight);
    for(float z:{4.35f,4.97f,5.59f,18.f,18.66f,19.33f,34.f,34.67f})arrow(m.offset({0,.008f,z}),1.47f);
    paint(horizontal(m,{0,.012f,6.53f}),"2000 KG",.42f,4.6f,coal);
    for(float side:{-1.f,1.f})m.box({side*9.82f,10,30},{.63f,19.95f,1.13f},graphite);
    accessBridge(m.offset({0,13.16f,30}),22,cobalt);
    board(m.offset({0,11.87f,29.24f}),"RESONANCE","OVERDRIVE",12.82f,vermilion);
    board(m.turn({0,11.87f,30.77f},pi),"OVERRIDE","UNAUTHORIZED",12.82f,vermilion);
    for(float side:{-1.f,1.f}) {
        m.bar({side*5,13.82f,44},{side*5,18.92f,44},.13f,gunmetal);
        m.pipe({side*5.7f,13.82f,44},{side*5.7f,18.92f,44},.053f,patina);
    }
    board(m.offset({0,12.42f,44}),"CALIBRATION","MAXIMUM",14.26f,midnight);
}

// Exposed striated rock, glacial snow line, firs on the benches, and a
// flooded channel. The sunward ridge steps down so the piers get direct sun.
void gorge(Model m,float extent) {
    constexpr Finish glacier{0xf6f5e8,Mat::Concrete},frost{0xcad4d2,Mat::Concrete};
    for(float side:{-1.f,1.f}) {
        int count=int((extent+140)/9);
        for(int i=0;i<count;++i) {
            unsigned seed=unsigned(i*79+(side<0?111:717));
            float z=-70+9.f*i, h=(side<0?7.f:19.f)+13*irregular(seed)+5*sinf(z*.085f);
            float x=47+9*irregular(seed+1);
            auto rock=m.turn({side*x,h,z},(.5f-irregular(seed+2))*.73f);
            // Weathered columns buried in the canyon floor.
            for(int j=0;j<4;++j) {
                float dx=irregular(seed+40+j)*5;
                rock.roll({side*dx,-40.f-3*j,0},side*.074f)
                    .box({},{16+dx,75.f+j,11.f+irregular(seed+24+j)*7},j%2?shale:cast);
            }
            for(int j=0;j<13;++j) {
                float r=irregular(seed+3*j), a=irregular(seed+3*j+1);
                float y=h-5-3.52f*j;
                auto strata=m.turn({side*(x-9-r*4),y,z},(a-.5f)*.38f);
                strata.roll({},(r-.5f)*.24f).box({},{6+5*r,4+4*a,12.5f},j%3==0?shale:j%3==1?cast:concrete);
            }
            m.mesh(Mesh::Chip,{side*x,h*.8f,z},X*29,Y*23,Z*31,concrete);
            float peak=36+36*irregular(seed+87);
            auto ridge=m.turn({side*(x+43),0,z},irregular(seed+58)*pi);
            ridge.mesh(Mesh::Chip,{},X*84,Y*(2*peak),Z*63,shale);
            ridge.mesh(Mesh::Chip,{0,peak*.62f,0},X*42,Y*(peak*.79f),Z*43,i%3?glacier:frost);
            if(i%2==0)for(int j=0;j<6;++j) {
                float height=1.5f+4*irregular(seed+5*j);
                Vec3 root{side*(x-6+3*irregular(seed*3+j)),h-4.8f,z+1.67f*j};
                m.bar(root,root+Y*height,.17f,coal);
                Finish fir=irregular(seed+7*j)>.45f?Finish{0x345347}:Finish{0x203f3b};
                for(int l=0;l<3;++l) {
                    float size=height*(.45f-.09f*l);
                    m.mesh(Mesh::Chip,root+Y*(height*(.38f+.21f*l)),X*size,Y*(height*.64f),Z*size,fir);
                }
            }
        }
    }
    for(int i=-5;i<=5;++i) {
        float h=28+37*irregular(i+57);
        auto peak=m.turn({i*22.f,-2,extent+61+irregular(879+i)*26},irregular(i*37)*pi);
        peak.mesh(Mesh::Chip,{},X*90,Y*(2*h),Z*87,shale);
        peak.mesh(Mesh::Chip,{0,h*.53f,0},X*50,Y*(h*.97f),Z*49,glacier);
    }
    m.box({0,-28,extent*.5f},{130,5,extent+195},{0x217988,Mat::Glass,.26f});
    for(int i=0;i<130;++i) {
        float x=irregular(i*19)*70-35,z=irregular(994+i*17)*(extent+20)-10;
        m.turn({x,-25.49f,z},.06f*(irregular(i*8)-.5f))
            .box({},{.08f+.16f*irregular(i+8),.04f,irregular(i+303)*8+1},i%5==0?lamp:Finish{0x63b5b8,Mat::Glass,.27f});
    }
}
void sluice(Model m) {
    // Radial discharge gate feeding an apron of aerated water.
    m.box({0,1.66f,1},{16.7f,30,2},cast);
    m.box({0,6,-.81f},{16.7f,1.66f,1.65f},concrete);
    rail(m.offset({0,6.83f,-1.62f}),16.7f);
    m.box({0,-2.16f,-.2f},{11,9,.54f},black);
    m.box({0,1.31f,-.56f},{10.44f,6.21f,.54f},steelBlue);
    for(int i=0;i<6;++i)m.box({0,-1.39f+i*1.04f,-.92f},{10.4f,.22f,.33f},moss);
    for(float side:{-1.f,1.f}) {
        m.box({side*6.79f,-9.6f,-.59f},{2.82f,40,4.14f},limestone);
        m.box({side*6.79f,6.35f,-2.71f},{2.32f,3.54f,.28f},cobalt);
        m.box({side*6.79f,4.16f,-2.7f},{2.31f,.42f,.17f},safety);
        m.pipe({side*4.68f,-.81f,-1.06f},{side*4.68f,8.48f,-1.06f},.23f,zinc);
        m.bar({side*6.78f,-22,-9.43f},{side*6.78f,-2,-1.38f},2.75f,cast);
    }
    m.box({0,8.24f,-.84f},{16.37f,1.3f,1.84f},midnight);
    m.box({0,8.52f,-1.84f},{16.21f,.21f,.38f},yellow);
    m.bar({0,-1.7f,-.96f},{0,-26,-8.4f},8.61f,{0x55abb1,Mat::Glass,.18f});
    for(int k=0;k<16;k++) {
        float x=-4.5f+.6f*k,y=-1.82f-3*irregular(97*k),z=-5.85f+.286f*(y+1.82f);
        m.bar({x,y,z},{x,-26,z-7.5f},.35f+.5f*irregular(53*k),k%3?Finish{0x97e2e4,Mat::Paint,.31f}:ice);
        m.mesh(Mesh::Chip,{x,-25.5f,z-8},X*3.2f,Y*(1.9f+3.1f*irregular(k*31)),Z*6.3f,{0xcce8e7,Mat::Paint,.58f});
    }
}
void pier(Model m,float a,float b) {
    track(m,a,b,seal,moss);
    auto p=m.offset({0,0,(a+b)*.5f});
    p.box({0,-2.13f,0},{18.92f,1.42f,b-a-.48f},cobalt);
    p.box({0,-18,0},{14,31,b-a-3},cast);
    for(float s:{-1.f,1.f}) {
        auto edge=p.turn({s*9.97f,0,0},s*pi/2);
        rail(edge,b-a);
        edge.box({0,-1.5f,0},{b-a,.4f,.12f},safety);
        edge.box({0,-.8f,0},{b-a,.86f,.1f},midnight);
        edge.pipe({-6,-1.7f,.28f},{6,-1.7f,.28f},.28f,steelBlue);
        for(float t:{-1.f,1.f}) {
            float x=t*(.5f*(b-a)-1.44f);
            edge.bar({x,-1.92f,0},{x,-12,-3.87f},1.04f,concrete);
            edge.box({x,.71f,0},{.4f,1.42f,.4f},graphite);
            edge.box({x,1.51f,0},{.35f,.2f,.35f},lamp);
        }
    }
}
void spillway(Model m) {
    gorge(m,152);
    entryBay(m,2,"SPILLWAY");
    exitBay(m,138,142,3,"FOUNDRY");
    pier(m,-5,10);pier(m,60,76);pier(m,126,142);
    for(int i=0;i<7;++i) {
        float z=i*16.5f+17;
        auto gate=m.turn({31,0,z},pi/2);
        sluice(gate);
        number(gate.offset({0,12.36f,-.086f}),i+1,4.36f,midnight);
    }
    // Spill monitoring outriggers on the western cliffs.
    for(float z:{7.f,38.f,73.f,105.f,133.f}) {
        inductionTower(m.turn({-22,-3,z},pi/2));
        auto rig=m.turn({-28,-5,z},-pi/2);
        rig.box({0,-8,0},{8.5f,24,4.8f},limestone);
        rig.box({0,2.77f,0},{8.68f,.63f,5.23f},safety);
        rig.box({0,-1,-1.46f},{8.55f,.42f,11.38f},cast);
        rig.box({0,6,.47f},{7.4f,7.88f,3.7f},concrete);
        rig.box({0,8.19f,-1.5f},{6.17f,2.11f,.36f},glass);
        rig.box({0,10.17f,-.14f},{8.75f,.63f,5.69f},cobalt);
        rig.bar({0,14.4f,-5.7f},{0,10,0},.68f,cobalt);
    }
    for(float z:{9.f,75.f}) {
        launchLip(m.offset({0,0,z+1}));
        launchLip(m.turn({0,0,z+51},pi));
        auto tower=m.offset({0,0,z});
        for(float side:{-1.f,1.f}) {
            auto support=tower.offset({side*12.59f,0,0});
            support.box({0,-13,-1.3f},{4.24f,29,6.54f},cast);
            support.box({0,11.7f,0},{3.29f,25,3.87f},limestone);
            support.box({0,17.4f,0},{3.38f,.76f,3.97f},cobalt);
            support.box({0,19.51f,0},{3.39f,.32f,3.98f},safety);
            support.bar({0,.74f,-7.3f},{0,18,0},2.79f,concrete);
            support.bar({0,12,0},{-side*6.63f,22.94f,0},.92f,cast);
            support.box({0,5.18f,-6.79f},{3.27f,4.03f,1.18f},concrete);
            support.box({0,5.46f,-7.42f},{3.18f,2.99f,.21f},midnight);
            number(support.offset({0,5.42f,-7.56f}),15,2.02f,ivory);
            support.box({0,3.61f,-7.45f},{3.16f,.41f,.19f},orange);
            support.box({0,26,0},{1.4f,5.68f,1.14f},graphite);
            support.box({0,28.94f,0},{1,.27f,.88f},red);
            for(float q:{-1.f,1.f})support.pipe({q*.49f,-3,-1.97f},{q*.49f,22.27f,-1.97f},.21f,patina);
        }
        tower.disc({0,23,0},X,.71f,26.8f,gunmetal);
        for(float side:{-1.f,1.f}) {
            tower.disc({side*2.7f,23,0},X,1.49f,2.35f,graphite);
            for(int j=0;j<8;++j)tower.disc({side*(1.8f+j*.25f),23,0},X,1.56f,.2f,copper);
        }
        truss(tower.offset({0,25.44f,0}),26.89f);
        board(tower.offset({0,24.77f,-1.78f}),"SURGE DUMP","15 T",10.01f,moss);
        auto landing=tower.offset({0,0,51});
        landing.box({0,-4.78f,1.21f},{15.31f,5.15f,.67f},concrete);
        paint(landing.offset({0,-4.8f,.83f}),"50 M",3.54f,12,midnight);
        for(float x:{-6.98f,6.98f})landing.box({x,-4.74f,.85f},{.36f,4.39f,.16f},safety);
        paint(horizontal(tower,{0,.016f,-5.6f}),"50 M",1.3f,5.42f,coal);
        for(int i=0;i<3;++i)arrow(tower.offset({0,0,-3.85f+.76f*i}),1.6f);
    }
    // Sagged, parallel return cables mark the direction of load transfer.
    for(float s:{-1.f,1.f})for(float t:{-1.f,1.f})for(int seg=0;seg<2;++seg){
        auto anchor=[&](float f) {
            return Vec3{12.59f*s+t*.35f,28.2f-22*f*(1-f),9+66*(seg+f)};
        };
        for(int i=0;i<24;++i) {
            m.bar(anchor(i/24.f),anchor((i+1)/24.f),.071f,graphite);
            if(i%5==3)m.ball(anchor(i/24.f),{.36f,.36f,.36f},safety);
        }
    }
    for(float side:{-1.f,1.f})m.box({12.59f*side,13,141},{3.3f,31,3.6f},concrete);
}

// An unfinished orbital launch cradle. Cable runs terminate at exposed bus
// bars. Only the far assembly has its complete stack of accelerating coils.
void launcher(Model m,bool finished) {
    m.disc({0,0,9},Z,1.93f,18,black);
    m.disc({0,0,.01f},Z,2.77f,1.18f,steelBlue);
    m.disc({0,0,-.61f},Z,2.49f,.11f,zinc);
    m.disc({0,0,-.69f},Z,2.18f,.12f,graphite);
    m.disc({0,0,-.76f},Z,1.39f,.08f,black);
    m.ring({0,0,-.8f},Z,1.66f,safety);
    for(int i=0;i<16;++i) {
        Vec3 ray=dial(tau*i/16);
        m.disc(ray*2.35f-Z*.72f,Z,.104f,.17f,gunmetal);
        m.disc(ray*2.35f-Z*.804f,Z,.055f,.033f,black);
        if(i%2==0) {
            m.box(ray*2.49f+Z*9,{.34f,.34f,17.1f},gunmetal);
            m.pipe(ray*2.66f+Z*.8f,ray*2.66f+Z*17.65f,.11f,copper);
        }
    }
    for(int i=0;i<7;++i) {
        float z=i*2.55f+1.81f;
        m.disc({0,0,z},Z,2.53f,.52f,gunmetal);
        m.disc({0,0,z-.21f},Z,2.59f,.143f,zinc);
        if((i%3!=0&&!finished)||i==6)continue;
        for(int k=0;k<8;++k)
            m.disc({0,0,z+.41f+k*.245f},Z,2.28f,.191f,copper);
    }
    for(float side:{-1.f,1.f})for(float z:{3.f,15.f}) {
        m.bar({side*.8f,-2,z},{side*2.11f,-4.72f,z},.72f,yellow);
        m.box({side*2.03f,-4.82f,z},{1.37f,.85f,3.8f},graphite);
        m.disc({side*2.47f,-4.92f,z},X,.78f,.24f,black);
    }
}
void scar(Model m,int seed) {
    m.disc({},Z,1.8f,.025f,coal);
    m.ring({0,0,-.021f},Z,1.65f,vermilion);
    m.ring({0,0,-.062f},Z,1.16f,ivory);
    m.disc({0,0,-.088f},Z,.47f,.055f,safety);
    m.disc({0,0,-.122f},Z,.311f,.041f,black);
    for(int i=0;i<39;++i) {
        auto ray=m.roll({0,0,-.147f},tau*irregular(i+seed));
        float r=.87f+1.112f*irregular(71*i+seed);
        ray.box({0,.5f*r,0},{.013f+.062f*irregular(31*i),r,.019f},black);
        ray.disc({0,r+.12f,-.006f},Z,.024f+.047f*irregular(i*419),.023f,black);
    }
}
void foundry(Model m) {
    entryBay(m,3,"SHATTER RANGE");
    exitBay(m,85,90,4,"SHAFT 07");
    track(m,-5,90,{0x767575,Mat::Floor},yellow);
    for(float s:{-1.f,1.f}) {
        auto wall=m.turn({s*10.54f,0,42.5f},s*pi/2);
        wall.box({0,7,9.89f},{100,21,3.5f},shale);
        wall.box({0,2.14f,3.9f},{95,5.94f,7.88f},steelBlue);
        wall.box({0,5.16f,3.61f},{95,.22f,8.07f},zinc);
        wall.box({0,5.02f,-.383f},{95,.12f,.14f},safety);
        rail(wall.offset({0,5.29f,-.38f}),95);
        for(float t:{.95f,4.92f}) wall.box({0,5.3f,t},{95,.19f,.32f},black);
        for(int k=0;k<23;++k) {
            auto target=wall.offset({-45.24f+k*4.11f,2.58f,0});
            target.box({0,0,-.16f},{4.06f,4.32f,.3f},k%2?gunmetal:graphite);
            for(float q:{-1.f,1.f})for(float v:{-1.f,1.f}) {
                target.disc({q*1.76f,v*1.88f,-.35f},Z,.146f,.13f,black);
                target.disc({q*1.76f,v*1.88f,-.43f},Z,.087f,.13f,zinc);
            }
            if(k%4==2)scar(target.offset({0,0,-.39f}),k);
            if(k%4==0) {
                target.box({0,.27f,-.384f},{3.29f,2.77f,.15f},yellow);
                number(target.offset({0,.27f,-.486f}),k+1,2.21f,black);
            }
        }
        for(int i=0;i<5;++i) {
            float z=i*20+.7f;
            if((s==1&&i==0)||(s==-1&&i==2)||(s==1&&i==3))
                launcher(m.offset({s*13.53f,10.12f,z+4}),i==3);
            else {
                for(int j=0;j<4;++j) {
                    auto column=m.offset({s*15.3f,5.42f,z+j*4});
                    column.disc({0,4.78f,0},Y,1.51f,9.55f,gunmetal);
                    for(int t=0;t<12;++t)column.disc({0,t*.73f+.44f,0},Y,1.58f,.29f,t%3?patina:copper);
                    column.pipe({0,8.86f,0},{0,16.76f,0},.49f,zinc);
                }
            }
        }
        for(int k=0;k<10;++k) {
            float z=k*9.5f-3;
            auto col=m.offset({s*10.77f,0,z});
            col.box({0,10.41f,0},{1.78f,11.02f,1.67f},cast);
            col.box({-s*.89f,8.2f,0},{.095f,6.17f,1.68f},yellow);
            col.box({0,15.2f,0},{2.32f,1.54f,2.09f},graphite);
            col.bar({0,13,0},{-s*5.61f,19.1f,0},1.06f,concrete);
            col.box({-s*.98f,11.51f,0},{.22f,5.72f,.24f},lamp);
            for(float t:{-1.f,1.f})col.pipe({t*.44f,6,-.93f},{t*.44f,14.23f,-.93f},.12f,patina);
        }
        wall.box({0,15.77f,.31f},{95,1.31f,3.09f},graphite);
        wall.box({0,15.76f,-1.276f},{95,.56f,.08f},yellow);
        wall.box({0,14.97f,-1.29f},{95,.15f,.23f},graphite);
        for(float z:{8.f,29.f,54.f,73.f}) {
            m.box({s*9.22f,14.82f,z},{.17f,.11f,11},hazardLamp);
            stripes(horizontal(m,{s*5.3f,.024f,z}),3.07f,.47f);
        }
    }
    // A rail accelerator sighted along the full centre line.
    for(float s:{-1.f,1.f}) {
        m.box({s*4,18.69f,42.5f},{1.82f,.86f,95},graphite);
        m.box({s*4,18.42f,42.5f},{2.07f,.27f,95},gunmetal);
        m.box({s*4,18.39f,42.5f},{2.12f,.09f,95},yellow);
        m.box({s*3.71f,20.44f,42.5f},{4.61f,.52f,95},graphite);
        for(float dx:{-.26f,.26f})m.pipe({s*3.64f+dx,19.38f,-4},{s*3.64f+dx,19.38f,90},.242f,copper);
        m.box({s*2.6f,19.7f,42.5f},{.34f,.76f,95},black);
    }
    for(int k=0;k<10;++k) {
        float z=k*9.5f-3;
        truss(m.offset({0,17.68f,z}),38);
        for(float f:{-.81f,.81f})m.box({0,21.14f,z+f},{37,.67f,1.1f},cast);
    }
    for(float z:{17.f,50.f,79.f}) {
        accessBridge(m.offset({0,12.77f,z}),21.21f,yellow);
        board(m.offset({0,11.12f,z-.67f}),z<20?"BALLISTICS 03":z<60?"ORBITAL DIV":"LAUNCH RAIL",
              z<20?"ARMOR 250 M/S":z<60?"CLASSIFIED":"GRID FEED",14.34f,vermilion);
        for(float s:{-1.f,1.f}) {
            m.box({s*8.13f,14,z},{.79f,5.27f,.87f},yellow);
            m.pipe({s*8.13f,9.22f,z},{s*8.13f,12,z},.14f,gunmetal);
            m.disc({s*8.13f,9.21f,z},Y,.42f,.18f,red);
        }
    }
    for(float z:{3.38f,25.2f,48.f,69.f}) {
        paint(horizontal(m,{0,.016f,z}),"RANGE 03",1.01f,5.64f,ivory);
        for(int i=0;i<3;i++)arrow(m.offset({0,.016f,z+1.24f+.72f*i}),1.6f);
    }
    for(float z:{17.f,42.f,57.f,74.f})
        for(float x:{-6.1f,-3.04f,4.86f})crack(horizontal(m,{x,.031f,z}).roll({},x),3.7f,int(z));
}

// The siphon is a single 400 m shaft with an uninterrupted centre bore.
// Circular windings are buried outside the rectangular lift envelope.
void siphon(Model m) {
    auto axis=m.offset({0,0,12});
    constexpr Finish heat{0xef6524,Mat::Copper,.56f},hot{0xff7832,Mat::Light,1.8f};
    axis.disc({0,-28,0},Y,29,4,black);
    for(float r:{4.f,7.f,11.f,15.f,20.f})axis.ring({0,-25,0},Y,r,hot);
    for(int k=0;k<24;++k) {
        auto arc=axis.turn({},tau*k/24);
        arc.box({0,199,26.7f},{7.12f,463,2},k%2?cast:shale);
        arc.box({-3.23f,199,25.17f},{.88f,461,2.1f},limestone);
        arc.box({-3.23f,199,24.02f},{.17f,454,.21f},k%3?patina:lamp);
        for(float y=0;y<429;y+=50) {
            arc.bar({-3.22f,y-7,24},{-3.22f,y-1,20.54f},.84f,cast);
            arc.box({0,y-1.42f,23.01f},{6.41f,.84f,5.46f},graphite);
            arc.box({0,y-1.12f,20.12f},{6.1f,.27f,.46f},safety);
        }
    }
    for(int i=0;i<36;++i) {
        float y=i*12.5f-12.5f;
        axis.ring({0,y+3.1f,0},Y,23.33f,graphite);
        axis.ring({0,y+10.41f,0},Y,23.33f,graphite);
        for(int j=0;j<5;++j) {
            axis.ring({0,y+4.41f+j*1.21f,0},Y,22.69f,
                       j==2?hot:j%2==0?patina:heat);
        }
    }
    // Guide rails with emergency magnetic-brake shunts.
    for(float side:{-1.f,1.f})for(float z:{-3.7f,4.f,20.f,27.7f}) {
        auto rack=m.turn({side*10.99f,0,z},side*pi/2);
        rack.box({0,200,0},{1.37f,447,1.75f},graphite);
        rack.box({0,200,-.91f},{.92f,447,.19f},patina);
        rack.box({0,200,-1.03f},{.154f,447,.1f},hazardLamp);
        for(int k=0;k<52;++k) {
            float y=8.33f*k-7;
            rack.box({0,y,0},{1.67f,1.73f,1.92f},gunmetal);
            rack.box({0,y+.61f,-1.1f},{1.68f,.48f,.23f},safety);
            rack.box({0,y-.51f,-1.11f},{1.04f,.28f,.26f},black);
            rack.bar({0,y,1},{0,y-2.67f,4.21f},.62f,cast);
        }
    }
    for(int i=0;i<=8;++i) {
        float y=50.f*i;
        // Station-local +Z faces the next landing. The opposite station is
        // visible above the directional arrows, even from the back wall.
        auto bay=m.turn({0,y,i%2?24.f:0.f},i%2?pi:0.f);
        track(bay,-5,6,{0x626568,Mat::Floor},safety);
        bay.box({0,-5,-5.84f},{23,31,1.65f},cast);
        bay.box({0,3,-4.97f},{11,7,.35f},graphite);
        for(int k=0;k<15;++k)bay.box({0,.22f+k*.403f,-4.75f},{9.6f,.37f,.19f},gunmetal);
        bay.box({0,-.8f,6},{20,1.7f,.13f},safety);
        bay.box({0,-1.66f,5.83f},{20,.48f,.54f},black);
        stripes(horizontal(bay,{0,.029f,5.54f}),19.78f,.77f);
        for(float s:{-1.f,1.f}) {
            rail(bay.turn({s*9.84f,0,.49f},s*pi/2),10.85f);
            bay.bar({s*8.01f,-1.49f,4.64f},{s*8.01f,-9.6f,-5.04f},1.06f,safety);
            bay.bar({s*7.83f,-1.84f,3.54f},{s*7.83f,-6.85f,-4.83f},.54f,black);
            bay.box({s*6.28f,-1.67f,6.18f},{5.52f,.19f,.17f},i==8?go:lamp);
            bay.box({s*7.47f,3.42f,-4.91f},{3.74f,5.6f,.56f},midnight);
            number(bay.turn({s*7.47f,3.72f,-4.59f},pi),i,2.38f,ivory);
            bay.box({s*7.47f,1.56f,-4.59f},{3.19f,.42f,.18f},safety);
        }
        auto front=bay.turn({0,0,6.01f},pi);
        front.box({0,-4.37f,.53f},{12.3f,4.77f,1.21f},limestone);
        const char* elevation[]={"000 M","050 M","100 M","150 M","200 M","250 M","300 M","350 M","400 M"};
        paint(front.offset({0,-4.3f,-.11f}),elevation[i],2.42f,10.69f,midnight);
        if(i==8) {
            board(bay.turn({0,7.53f,-4.43f},pi),"ACOUSTIC VAULT","TRANSFER",11,moss);
            paint(horizontal(bay,{0,.023f,.52f}),"EXIT",1.3f,5.14f,go);
            continue;
        }
        board(bay.turn({0,7.53f,-4.43f},pi),"THERMAL 07","BRAKE FAULT",11,vermilion);
        paint(horizontal(bay,{0,.023f,1.69f}),"UP 50 M",.77f,5.52f,bone);
        auto demand=bay.offset({0,0,29});
        demand.box({0,10.63f,.74f},{20.42f,33.27f,1.52f},shale);
        demand.box({0,6.47f,-.11f},{12,14,.28f},coal);
        for(float s:{-1.f,1.f}) {
            demand.box({s*7.55f,10.66f,-.09f},{.38f,31,.42f},safety);
            for(int j=0;j<17;++j)demand.box({s*8.06f,1.5f*j,-.37f},{j%4?.87f:2.08f,.28f,.34f},bone);
            for(int j=0;j<4;++j)demand.bar({0,15.7f+2.52f*j,-.22f},{4.57f*s,13.43f+2.52f*j,-.22f},.53f,j%2?safety:hazardLamp);
        }
        number(demand.offset({0,7.22f,-.3f}),7,5.33f,safety);
        paint(demand.offset({0,2.43f,-.3f}),"SIPHON",1.16f,8,ivory);
        paint(demand.offset({0,11.44f,-.3f}),elevation[i+1],1.61f,9.43f,bone);
    }
    for(int j=-7;j<=7;++j)axis.box({0,425,j*3.04f},{56,1.17f,1.44f},limestone);
}

// Folded concrete absorbers isolate the machinery from the outer hull.
// A pressure chart is built into each group of eight and extends down to
// the floor. The loose centre baffles and fallen bridge steel are dynamic.
void acoustic(Model m) {
    entryBay(m,5,"DAMPENING");
    exitBay(m,108,112,6,"INERTIA CORE");
    track(m,-5,112,{0x777e81,Mat::Floor},vermilion);
    for(float side:{-1.f,1.f}) {
        auto hall=m.turn({side*10.1f,0,53.5f},side*pi/2);
        hall.box({0,13,9},{117,42,3.8f},shale);
        hall.box({0,.69f,2},{117,1.38f,4.17f},graphite);
        hall.box({0,.94f,-.143f},{117,.13f,.19f},hazardLamp);
        hall.box({0,18.19f,3.67f},{117,1.67f,8.1f},concrete);
        hall.box({0,17.29f,-.15f},{117,.59f,.61f},black);
        rail(hall.offset({0,19.01f,-.19f}),117);
        hall.box({0,25.61f,2.1f},{117,1.11f,5.48f},cast);
        hall.box({0,25.25f,1.84f},{117,.15f,5.42f},vermilion);
        for(int i=0;i<39;++i) {
            float x=i*3.f-57;
            auto cell=hall.offset({x,0,0});
            if(i%8==3) {
                // Inset resonance meters. Two over-range emissive segments.
                cell.box({0,9.12f,1.89f},{2.92f,16.33f,3.41f},black);
                cell.box({0,9.09f,.16f},{.16f,15.28f,.22f},steelBlue);
                for(int k=0;k<16;++k) {
                    float y=1.98f+k*.92f;
                    cell.box({.33f,y,.03f},{1.4f,.55f,.39f},k<11?moss:k<14?hazardLamp:red);
                    cell.box({-.81f,y,.04f},{k%4==0?.51f:.26f,.13f,.27f},ivory);
                }
            } else {
                for(int j=0;j<4;++j) {
                    float h=3.12f+4*j;
                    float tilt=.785f+.184f*(irregular(i*43+j*7)-.5f);
                    auto wedge=cell.turn({0,h,1.68f+irregular(i+j*71)*.4f},tilt);
                    wedge.box({},{2,3.89f,2},(i+j)%3==0?shale:cast);
                    wedge.box({.81f,0,-1.01f},{.14f,3.74f,.042f},(i+j)%4==0?safety:graphite);
                    wedge.box({1.012f,0,-.8f},{.042f,3.74f,.14f},graphite);
                    if((i*3+j)%5==0)crack(wedge.roll({-.41f,-1.84f,-1.014f},1.27f),3.49f,i*4+j);
                    if(j%2==0)cell.bar({0,h,2.94f},{0,h+1.6f,7.44f},.47f,gunmetal);
                }
                cell.box({0,9.3f,4.66f},{2.92f,16,1.6f},graphite);
            }
            cell.box({.6f,9.3f,6.21f},{.44f,36,1.31f},limestone);
            cell.box({.6f,17.12f,4.29f},{.29f,20,.96f},patina);
            cell.bar({.6f,19.07f,.53f},{.6f,24.8f,3.55f},.74f,cast);
            if(i%2==0)cell.box({0,17.25f,-.54f},{1.72f,.151f,.34f},lamp);
        }
        // Permanent crane runway. The active bridge rides below these tracks.
        m.box({side*9,25.26f,53},{1.51f,.54f,118},gunmetal);
        m.box({side*9,25.11f,53},{1.77f,.31f,118},safety);
        m.box({side*9,26.01f,53},{.48f,1.36f,118},black);
        m.box({side*9,26.75f,53},{1.83f,.21f,118},zinc);
        for(int i=0;i<10;++i) {
            float z=1+11.7f*i;
            m.box({side*13.72f,28.16f,z},{.93f,16.81f,2.36f},concrete);
            m.bar({side*13.72f,26,z},{side*8.01f,33.23f,z},1.36f,shale);
            m.box({side*9.19f,27.78f,z},{1.54f,2,1.87f},yellow);
            m.box({side*9.01f,24.85f,z},{.28f,.18f,4.61f},red);
            for(float q:{-.31f,.31f})m.pipe({side*9.16f+q,29.03f,z},{side*9.16f+q,33.38f,z},.14f,zinc);
        }
    }
    for(int k=0;k<22;++k) {
        float z=5.43f*k-3;
        m.box({0,34,z},{32,1,1.73f},limestone);
        if(k%2==0)truss(m.offset({0,32.42f,z}),32);
        for(int j=-3;j<=3;++j) {
            auto tooth=m.roll({j*3.59f,30.77f+irregular(k*311+j)*1.5f,z},.7854f);
            tooth.box({},{2.39f,2.39f,3.74f},cast);
            tooth.box({-1.23f,-1.12f,0},{.17f,.192f,3.66f},j%3?vermilion:hazardLamp);
        }
    }
    for(float z:{6.f,26.f,53.f,79.f,99.f}) {
        for(float side:{-1.f,1.f}) {
            auto spar=m.offset({side*7.23f,0,z});
            // Test boundary sensors set flush with the two guide tracks.
            spar.box({0,.028f,0},{1.04f,.035f,4.53f},black);
            for(int i=-6;i<=6;++i) {
                float width=.23f+.58f*std::abs(std::sin(i*1.52f));
                spar.box({0,.052f,.31f*i},{width,.023f,.12f},i%2?vermilion:hazardLamp);
            }
            auto damage=horizontal(m,{side*8.29f,.021f,z}).roll({},side<0?.39f:pi-.34f);
            crack(damage,7.72f,int(z)*31);
            crack(damage.roll({2.27f,0,0},-.84f),3.93f,int(z)*53);
        }
        stripes(horizontal(m,{0,.029f,z}),6.28f,.41f);
    }
    for(float z:{17.f,50.f,83.f}) {
        auto crane=m.offset({0,27.54f,z});
        accessBridge(crane,21,vermilion);
        board(crane.offset({0,-1.12f,-.79f}),"OVERLOAD","VAULT 05",10.21f,vermilion);
    }
    for(float z:{3.26f,43.f,74.9f}) {
        paint(horizontal(m,{0,.019f,z}),"ACTIVE TEST",.82f,5.86f,bone);
        paint(horizontal(m,{0,.019f,z+1.16f}),"PULSE 05",.55f,4.61f,safety);
    }
    for(int i=0;i<5;++i) {
        auto sign=m.offset({0,0,11.44f+20*i});
        for(float s:{-1.f,1.f}) {
            auto flags=sign.turn({s*9.81f,6.25f,0},s*.45f);
            flags.box({0,0,.26f},{2.71f,8.87f,.49f},graphite);
            flags.box({0,-1.88f,0},{2.71f,.31f,.08f},red);
            flags.box({0,2.55f,0},{2.71f,.42f,.08f},vermilion);
            number(flags.offset({0,.35f,-.04f}),79+5*i,1.99f,ivory);
            paint(flags.offset({0,-2.94f,-.03f}),"DB",.88f,2.17f,bone);
        }
    }
}

// Downstream crown. Two horseshoes of load-bearing shutters frame the rotor.
// The opening in both circles is the service deck from the vault.
void core(Model m) {
    gorge(m,65);
    auto centre=m.offset({0,0,42});
    m.box({0,-1.37f,26.5f},{20,2.74f,63},seal);
    m.box({0,-18,26.5f},{17,31.5f,63},cast);
    for(float side:{-1.f,1.f}) {
        m.box({side*9.83f,.012f,26.5f},{.34f,.038f,63},safety);
        m.box({side*9.54f,.012f,26.5f},{.13f,.051f,63},graphite);
        for(int i=0;i<20;++i) {
            float z=-4+i*3.1f;
            m.box({side*9.64f,.144f,z},{.57f,.23f,1.9f},gunmetal);
            m.box({side*9.64f,.27f,z},{.25f,.074f,1.57f},i%3?lamp:hazardLamp);
            if(i%2==0)m.bar({side*9.32f,-2.61f,z},{side*8.15f,-14.5f,z},1.04f,limestone);
        }
        m.pipe({side*9.89f,-1.25f,-4},{side*9.89f,-1.25f,57},.35f,copper);
    }
    // Clipped calibration arcs on the deck and concentric concrete piers
    // spanning the void. Limit to the deck to avoid painting in midair.
    for(float radius:{7.f,13.f,19.f,26.f,33.f,40.f}) {
        float aperture=std::asin(std::min(1.f,9.25f/radius));
        for(int i=-47;i<=47;++i) {
            float theta=aperture*i/47;
            auto gauge=centre.turn({},theta);
            gauge.box({0,.007f,-radius},{radius*aperture/47+.011f,.013f,.18f},i%8?moss:safety);
            gauge.box({0,.009f,-radius-.27f},{radius*aperture/47+.011f,.019f,.04f},moss);
            if(i%2==0)gauge.box({0,.009f,-radius+.39f},{i%8?.057f:.121f,.019f,i%8?.23f:.57f},midnight);
        }
    }
    paint(horizontal(m,{0,.016f,4.52f}),"CORE 04",1.56f,8.4f,midnight);
    paint(horizontal(m,{0,.016f,6.43f}),"40 T",.79f,6.7f,vermilion);
    for(float z:{14.f,22.f,27.f,33.f}) {
        for(float side:{-1.f,1.f}) {
            auto stress=horizontal(m,{side*9.34f,.04f,z}).roll({},side<0?.42f:pi-.34f);
            crack(stress,7.88f,int(z)*17);
            crack(stress.roll({3.66f,0,0},-1.11f),3.14f,int(z)*3);
        }
    }
    for(int ring=0;ring<2;++ring) {
        float radius=ring?37.f:23.f;
        int n=ring?49:29;
        for(int i=0;i<n;++i) {
            auto monolith=centre.turn({},tau*i/n);
            Vec3 pos=monolith.at({0,0,radius});
            if(std::abs(pos.x)<13.4f||pos.z>53)continue;
            float top=ring?16+17*irregular(i*37):6+10*irregular(i+8);
            float h=top+31;
            auto pillar=monolith.offset({0,0,radius});
            pillar.box({0,top-h/2,0},{3.74f,h,4.44f},ring?cast:limestone);
            pillar.box({0,top-1.42f,0},{3.78f,1.28f,4.51f},ring?cobalt:moss);
            pillar.box({0,top-.61f,0},{3.83f,.32f,4.57f},safety);
            pillar.box({0,top+.33f,0},{3.4f,.66f,4.21f},graphite);
            pillar.box({0,top+.75f,-1.93f},{2.88f,.21f,.31f},hazardLamp);
            pillar.box({0,-2.1f,-2.26f},{1.17f,17.92f,.075f},ring?moss:midnight);
            pillar.box({0,1.28f,-2.32f},{.26f,8.16f,.091f},lamp);
            for(float q:{-1.f,1.f})pillar.pipe({q*1.46f,top-.43f,-2.31f},{q*1.46f,-23,-2.31f},.236f,patina);
            number(pillar.offset({0,top-3.23f,-2.3f}),i,1.69f,midnight);
            pillar.bar({0,-3.81f,-1.41f},{0,-16.3f,-5.27f},2.91f,cast);
        }
    }
    for(float side:{-1.f,1.f}) {
        // The large flexing dam face occupies z=58 immediately behind this
        // open louver bank. Tall alignment gauges bracket the clutch.
        for(int i=0;i<8;++i) {
            float x=side*(8.92f+i*3.6f);
            auto blade=m.turn({x,0,53},side*.42f);
            blade.box({0,6,0},{1.2f,49,3.54f},limestone);
            blade.box({0,9,-1.81f},{.72f,40,.18f},moss);
            blade.box({0,19,-1.95f},{.21f,19,.14f},i==0?lamp:copper);
            blade.box({0,26.23f,-1.94f},{1.52f,.63f,.17f},safety);
            if(i==0)for(int j=0;j<20;++j) {
                blade.box({0,j*1.31f,-2.05f},{j%5?.81f:1.75f,.197f,.24f},bone);
            }
        }
        auto shunt=m.offset({side*12.23f,0,39.6f});
        shunt.disc({0,2.7f,0},Y,2.16f,28,graphite);
        for(int i=0;i<41;++i) {
            shunt.disc({0,i*.364f-1,0},Y,2.47f,.29f,i%7?copper:patina);
        }
        shunt.disc({0,14.18f,0},Y,2.81f,.82f,steelBlue);
        shunt.disc({0,14.71f,0},Y,2.68f,.24f,hazardLamp);
        for(float q:{-1.f,1.f}) {
            shunt.pipe({q*1.15f,15,0},{q*1.15f,26.63f,0},.44f,zinc);
            shunt.pipe({q*1.15f,26.52f,0},{q*1.15f,26.53f,13.4f},.44f,copper);
        }
        m.box({side*11.01f,12.61f,0},{1.62f,27.28f,1.54f},concrete);
        m.bar({side*11.01f,8.32f,0},{side*18.6f,19.65f,0},.86f,cast);
        m.box({side*11.04f,7.88f,0},{1.77f,2.64f,1.66f},safety);
    }
    m.box({0,29.88f,53},{73,2.41f,4.53f},concrete);
    m.box({0,28.44f,51.25f},{71,.63f,.82f},moss);
    accessBridge(m.offset({0,31.21f,50.77f}),68,midnight);
    board(m.offset({0,25.32f,51.11f}),"INERTIA CORE","40 T    MAX LOAD",19.61f,vermilion);
    for(float x:{-6.f,6.f})m.bar({x,27.24f,51.54f},{x,29.44f,51.54f},.28f,graphite);
    truss(m.offset({0,22.26f,0}),26.14f);
    board(m.turn({0,20.33f,-.21f},pi),"K-RANGE 04","ALPINE DIRECTORATE",18,moss);
    for(int i=0;i<10;++i) {
        float z=i*2.7f+1;
        m.box({0,30.85f,z},{49,.9f,.79f},limestone);
        for(float s:{-1.f,1.f})m.box({s*14.77f,29.43f,z},{1.72f,2.65f,1.29f},cast);
    }
    for(float s:{-1.f,1.f})m.box({s*14.77f,28.22f,12.93f},{1.86f,1.16f,28.24f},concrete);
}
} // namespace range
} // namespace

void buildRange(Batch& world,int level) {
    world.clear();
    Model m{world};
    switch(level) {
        case 1:range::atrium(m);break;
        case 2:range::spillway(m);break;
        case 3:range::foundry(m);break;
        case 4:range::siphon(m);break;
        case 5:range::acoustic(m);break;
        case 6:range::core(m);break;
        default:buildArena(world);break;
    }
}
