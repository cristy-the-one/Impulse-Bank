#include "hud.hpp"
#include <cstdio>
#include <stdexcept>

namespace ib {
namespace {
constexpr int size=2048;
constexpr uint32_t ink=0xff0a131a, white=0xfff8f6ef, amber=0xffff701e, grey=0xffb8c5c9,
    gold=0xffffd477, blue=0xff78defd;
constexpr float menuX=138,menuY=536,menuW=508,menuH=70;
constexpr float settingsY=340,settingsW=1014,settingsH=124,backY=892;
constexpr float levelY=290,levelW=788,levelH=95;
struct Tier {
    const char* name;
    const char* equipment;
    const char* rating;
    const char* technique;
    const char* instruction;
};
constexpr Tier tiers[]={
    {"Drop-Test Atrium","CALIBRATION BAY 01","2,000 KG   /   4 S","Shrapnel stepping",
     "Freeze a drop hammer and use it as a stepping stone."},
    {"Spillway Galleries","SURGE COUNTERWEIGHT","15 T   /   50 M","Pendulum harvesting",
     "Catch the weight at the bottom of its swing to cross the gorge."},
    {"Ballistics Foundry","SHATTER RANGE 03","V > 250 M/S","Armor penetration",
     "Fire a tungsten slug through a Sentinel's glowing center."},
    {"Thermal Siphon","SHAFT 07","400 M   /   8 LIFTS","Vector surfing",
     "Bank a rising counterweight and ride the pull to the next deck."},
    {"Acoustic Dampening Vault","SEISMIC BAFFLES","LIVE LOAD","Harmonic flow",
     "Catch the falling girders and turn them against the machines."},
    {"Inertia Core","FLYWHEEL COLOSSUS","40 T   /   18 M","Counter-injection",
     "Send a perfect catch into the exposed flywheel clutch."}
};
std::string tierLabel(int level) {
    return "0"+std::to_string(level)+"   /   "+tiers[level-1].name;
}
const char* resolutionMode(Upscale mode) {
    switch(mode) {
        case Upscale::Quality:return "Quality";
        case Upscale::Balanced:return "Balanced";
        default:return "Native";
    }
}
const char* reflexMode(Reflex mode) {
    switch(mode) {
        case Reflex::On:return "On";
        case Reflex::Boost:return "On + Boost";
        default:return "Off";
    }
}
std::string multiplier(int scale) { return scale>1?std::to_string(scale)+"x":"Off"; }
std::string dimensions(int width,int height) {
    return std::to_string(width)+" x "+std::to_string(height);
}
std::string clipped(std::string s,size_t limit) {
    if(s.size()>limit)s=s.substr(0,limit-3)+"...";
    return s;
}
const char* graphicsCredit(const VideoStatus& v) {
    if(v.dlssAvailable||v.maxMultiplier>=2)
        return v.reflexAvailable?"NVIDIA DLSS   /   NVIDIA Reflex":"NVIDIA DLSS";
    return v.reflexAvailable?"NVIDIA Reflex":"";
}
uint32_t rgba(uint32_t argb) {
    return (argb & 0xff00ff00)|((argb>>16)&255)|((argb&255)<<16);
}
std::string clockText(float seconds) {
    int ms=int(std::round(seconds*1000));
    char str[48];
    snprintf(str,sizeof(str),"%02d:%02d.%03d",ms/60000,ms/1000%60,ms%1000);
    return str;
}
}

Hud::Hud(int width,int height):w(float(width)),h(float(height)) {
    scale=std::min(w/1920,h/1080);
    left=(w/scale-1920)/2; top=(h/scale-1080)/2;
    HDC dc=CreateCompatibleDC(nullptr);
    BITMAPINFO info{};
    info.bmiHeader={40,size,-size,1,32,BI_RGB};
    void* bits{};
    HBITMAP image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!image)throw std::runtime_error("Unable to create the HUD atlas");
    HGDIOBJ original=SelectObject(dc,image);
    SetTextColor(dc,RGB(255,255,255));
    SetBkColor(dc,RGB(0,0,0));
    int x=4,y=4;
    for(int f=0;f<3;f++) {
        const wchar_t* name=f==0?L"Bahnschrift":f==1?L"Consolas":L"Arial Black";
        HFONT font=CreateFontW(f==2?-122:-64,0,0,0,f==2?900:f?500:700,FALSE,FALSE,0,
             DEFAULT_CHARSET,OUT_TT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,name);
        auto prev=SelectObject(dc,font);
        int row=0;
        for(wchar_t c=32;c<127;c++) {
            SIZE dim;
            GetTextExtentPoint32W(dc,&c,1,&dim);
            if(x+dim.cx+12>=size) {x=4;y+=row+6;}
            if(y+dim.cy>=size)throw std::runtime_error("HUD atlas overflow");
            TextOutW(dc,x,y,&c,1);
            glyphs[f][c-32]={float(x),float(y),float(dim.cx),float(dim.cy),float(dim.cx)};
            x+=dim.cx+10;
            row=std::max(row,int(dim.cy));
        }
        x=4; y+=row+6;
        SelectObject(dc,prev);DeleteObject(font);
    }
    GdiFlush();
    atlas={size,size,std::vector<uint32_t>((uint32_t*)bits,(uint32_t*)bits+size*size)};
    SelectObject(dc,original);DeleteObject(image);DeleteDC(dc);
}
void Hud::quad(float x,float y,float a,float b,uint32_t color,uint32_t tex,
               float u,float v,float s,float t,float shear) {
    float x0=2*(x+left)*scale/w-1,y0=1-2*(y+top)*scale/h;
    float x1=x0+2*a*scale/w,y1=y0-2*b*scale/h;
    float dx=2*shear*scale/w;
    auto c=rgba(color);
    ui.vertices.insert(ui.vertices.end(),{{x0+dx,y0,u,v,c,tex},{x1+dx,y0,s,v,c,tex},
        {x1,y1,s,t,c,tex},{x0+dx,y0,u,v,c,tex},{x1,y1,s,t,c,tex},{x0,y1,u,t,c,tex}});
}
void Hud::line(float x,float y,float a,float b,float thickness,uint32_t color) {
    float len=std::max(.0001f,std::hypot(a-x,b-y)), dx=(b-y)/len*thickness*.5f,dy=(x-a)/len*thickness*.5f;
    auto point=[&](float x,float y) { return UiVertex{2*(x+left)*scale/w-1,1-2*(y+top)*scale/h,0,0,rgba(color),0}; };
    ui.vertices.insert(ui.vertices.end(),{point(x-dx,y-dy),point(x+dx,y+dy),point(a+dx,b+dy),
                                           point(x-dx,y-dy),point(a+dx,b+dy),point(a-dx,b-dy)});
}
float Hud::text(const std::string& str,float x,float y,float height,uint32_t color,
                int font,float spacing,bool center,float skew) {
    float k=height/(font==2?122.f:64.f);
    float width=0;
    for(unsigned char c:str) if(c>=32&&c<=126)width+=glyphs[font][c-32].advance*k+spacing;
    if(center)x-=width/2;
    for(unsigned char c:str) {
        if(c<32||c>126)continue;
        auto& g=glyphs[font][c-32];
        if(c!=32)quad(x,y,g.w*k,g.h*k,color,1,g.x/size,g.y/size,(g.x+g.w)/size,(g.y+g.h)/size,skew);
        x+=g.advance*k+spacing;
    }
    return width;
}
int Hud::hover(float x,float y,Screen screen) const {
    x=x/scale-left;y=y/scale-top;
    if(screen==Screen::Guide||screen==Screen::Graphics||screen==Screen::Levels) {
        if(x>=menuX && x<=menuX+menuW && y>=backY && y<backY+72)
            return screen==Screen::Guide?0:screen==Screen::Levels?6:3;
        if(screen==Screen::Levels&&x>=menuX&&x<=menuX+levelW&&y>=levelY&&y<levelY+6*levelH)
            return int((y-levelY)/levelH);
        if(screen==Screen::Graphics&&x>=menuX&&x<=menuX+settingsW&&y>=settingsY&&y<settingsY+3*settingsH)
            return int((y-settingsY)/settingsH);
        return -1;
    }
    int rows=screen==Screen::Won?3:screen==Screen::Title?6:5;
    if(x<menuX||x>menuX+menuW||y<menuY||y>=menuY+rows*menuH)return -1;
    return int((y-menuY)/menuH);
}
void Hud::graphics(const Interface& controls,const Stats& stats) {
    const auto& v=stats.video;
    const auto& active=v.active;
    text("GRAPHICS",132,159,74,white,2,-3);
    text(clipped(stats.adapter,85),menuX,273,25,grey,1,1);

    // Three settings, each with a short explanation of its current mode.
    const char* labels[]={"NVIDIA DLSS Super Resolution","NVIDIA Reflex Low Latency","DLSS Frame Generation"};
    const bool available[]={v.dlssAvailable,v.reflexAvailable,v.maxMultiplier>=2};
    const std::string values[]={resolutionMode(active.upscale),reflexMode(active.reflex),multiplier(active.multiplier)};
    const char* details[]={
        active.upscale==Upscale::Native?"Render at full output resolution.":"Reconstruct detail with the DLSS transformer preset K.",
        active.reflex==Reflex::Boost?"Boost can lower latency and increase GPU power use.":"Reduce latency by timing CPU work to match the GPU.",
        active.multiplier>1?"Applies during gameplay. Reflex stays on.":"Generate extra frames between rendered frames."};
    for(int i=0;i<3;i++) {
        float y=settingsY+i*settingsH;
        bool selected=controls.selected==i;
        uint32_t color=selected?ink:available[i]?white:grey;
        quad(menuX,y,settingsW,settingsH-10,selected?amber:0xb909141c);
        if(!selected)quad(menuX,y+settingsH-11,settingsW,1,0x597c9099);
        text(labels[i],menuX+30,y+20,31,color);
        text(available[i]?details[i]:"Unavailable on this configuration.",menuX+31,y+66,21,selected?ink:grey);
        text(values[i],menuX+835,y+39,29,selected?ink:available[i]?gold:grey,0,1,true);
        if(available[i]) {
            float x=menuX+settingsW-47;
            line(x,y+47,x+11,y+58,3,color);
            line(x,y+67,x+11,y+56,3,color);
        }
    }

    // Keep source and output dimensions distinct, including on an ultrawide display.
    constexpr float column=1240,span=540;
    int ow=v.outputWidth>0?v.outputWidth:int(w), oh=v.outputHeight>0?v.outputHeight:int(h);
    int rw=v.renderWidth>0?v.renderWidth:ow, rh=v.renderHeight>0?v.renderHeight:oh;
    quad(column,settingsY,span,3,amber);
    text("RENDER RESOLUTION",column,365,22,grey,1,2);
    text(dimensions(rw,rh),column,396,47,white,1);
    text("OUTPUT RESOLUTION",column,490,22,grey,1,2);
    text(dimensions(ow,oh),column,521,47,white,1);
    quad(column,588,span,1,0x807d9099);
    text("F3",column,617,23,gold,1);
    text(controls.telemetry?"Telemetry on":"Telemetry off",column+74,616,24,white);
    text("F4",column,665,23,gold,1);
    text(controls.uncapped?"Frame limit off":"Frame limit 144 FPS",column+74,664,24,white);
    if(!v.message.empty())text(clipped(v.message,110),menuX,756,24,gold,1);
    text("UP / DOWN   SELECT     LEFT / RIGHT   CHANGE     ENTER   CYCLE",menuX,819,20,grey,1,1);
    const bool back=controls.selected==3;
    quad(menuX,backY,menuW,72,back?amber:0xee182733);
    text("BACK",menuX+30,backY+19,29,back?ink:white,0,2);
    text("ESC",menuX+392,backY+23,21,back?ink:grey,1,1);
    text(graphicsCredit(v),column,backY+23,21,grey,1,1);
}
// Elevations of the active machinery. All dimensions below are in drawing units.
void Hud::schematic(int tier,float x,float y) {
    constexpr uint32_t faint=0x7890b5c3;
    auto edge=[&](float a,float b,float c,float d,uint32_t color=grey,float weight=2) {
        line(x+a,y+b,x+c,y+d,weight,color);
    };
    auto frame=[&](float a,float b,float w,float h,uint32_t color=grey) {
        edge(a,b,a+w,b,color);edge(a,b+h,a+w,b+h,color);
        edge(a,b,a,b+h,color);edge(a+w,b,a+w,b+h,color);
    };
    auto arc=[&](float a,float b,float r,uint32_t color,float start=0,float end=2*pi) {
        for(int i=0;i<80;i++) {
            float t=start+(end-start)*i/80,t2=start+(end-start)*(i+1)/80;
            edge(a+r*cosf(t),b+r*sinf(t),a+r*cosf(t2),b+r*sinf(t2),color);
        }
    };
    auto plate=[&](float a,float b,float width) {
        edge(a,b,a+width,b,white,3);
        for(float i=0;i<width-14;i+=13)edge(a+i,b+14,a+i+14,b,faint);
    };
    auto arrow=[&](float a,float b,float c,float d,uint32_t color) {
        float len=std::hypot(c-a,d-b),u=(c-a)/len,v=(d-b)/len;
        edge(a,b,c,d,color,3);
        for(int side:{-1,1})edge(c,d,c-14*u+9*v*side,d-14*v-9*u*side,color,3);
    };
    switch(tier) {
    case 1:
        plate(-256,114,512);
        frame(-195,-111,390,16);frame(-68,-125,136,35,white);
        for(float sign:{-1.f,1.f}) {
            frame(sign*174-8,-95,16,209);
            edge(sign*40,-90,sign*40,-53,grey,4);
            arrow(sign*115,-45,sign*115,72,amber);
            for(int j=0;j<7;j++)edge(sign*147,j*24-60,sign*155,j*24-60,faint);
        }
        frame(-76,-53,152,87,white);
        frame(-76,17,152,17,amber);
        for(int i=-72;i<67;i+=14)edge(i,34,i+12,17,amber);
        frame(-98,94,196,20,white);
        arc(0,-11,11,gold);arc(0,-11,27,faint);
        break;
    case 2:
        for(float sign:{-1.f,1.f}) {
            plate(sign>0?155:-285,72,130);
            edge(sign*223,72,sign*223,-111);
            edge(sign*223,-72,sign*182,-111);
            edge(sign*223,-111,0,-111,white);
            edge(sign*20,-111,sign*10,26,white,3);
            edge(0,-111,sign*138,-14,faint);
            arc(sign*138,-14,31,faint);
        }
        arc(0,-111,169,faint,.6f,pi-.6f);
        arc(0,-111,11,amber);arc(0,58,32,white);arc(0,58,22,gold);
        arrow(-152,116,152,116,amber);
        break;
    case 3:
        for(int j=0;j<3;j++) {
            float a=-117+j*69.f;
            frame(a,-107,39,77);frame(a,30,39,77);
            edge(a,-30,a+19,-9);edge(a+19,-9,a+39,-30);
            edge(a,30,a+21,13);edge(a+21,13,a+39,30);
        }
        plate(-167,107,278);
        frame(-282,-35,115,70,white);frame(-257,-49,48,98);
        arc(209,0,65,white);arc(209,0,49,faint);arc(209,0,22,amber);
        for(float sign:{-1.f,1.f}) {
            edge(209,sign*36,209,sign*96,gold);
            edge(209+sign*36,0,209+sign*96,0,gold);
            edge(-155,sign*17,74,sign*7,blue);
        }
        arrow(-190,0,207,0,blue);
        break;
    case 4:
        for(float sign:{-1.f,1.f}) {
            frame(sign*170-8,-132,16,264);frame(sign*184,-115,sign*33,230,faint);
            for(int j=0;j<10;j++)edge(sign*183,-98+22*j,sign*216,-98+22*j,amber,4);
            arrow(sign*253,sign*100,sign*253,-sign*100,blue);
        }
        for(int j=0;j<=8;j++) {
            float h=118-j*30.f,side=j%2?1.f:-1.f;
            edge(side*162,h,side*87,h,white,4);
            if(j<8)edge(side*87,h,-side*87,h-30,blue);
            if(j==3||j==6)frame(side*120-12,h-24,24,20,gold);
        }
        break;
    case 5:
        for(int j=-5;j<=5;j++) {
            float a=j*47.f,extent=std::abs(j)*9.f+32;
            for(float sign:{-1.f,1.f}) {
                frame(a-12,sign*121,24,-extent*sign,faint);
                edge(a-12,sign*(121-extent),a+12,sign*(121-extent),white,4);
            }
        }
        for(int j=-120;j<120;j++) {
            auto wave=[](int t) { return 64*sinf(t*.23f)*expf(-.00029f*t*t); };
            edge(j*2.35f,wave(j),(j+1)*2.35f,wave(j+1),amber,3);
        }
        break;
    case 6:
        for(int j=0;j<16;j++) {
            float a=j*pi/8,dx=cosf(a),dy=sinf(a);
            edge(dx*47,dy*47,dx*95,dy*95,grey,j%2?2:7);
            edge(dx*113,dy*113,dx*127,dy*127,gold,3);
        }
        arc(0,0,110,white);arc(0,0,96,amber);arc(0,0,46,white);arc(0,0,30,amber);
        for(float sign:{-1.f,1.f}) {
            frame(sign*149,-52,sign*61,104,faint);
            frame(sign*210,-28,sign*38,56,white);
            arrow(sign*278,0,sign*133,0,amber);
        }
        break;
    }
}
void Hud::levels(const Interface& controls) {
    int selected=controls.selected;
    bool back=selected==6;
    int level=back?controls.resumeLevel:selected+1;
    auto& tier=tiers[level-1];
    text("TIER SELECT",132,148,74,white,2,-3);
    text("BEST TIME",menuX+592,240,20,grey,1,1);
    for(int i=0;i<6;i++) {
        float y=levelY+i*levelH;
        bool active=selected==i;
        uint32_t color=active?ink:white;
        quad(menuX,y,levelW,levelH-9,active?amber:0xbd11212d);
        text("0"+std::to_string(i+1),menuX+22,y+23,31,active?ink:gold,1);
        quad(menuX+86,y+23,2,40,active?0x68101b26:0x688997a1);
        text(tiers[i].name,menuX+117,y+24,31,color);
        text(controls.best[i]?clockText(controls.best[i]*dt):"--:--.---",
             menuX+593,y+26,26,active?ink:controls.best[i]?blue:grey,1,1);
    }
    constexpr float page=1010,span=770;
    text("K-RANGE 04    /    "+std::to_string(std::count_if(controls.best.begin(),controls.best.end(),
         [](auto ticks){ return ticks>0; }))+" OF 6 CLEARED",page,183,25,white,1,1);
    for(int i=0;i<6;i++)quad(page+130*i,234,120,5,controls.best[i]?blue:i==level-1?amber:0xff435564);
    quad(page,levelY,span,386,0xe90a202e);
    for(int i=1;i<20;i++)quad(page+i*span/20,levelY,1,386,0x296892a6);
    for(int i=1;i<10;i++)quad(page,levelY+i*38.6f,span,1,0x296892a6);
    text(tier.equipment,page+20,levelY+13,21,grey,1,2);
    text(tier.rating,page+span-148,levelY+343,21,gold,1,1,true);
    schematic(level,page+span/2,levelY+193);
    text(tier.technique,page,710,38,white);
    text(tier.instruction,page,770,24,grey);
    quad(menuX,backY,menuW,72,back?amber:0xee182733);
    text("BACK",menuX+30,backY+19,29,back?ink:white,0,2);
    text("ESC",menuX+419,backY+23,21,back?ink:grey,1,1);
    text("W / S   SELECT    ENTER   "+std::string(back?"BACK":"START TIER"),page,backY+24,21,grey,1,1);
    if(!back)text("D   WATCH ROUTE",page+553,backY+24,21,gold,1,1);
}

void Hud::menu(const Game& game,const Interface& controls,const Stats& stats) {
    auto screen=controls.screen;
    bool title=screen==Screen::Title, won=screen==Screen::Won, guide=screen==Screen::Guide;
    bool complete=won&&game.s.level==6;
    // Keep the entire monitor filled without stretching a concept plate.
    float sx=std::min(1.f,(w/h)/(16.f/9)),sy=std::min(1.f,(h/w)*(16.f/9));
    quad(-left,-top,w/scale,h/scale,0xffffffff,title?2:won?3:4,(1-sx)/2,(1-sy)/2,(1+sx)/2,(1+sy)/2);
    quad(-left,-top,w/scale,h/scale,guide||screen==Screen::Graphics||screen==Screen::Levels?0xc3081017:0x24081017);
    for(int i=0;i<256;i++) {
        float t=i/255.f;
        uint32_t a=uint32_t(248*std::clamp(1.44f-2.37f*t,0.f,1.f));
        quad(-left+i*(w/scale)/256,-top,(w/scale)/256,h/scale,(a<<24)|0x081119);
    }
    for(int j=0;j<3;j++)quad(145+j*20,91,13,31,amber,0,0,0,1,1,12);
    text("ALPINE KINETIC DIRECTORATE",230,95,21,white,1,3);
    if(screen==Screen::Levels) {
        levels(controls);
        return;
    }
    if(screen==Screen::Graphics) {
        graphics(controls,stats);
        return;
    }
    if(guide) {
        text("FIELD MANUAL",132,159,74,white,2,-3);
        text("MARK IV",menuX,282,27,amber,1,2);
        text("Catch a moving mass. Aim to redirect its pull. Fire before the coils overheat.",menuX+185,278,30,white);
        const char* keys[]={"W A S D","MOUSE","RMB","LMB","SPACE","Q","SHIFT","E + LMB"};
        const char* actions[]={"Move","Aim and steer the bank","Catch a mass or arrest a fall","Fire slug or caught shard",
                               "Jump onto suspended blocks","Vent to vault or blast a Striker","Brake and hold the vector","Inject momentum into a target"};
        const char* options[]={"R","BACKSPACE","H","T","F1","F3","M","- / +"};
        const char* functions[]={"Restart current tier","Retry checkpoint","Toggle HUD","Toggle tier timer","Toggle guidance",
                                 "Toggle frame timing","Toggle sound","Adjust mouse sensitivity"};
        for(int i=0;i<8;i++) {
            float y=375+i*55;
            for(int j=0;j<2;j++) {
                float x=menuX+j*820;
                quad(x,y-7,704,1,0x44687674);
                text(j?options[i]:keys[i],x,y,26,gold,1);
                text(j?functions[i]:actions[i],x+203,y,26,white);
            }
        }
        quad(menuX+820,808,704,1,0x44687674);
        quad(menuX,808,704,1,0x44687674);
        text("PERFECT",menuX,815,26,gold,1);
        text("Catch as the mass enters reach",menuX+203,815,26,white);
        text("F2",menuX+820,815,26,gold,1);
        text("Graphics settings",menuX+1023,815,26,white);
        quad(menuX,backY,menuW,72,amber);
        text("BACK",menuX+30,911,29,ink,0,2);
        text("ESC",menuX+392,915,21,ink,1,1);
        text(controls.uncapped?"F4   Frame limit off":"F4   Frame limit 144 FPS",menuX+820,913,25,grey,1);
        return;
    }
    const auto& s=game.s;
    if(title) {
        text("IMPULSE",114,156,151,white,2,-8,false,29);
        text("BANK",114,300,151,amber,2,-8,false,29);
    } else {
        text(complete?"LOOP":s.level?"TIER 0"+std::to_string(s.level):"TRIAL",122,151,128,white,2,-6,false,23);
        text(complete?"BROKEN":won?"CLEAR":"PAUSED",122,276,128,amber,2,-6,false,23);
        if(s.level)text(tiers[s.level-1].name,menuX,449,35,white);
        text(clockText(s.tick*dt)+"   /   "+std::to_string(s.kills)+(s.kills==1?" MACHINE DOWN":" MACHINES DOWN"),
             menuX,499,22,grey,1,1);
    }
    std::string first=controls.resumeLevel>1?"CONTINUE TIER 0"+std::to_string(controls.resumeLevel):
                      controls.best[0]?"REPLAY CAMPAIGN":"START CAMPAIGN";
    const std::string primary[]={first,"FIELD MANUAL","TIER SELECT","GRAPHICS","WATCH DEMO","EXIT"};
    const char* pause[]={"RESUME","FIELD MANUAL","RESTART TIER","GRAPHICS","MAIN MENU"};
    const char* win[]={complete?"REPLAY CAMPAIGN":"NEXT TIER","REPLAY TIER","MAIN MENU"};
    for(int i=0;i<(won?3:title?6:5);i++) {
        float y=menuY+i*menuH;
        bool active=controls.selected==i;
        auto color=active?ink:white;
        if(active) {
            quad(menuX,y,menuW,menuH-5,amber);
            float x=menuX+menuW-66;
            line(x,y+33,x+27,y+33,3,color);
            line(x+15,y+21,x+27,y+34,3,color);
            line(x+15,y+45,x+27,y+32,3,color);
        }
        else quad(menuX,y+menuH-5,menuW,1,0x396b7e88);
        text(title?primary[i]:(won?win:pause)[i],menuX+30,y+16,29,color,0,2);
        if(i==3)text("F2",menuX+385,y+20,22,active?ink:grey,1,1);
    }
    if(title||won) {
        const int focus=title?controls.resumeLevel:std::min(s.level+1,6);
        constexpr float x=1220,y=831;
        quad(x,y,562,143,0xe708141d);
        text(complete?"K-RANGE 04   /   CORE OFFLINE":title?"K-RANGE 04   /   CAMPAIGN":"K-RANGE 04   /   NEXT TIER",
             x+26,y+18,20,grey,1,2);
        text(complete?"Resonance stopped":tierLabel(focus),x+26,y+53,32,white);
        for(int i=0;i<6;i++)quad(x+26+i*87,y+111,78,6,
            i+1==focus&&!complete?amber:controls.best[i]?blue:0xff495866);
    }
    if(won)text(graphicsCredit(stats.video),menuX,800,22,grey,1,1);
    text("W / S   SELECT       ENTER   CONFIRM",menuX,978,19,grey,1,1);
    if(controls.muted)text("M   UNMUTE",menuX+545,978,19,gold,1,1);
}
namespace {
struct Guidance {
    std::string status,action;
    bool urgent{};
};
std::string seconds(float value) {
    char buf[32];
    snprintf(buf,sizeof(buf),"%.1f S",std::max(0.f,value));
    return buf;
}
Guidance campaignPrompt(const State& s,const Body* target) {
    using enum Kind;
    auto& p=s.player;
    bool armed=s.bank.power()>0;
    float z=p.pos.z;
    const Body *nearest=nullptr,*gate=nullptr,*bridge=nullptr,*boss=nullptr,*source=nullptr;
    int machines=0;
    bool girder=false,firstPier=false;
    float eta=100;
    for(size_t i=0;i<primaryCount;i++) {
        const auto& b=s.bodies[i];
        if(!b.active||b.friendly)continue;
        if(b.id==s.bank.source)source=&b;
        if(b.kind==Gate)gate=&b;
        if(b.kind==Block&&b.home.z==12)bridge=&b;
        if(b.kind==Boss)boss=&b;
        if(b.kind==Hopper&&b.home.z<100)firstPier=true;
        if(b.kind==Girder&&b.vel.y<0&&std::abs(p.pos.x-b.pos.x)<b.half.x+.6f&&
           std::abs(p.pos.z-b.pos.z)<b.half.z+.6f)girder=true;
        if(b.kind==Wave&&b.phase>0) {
            float t=(std::hypot(p.pos.x-b.pos.x,p.pos.z-b.pos.z)-b.half.x)/b.phase;
            if(t>0)eta=std::min(t,eta);
        }
        if(b.kind==Ram||b.kind==Gyro||b.kind==Hopper||b.kind==Striker) {
            ++machines;
            if(!nearest||length(p.eye()-b.pos)<length(p.eye()-nearest->pos))nearest=&b;
        }
    }
    const char* exit=p.aim().z<0?"Turn back toward the exit.":"W   Move through the far exit.";
    if(s.level==1) {
        if(!s.stepped) {
            if(bridge&&bridge->stasis>0) {
                std::string timer="HOLD   /   "+seconds(bridge->stasis);
                if(!p.grounded&&z>9.6f)return {timer,"Release W to land on the hammer."};
                return {timer,"W + SPACE   Jump onto the suspended hammer."};
            }
            if(armed)return {"DROP TEST","LMB   Empty the bank. Catch the hammer over the gap."};
            if(z<6.2f)return {"DROP TEST","W   Approach the striped edge. Stop before the gap."};
            return {"DROP TEST","RMB   Catch the falling hammer when the gold prompt appears."};
        }
        if(z<16)return {"CROSS THE PIT","W + SPACE   Jump to the far side. Keep the charge."};
        if(gate)return {"BLAST DOOR",armed?"LMB   Aim at the door and fire a tungsten slug.":
                          "RMB   Catch a falling block to charge a slug."};
        if(!nearest)return {"DOOR OPEN",exit};
        if(z<30)return {"RAM-RIG","Move through the open door and face the Ram-Rig."};
    }
    if(s.level==2) {
        if(source&&source->kind==Shell&&s.bank.mass>0)
            return {"SHELL   /   "+seconds(source->stasis),"LMB   Aim at the Hopper and send its shell back.",true};
        if(armed&&s.bank.power()>70000)
            return {"PENDULUM BANKED",p.aim().z<.92f?"Face straight across the gap and level your aim.":
                    "Q   Launch across the gap. Release Shift."};
        if((z>=10&&z<60)||(z>=76&&z<126))
            return {"SPILLWAY","Keep facing the far pier. Brake with Shift after landing."};
        if(z<10||(z<76&&!firstPier)) {
            if(armed)return {"HARVEST","LMB   Empty the bank. Catch the weight at the bottom of its swing."};
            if(z<(firstPier?6:72))return {"50 M CROSSING","W   Approach the edge beneath the pendulum."};
            return {"50 M CROSSING","SPACE   Ride the weight. RMB at the low point, then Q to launch."};
        }
        if(!nearest)return {"PIERS CLEAR",exit};
        return {"HOPPER   /   "+std::to_string(machines)+" LEFT",armed?
                "LMB   Aim at the Hopper and fire.":"RMB   Catch a mortar shell. LMB to return it."};
    }
    if(s.level==4) {
        int next=s.checkpoint+1;
        if(next>8)return {"400 M   /   TOP DECK",exit};
        int altitude=int(std::round(p.pos.y));
        std::string height=std::to_string(altitude)+" M   /   "+std::to_string(next*50)+" M";
        if(armed&&p.pos.y>=next*50-16&&p.pos.y<=next*50+19&&nearest&&nearest->tier==next)
            return {height,"Q   Vent now to strike the guard and land.",true};
        if(!p.grounded&&!armed)return {height,"Release movement keys to settle on the landing."};
        if((next%2?1.f:-1.f)*cosf(p.yaw)<.5f)return {height,"Turn around to face the opposite deck."};
        if(!armed)return {height,"RMB   Catch a rising counterweight near the middle of the deck."};
        return {height,p.pitch<.64f?"Look steeply up toward the opposite deck. Hold W to rise.":
                       "W   Ride the pull. Vent when the next deck is within 16 m."};
    }
    if(s.level==6&&boss) {
        std::string phase="PHASE "+std::to_string(4-boss->hp)+"   /   ";
        if(p.arrested)return {phase+"FALL ARRESTED",
            armed?"LMB   Release the fall energy before your next catch.":"Stay clear of the rotor as you land."};
        if(!p.grounded&&p.pos.y>5&&p.vel.y<-14&&!armed) {
            if(p.pos.y<20)return {phase+"FALL","RMB   Arrest your fall now!",true};
            return {phase+std::to_string(int(p.pos.y))+" M","Wait until you drop below 20 m to arrest the fall."};
        }
        if(!p.grounded&&p.pos.y>8)return {phase+std::to_string(int(p.pos.y))+" M",
            armed?"LMB   Discharge the fall energy before your next catch.":"Prepare to arrest the fall on the way down."};
        if(eta<100&&p.grounded) {
            if(eta<.95f)return {phase+"SHOCKWAVE","Q   Floor-vent over the wave now!",true};
            return {phase+seconds(eta),"Wait for the ring to approach, then press Q."};
        }
        if(armed&&!s.bank.perfect)
            return {phase+"BANKED","LMB   Clear this charge. Catch the next mass as it enters reach."};
        if(boss->state==2) {
            Vec3 d=boss->pos+Vec3{0,-3,-3}-p.eye();
            if(armed) {
                if(length(d)>45)return {phase+"PERFECT","Move within 45 m of the clutch."};
                if(dot(norm(d),p.aim())<.986f)return {phase+"PERFECT","Aim at the exposed copper clutch."};
                return {phase+"CLUTCH OPEN","E + LMB   Inject the perfect catch now!",true};
            }
            return {phase+"CLUTCH OPEN","RMB   Catch the flying mass as soon as it enters reach."};
        }
        return {phase+"CHARGING","Watch for the expanding ring. Q vaults over it even with an empty bank."};
    }
    // Shared combat reads the live machine pool, including stragglers behind the player.
    std::string status=std::to_string(machines)+(machines==1?" MACHINE":" MACHINES");
    if(s.level==5) {
        status+="   /   PULSE "+seconds(s.pulse);
        if(girder)return {status,armed||(target&&target->kind!=Girder)?
            "Move clear of the falling girder!":"RMB   Catch the girder or move clear!",true};
    }
    if(!nearest)return {"RANGE CLEAR",exit};
    if(target&&target->kind==Ram)return {status,"RMB   Catch the charge. Fire into the exposed radiator.",true};
    if(target&&target->kind==Shell)return {status,"RMB   Catch the incoming shell.",true};
    if(dot(norm(nearest->pos-p.eye()),p.aim())<-.25f)return {status,"Turn around. A machine is behind you."};
    if(nearest->kind==Ram) {
        if(nearest->state==3)return {status,armed?"LMB   Fire at the stunned Ram's radiator.":
            s.level==1?"Wait for the next Ram charge. Catch it with RMB.":"Catch a flying shard or the next Ram charge."};
        if(s.level==3&&!s.breaches)return {status,"Lure a Ram into a column. Catch a flying shard."};
        return {status,armed?"Dodge the Ram, then shoot the radiator on its back.":
                             "RMB   Catch the charging Ram to expose its radiator."};
    }
    if(s.bank.mass>0)return {status,"LMB   Fire the held shard or wait for a tungsten slug."};
    if(nearest->kind==Gyro)return {status,armed?"LMB   Hit the glowing center with a slug above 250 m/s.":
                                "Catch a shell or shard to charge a tungsten slug."};
    if(nearest->kind==Striker)return {status,armed?"LMB   Shoot the swinging Striker.":
                                   "Dodge the Striker and catch a falling girder."};
    return {status,armed?"LMB   Fire at the mortar emplacement.":"Catch a shell or girder and fire at the Hopper."};
}
// A 140 ms catch input can be buffered before contact. Lead the cue slightly
// so the engineer can press during that window as fast debris approaches.
const Body* incomingShot(const State& s) {
    const auto& p=s.player;
    if(!s.level||p.cooldown||s.bank.power()||s.hitstop||s.won)return nullptr;
    // In a fast fall an early press immediately arrests the suit.
    if(!p.grounded&&!p.arrested&&p.vel.y<-14)return nullptr;
    constexpr float lead=.11f;
    size_t count=s.level==6?s.bodies.size():primaryCount;
    for(size_t i=0;i<count;++i) {
        const auto& b=s.bodies[i];
        if(!b.active||b.friendly||b.stasis)continue;
        if(b.kind!=Kind::Shell&&!(s.level==6&&b.kind==Kind::Shard&&b.tier))continue;
        if(length(b.vel)<1.5f)continue;
        Vec3 d=b.pos-p.eye(),v=b.vel-p.vel;
        if(dot(d,v)>=0)continue;
        Vec3 projected=d+v*lead-Vec3{0,.5f*21*lead*lead,0};
        float range=length(projected);
        if(range>(b.kind==Kind::Shell?7.f:6.f))continue;
        if(s.level!=6&&range>2.4f&&dot(norm(projected),p.aim())<-.2f)continue;
        return &b;
    }
    return nullptr;
}
}

void Hud::inGame(const Game& game,const Interface& controls,const Stats& stats,const std::vector<Fx>& effects) {
    auto& s=game.s;
    if(s.finale>0)return;
    auto& p=s.player;
    bool armed=s.bank.power()>0;
    auto target=game.catchTarget();
    float x=66-left,y=936+top;
    uint32_t color=armed?gold:target?blue:white;
    if(s.dead) {
        quad(-left,-top,w/scale,h/scale,0x882d0d06);
        text("SIGNAL LOST",960,455,66,white,2,-2,true);
        text("RESTORING CHECKPOINT",960,570,21,white,1,3,true);
        return;
    }
    if(controls.hidden)return;
    for(int i=0;i<4;i++) {
        float a=i*pi/2,dx=cosf(a),dy=sinf(a);
        float start=target?14.f:7.f;
        line(960+dx*start,540+dy*start,960+dx*(start+9),540+dy*(start+9),5,0xb3071118);
        line(960+dx*start,540+dy*start,960+dx*(start+9),540+dy*(start+9),2.5f,color);
    }
    quad(958,538,4,4,color);
    quad(x-18,y-18,360,114,0xce07111a);
    quad(x-18,y-18,4,114,color);
    Vec3 heading=norm(s.bank.impulse);
    float bearing=atan2f(dot(heading,forward(p.yaw+pi/2,0)),dot(heading,forward(p.yaw,0)));
    for(int i=0;i<48;i++) {
        float a=2*pi*i/48,dx=sinf(a),dy=-cosf(a);
        float r=i%6==0?25:30;
        line(x+41+dx*r,y+39+dy*r,x+41+dx*35,y+39+dy*35,2,i%6==0?white:0xbba0b1c2);
    }
    if(armed) {
        float dx=sinf(bearing),dy=-cosf(bearing);
        for(float side:{-1.f,1.f})
            line(x+41+dx*24,y+39+dy*24,x+41-dx*14+dy*10*side,y+39-dy*14-dx*10*side,4,gold);
    } else quad(x+38,y+36,6,6,color);
    text(std::to_string(int(std::round(s.bank.power()))),x+103,y-5,40,color,1);
    text("N s",x+257,y+9,21,grey,1);
    quad(x+272,y+21,3,3,grey);
    text("HEAT",x+104,y+50,18,grey,1,1);
    quad(x+170,y+56,144,8,0xff44515b);
    quad(x+170,y+56,144*s.bank.heat,8,s.bank.heat>=.65f?0xffff4923:gold);
    if(s.flowTime>0) {
        quad(x-18,y-61,150,38,0xce07111a);
        text("FLOW  "+std::to_string(s.flow)+"x",x-3,y-55,22,white,1,2);
        quad(x-18,y-26,150*s.flowTime/2.8f,3,blue);
    }
    if(controls.timer||controls.screen==Screen::Demo) {
        quad(1605+left,48-top,244,56,0xcc07111a);
        text(clockText(s.time),1727+left,56-top,34,white,1,1,true);
    }
    if(controls.telemetry) {
        char buf[128];
        const auto& v=stats.video;
        const auto& active=v.active;
        quad(59-left,49-top,650,108,0xe107111a);
        char latency[32]="--";
        if(v.pcLatencyMs>0)snprintf(latency,sizeof(latency),"%.2f ms",v.pcLatencyMs);
        snprintf(buf,sizeof(buf),"%.0f RENDER FPS   GPU %.2f ms   SIM TO GPU %s",controls.fps,stats.gpuMs,latency);
        text(buf,76-left,57-top,21,white,1);
        snprintf(buf,sizeof(buf),"%s%s  REFLEX %s  FG %s  %s",
                 active.upscale==Upscale::Native?"":"DLSS ",resolutionMode(active.upscale),
                 reflexMode(active.reflex),multiplier(active.multiplier).c_str(),
                 controls.uncapped?"FREE":"144 MAX");
        text(buf,76-left,89-top,21,gold,1);
        snprintf(buf,sizeof(buf),"%dx%d > %dx%d   %.0f MiB PEAK   MOUSE %d%%",
                 v.renderWidth>0?v.renderWidth:int(w),v.renderHeight>0?v.renderHeight:int(h),
                 v.outputWidth>0?v.outputWidth:int(w),v.outputHeight>0?v.outputHeight:int(h),
                 stats.peakMiB,int(controls.sensitivity*50000+.5f));
        text(buf,76-left,121-top,21,grey,1);
    }
    if(controls.screen==Screen::Demo) {
        quad(728,49-top,464,48,0xe107111a);
        text(s.level?"ROUTE 0"+std::to_string(s.level)+"     /     ESC TO EXIT":"DEMO RUN     /     ESC TO EXIT",
             960,59-top,22,gold,1,1,true);
    }
    // A real catch always wins over a forecast, including a nearby Ram
    // or girder. The crosshair above only lights up within actual reach.
    if(!target)target=incomingShot(s);
    if(target) {
        const char* name=s.level==6?"NOW":target->kind==Kind::Block?"BLOCK":target->kind==Kind::Shell?"SHELL":
            target->kind==Kind::Ram?"RAM":target->kind==Kind::Pendulum?"PENDULUM":
            target->kind==Kind::Lift?"LIFT":target->kind==Kind::Girder?"GIRDER":"SHARD";
        quad(800,594,320,43,gold);
        text(std::string("RMB   CATCH ")+name,960,601,23,ink,1,1,true);
    }
    std::string cue;
    for(auto it=effects.rbegin();it!=effects.rend()&&it->age<.8f;it++) {
        switch(it->event.cue) {
            case Cue::Perfect:cue="PERFECT CATCH"; break;
            case Cue::Inject:cue="CLUTCH HIT";break;
            case Cue::Deflect:cue="DEFLECTED";break;
            case Cue::Pulse:cue="SEISMIC PULSE";break;
            case Cue::Arrest:cue="FALL ARRESTED";break;
            case Cue::Overheat:cue="EMERGENCY VENT"; break;
            case Cue::Kill:cue="MACHINE DOWN";break;
            case Cue::Checkpoint:cue="CHECKPOINT";break;
            case Cue::Whiff:cue="OUT OF REACH";break;
            default:break;
        }
        if(!cue.empty())break;
    }
    if(s.bank.heat>.78f)cue="THERMAL LIMIT";
    if(!cue.empty()) {
        quad(800,389,320,42,0xdb07111a);
        text(cue,960,397,21,gold,1,2,true);
    }
    if(!controls.hints)return;
    std::string hint;
    auto z=p.pos.z;
    bool urgent=false;
    if(s.level) {
        auto prompt=campaignPrompt(s,target);
        hint=prompt.action;
        urgent=prompt.urgent;
        float tx=48-left,ty=(controls.telemetry?171:48)-top;
        quad(tx,ty,475,88,0xd807111a);
        quad(tx,ty,4,88,urgent?amber:blue);
        text(tierLabel(s.level),tx+22,ty+10,25,white);
        text(prompt.status,tx+23,ty+47,22,urgent?gold:blue,1,1);
    } else if(z<9) {
        if(!armed)hint="Right-click as the falling block enters the gold ring.";
        else if(z<4)hint="Look level. Hold W and jump at the striped edge.";
        else hint="SPACE    Jump now and keep moving forward.";
    } else if(z<34)hint="Ride the pull. Fire through the pillar as you land.";
    else if(z<50)hint=armed?"LMB    Shoot through the pillar at the Sentinel.":"Catch a shell, falling block or flying shard.";
    else if(z<65)hint=armed?"Q    Face the upper deck and vault forward.":"Catch the pendulum near the bottom of its swing.";
    else if(z<105) {
        bool gate=false;
        for(auto& b:s.bodies) if(b.active&&b.kind==Kind::Gate)gate=true;
        hint=gate?(armed?"LMB    Fire down the center lane.":"Catch the charge or an incoming shell."):"Gate open. Advance to the flywheel.";
    } else {
        for(auto& b:s.bodies) if(b.kind==Kind::Boss&&b.active) {
            hint="CLUTCH  "+std::to_string(3-b.hp)+"/3     ";
            hint+=!armed?"Catch a side block. Jump the shockwave.":b.state==2?"Fire into the open clutch!":"Hold SHIFT to brake. Wait for the clutch to open.";
        }
    }
    if(!s.level&&armed&&s.bank.mass>0)hint="LMB    Launch your captured shard.";
    if(!hint.empty()) {
        float width=60;
        for(unsigned char c:hint)if(c>=32&&c<=126)width+=glyphs[0][c-32].advance*25/64.f;
        width=std::max(440.f,width);
        quad(960-width/2,818,width,54,urgent?gold:0xda07111a);
        quad(960-width/2,818,4,54,amber);
        text(hint,960,830,25,urgent?ink:white,0,0,true);
    }
}
const Overlay& Hud::draw(const Game& game,const Interface& controls,const Stats& stats,const std::vector<Fx>& effects) {
    ui.cover=controls.screen!=Screen::Play&&controls.screen!=Screen::Demo;
    ui.vertices.clear();
    if(ui.cover)menu(game,controls,stats);
    else inGame(game,controls,stats,effects);
    return ui;
}
}
