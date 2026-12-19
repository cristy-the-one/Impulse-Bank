#include "hud.hpp"
#include <cstdio>
#include <stdexcept>

namespace ib {
namespace {
constexpr int size=2048;
constexpr uint32_t ink=0xff0a131a, white=0xfff8f6ef, amber=0xffff701e, grey=0xffb8c5c9,
    gold=0xffffd477, blue=0xff78defd;
constexpr float menuX=138,menuY=560,menuW=480,menuH=80;
constexpr float settingsY=340,settingsW=1014,settingsH=124,backY=892;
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
    int ms=int(seconds*1000);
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
    if(screen==Screen::Guide||screen==Screen::Graphics) {
        if(x>=menuX && x<=menuX+menuW && y>=backY && y<backY+72)return screen==Screen::Guide?0:3;
        if(screen==Screen::Graphics&&x>=menuX&&x<=menuX+settingsW&&y>=settingsY&&y<settingsY+3*settingsH)
            return int((y-settingsY)/settingsH);
        return -1;
    }
    int rows=screen==Screen::Won?2:5;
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
void Hud::menu(const Game& game,const Interface& controls,const Stats& stats) {
    auto screen=controls.screen;
    bool title=screen==Screen::Title, won=screen==Screen::Won, guide=screen==Screen::Guide;
    // Keep the entire monitor filled without stretching a concept plate.
    float sx=std::min(1.f,(w/h)/(16.f/9)),sy=std::min(1.f,(h/w)*(16.f/9));
    quad(-left,-top,w/scale,h/scale,0xffffffff,title?2:won?3:4,(1-sx)/2,(1-sy)/2,(1+sx)/2,(1+sy)/2);
    quad(-left,-top,w/scale,h/scale,guide||screen==Screen::Graphics?0xc3081017:0x24081017);
    for(int i=0;i<256;i++) {
        float t=i/255.f;
        uint32_t a=uint32_t(248*std::clamp(1.44f-2.37f*t,0.f,1.f));
        quad(-left+i*(w/scale)/256,-top,(w/scale)/256,h/scale,(a<<24)|0x081119);
    }
    for(int j=0;j<3;j++)quad(145+j*20,91,13,31,amber,0,0,0,1,1,12);
    text("KINETIC PROVING GROUND",230,95,21,white,1,3);
    if(screen==Screen::Graphics) {
        graphics(controls,stats);
        return;
    }
    if(guide) {
        text("FIELD MANUAL",132,159,74,white,2,-3);
        text("Catch a moving mass. Aim to redirect its pull. Fire before the coils overheat.",menuX,282,31,white);
        const char* keys[]={"W A S D","MOUSE","RMB","LMB","SPACE","Q","SHIFT","E + LMB"};
        const char* actions[]={"Move","Aim and steer the bank","Catch inside the gold ring","Fire slug or caught shard",
                               "Jump","Vent into a forward vault","Brake and hold the vector","Inject into a nearby mass"};
        const char* options[]={"R","BACKSPACE","H","T","F1","F3","M","- / +"};
        const char* functions[]={"Restart the entire run","Retry checkpoint","Toggle HUD","Toggle run timer","Toggle guidance",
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
        text("F2",menuX+820,815,26,gold,1);
        text("Graphics settings",menuX+1023,815,26,white);
        quad(menuX,backY,menuW,72,amber);
        text("BACK",menuX+30,911,29,ink,0,2);
        text("ESC",menuX+392,915,21,ink,1,1);
        text(controls.uncapped?"F4   Frame limit off":"F4   Frame limit 144 FPS",menuX+820,913,25,grey,1);
        return;
    }
    if(title) {
        text("IMPULSE",114,164,151,white,2,-8,false,29);
        text("BANK",114,308,151,amber,2,-8,false,29);
    } else {
        text(won?"TRIAL":"RUN",122,172,136,white,2,-7,false,24);
        text(won?"CLEAR":"PAUSED",122,308,136,amber,2,-7,false,24);
        text(clockText(game.s.time)+"   /   "+std::to_string(game.s.kills)+" MACHINES DOWN",menuX,500,25,white,1,1);
    }
    const char* primary[]={"START RUN","FIELD MANUAL","WATCH DEMO","GRAPHICS","EXIT"};
    const char* pause[]={"RESUME","FIELD MANUAL","RESTART RUN","GRAPHICS","MAIN MENU"};
    const char* win[]={"RUN AGAIN","MAIN MENU"};
    for(int i=0;i<(won?2:5);i++) {
        float y=menuY+i*menuH;
        bool active=controls.selected==i;
        auto color=active?ink:white;
        if(active) {
            quad(menuX,y,menuW,72,amber);
            float x=menuX+422;
            line(x,y+36,x+27,y+36,3,color);
            line(x+15,y+24,x+27,y+37,3,color);
            line(x+15,y+48,x+27,y+35,3,color);
        }
        else quad(menuX,y+72,menuW,1,0x396b7e88);
        text((title?primary:won?win:pause)[i],menuX+30,y+19,30,color,0,2);
        if(i==3)text("F2",menuX+366,y+24,22,active?ink:grey,1,1);
    }
    if(won)text(graphicsCredit(stats.video),menuX,760,22,grey,1,1);
    text("W / S   SELECT       ENTER   CONFIRM",menuX,978,19,grey,1,1);
    if(controls.muted)text("M   UNMUTE",menuX+545,978,19,gold,1,1);
}
void Hud::inGame(const Game& game,const Interface& controls,const Stats& stats,const std::vector<Fx>& effects) {
    auto& s=game.s;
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
    text("N s",x+245,y+9,21,grey,1);
    quad(x+260,y+21,3,3,grey);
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
        text("DEMO RUN     /     ESC TO EXIT",960,59-top,22,gold,1,1,true);
    }
    if(target) {
        const char* name=target->kind==Kind::Block?"BLOCK":target->kind==Kind::Shell?"SHELL":
            target->kind==Kind::Ram?"RAM":target->kind==Kind::Pendulum?"PENDULUM":"SHARD";
        quad(815,594,290,43,gold);
        text(std::string("RMB   CATCH ")+name,960,601,23,ink,1,1,true);
    }
    std::string cue;
    for(auto it=effects.rbegin();it!=effects.rend()&&it->age<.8f;it++) {
        switch(it->event.cue) {
            case Cue::Perfect:cue="PERFECT CATCH"; break;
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
        quad(815,389,290,42,0xdb07111a);
        text(cue,960,397,21,gold,1,2,true);
    }
    if(!controls.hints)return;
    std::string hint;
    auto z=p.pos.z;
    if(z<9) {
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
    if(armed&&s.bank.mass>0)hint="LMB    Launch your captured shard.";
    if(!hint.empty()) {
        float width=std::max(440.f,float(hint.size())*13+62);
        quad(960-width/2,818,width,54,0xda07111a);
        quad(960-width/2,818,4,54,amber);
        text(hint,960,830,25,white,0,0,true);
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
