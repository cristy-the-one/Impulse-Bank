#include "audio.hpp"
#include "demo.hpp"
#include "campaign_demo.hpp"
#include "hud.hpp"
#include <objbase.h>
#include <timeapi.h>
#include <windowsx.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <cstdlib>

namespace ib {
using Clock=std::chrono::steady_clock;
using enum Screen;
namespace fs=std::filesystem;
// Progress is per Windows user. Automated runs use an isolated in-memory
// profile and never read or write personal records.
struct Progress {
    fs::path file;
    void read(Interface& ui) {
        const wchar_t* root=_wgetenv(L"LOCALAPPDATA");
        if(!root||!*root)return;
        file=fs::path(root)/L"Impulse Bank"/L"campaign-v1.txt";
        std::ifstream input(file);
        decode(input,ui);
    }
    static void decode(std::istream& input,Interface& ui) {
        std::string header;
        int level=0;
        std::array<uint32_t,6> times{};
        if(!(input>>header>>level)||header!="K-RANGE-04"||level<1||level>6)return;
        for(auto& time:times)if(!(input>>time)||time>120*86400)return;
        ui.resumeLevel=level;
        ui.best=times;
    }
    static void encode(std::ostream& out,const Interface& ui) {
        out<<"K-RANGE-04 "<<ui.resumeLevel<<'\n';
        for(auto time:ui.best)out<<time<<'\n';
    }
    void write(const Interface& ui) const {
        if(file.empty())return;
        std::error_code ec;
        fs::create_directories(file.parent_path(),ec);
        if(ec)return;
        auto pending=file;
        pending+=L".tmp";
        std::ofstream out(pending);
        encode(out,ui);
        out.close();
        if(out)MoveFileExW(pending.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    }
};
void loading(HWND window,int percent) {
    if(!IsWindowVisible(window))return;
    RECT bounds;
    GetClientRect(window,&bounds);
    int x=bounds.right/2,y=bounds.bottom/2;
    HDC dc=GetDC(window);
    auto fill=[&](RECT r,COLORREF color) {
        SetDCBrushColor(dc,color);
        FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    };
    fill(bounds,RGB(8,17,25));
    SetBkMode(dc,TRANSPARENT);
    SetTextAlign(dc,TA_CENTER|TA_TOP);
    HFONT font=CreateFontW(-42,0,0,0,900,TRUE,FALSE,0,DEFAULT_CHARSET,OUT_TT_PRECIS,
        CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Arial Black");
    auto prev=SelectObject(dc,font);
    SetTextColor(dc,RGB(248,246,239));
    TextOutW(dc,x,y-83,L"IMPULSE BANK",12);
    SelectObject(dc,prev);DeleteObject(font);
    fill({x-205,y,x+205,y+5},RGB(51,64,76));
    fill({x-205,y,x-205+percent*410/100,y+5},RGB(255,112,30));
    std::wstring label=std::wstring(percent<62?L"LOADING ARENA":L"PREPARING PIPELINES")+L"     /     "+std::to_wstring(percent)+L"%";
    SetTextColor(dc,RGB(189,198,202));
    TextOutW(dc,x,y+26,label.c_str(),int(label.size()));
#ifdef IB_STREAMLINE
    const wchar_t* credit=L"NVIDIA DLSS    /    NVIDIA Reflex";
    TextOutW(dc,x,y+62,credit,int(wcslen(credit)));
#endif
    ReleaseDC(window,dc);
}
struct Controls {
    bool quit{},focused{},locked{},moved{},lostFocus{},absolute{};
    int lastX{},lastY{};
    bool held[256]{},pressed[256]{};
    int x{},y{},dx{},dy{};
    void key(unsigned vk,bool down) {
        if(vk>=256)return;
        if(!held[vk]&&down)pressed[vk]=true;
        held[vk]=down;
    }
    void clear() {
        std::fill_n(pressed,256,false);
        dx=dy=0;moved=false;
    }
    void lock(HWND window,bool enable) {
        if(enable==locked)return;
        locked=enable;absolute=false;
        if(enable) {
            RECT rect{};
            GetClientRect(window,&rect);
            MapWindowPoints(window,nullptr,(POINT*)&rect,2);
            ClipCursor(&rect);
            SetCursor(nullptr);
        } else {
            ClipCursor(nullptr);
            SetCursor(LoadCursorW(nullptr,IDC_ARROW));
        }
    }
} input;
LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM key,LPARAM param) {
    switch(msg) {
        case WM_CLOSE:input.quit=true;return 0;
        case WM_SETFOCUS: input.focused=true;return 0;
        case WM_KILLFOCUS:
            input.focused=false;input.lostFocus=true;
            input.lock(hwnd,false);input.clear();
            std::fill_n(input.held,256,false);return 0;
        case WM_KEYUP:case WM_KEYDOWN:input.key(UINT(key),msg==WM_KEYDOWN);return 0;
        case WM_LBUTTONUP:case WM_LBUTTONDOWN:input.key(VK_LBUTTON,msg==WM_LBUTTONDOWN);return 0;
        case WM_RBUTTONUP:case WM_RBUTTONDOWN:input.key(VK_RBUTTON,msg==WM_RBUTTONDOWN);return 0;
        case WM_MOUSEMOVE:
            input.x=GET_X_LPARAM(param);input.y=GET_Y_LPARAM(param);input.moved=true;return 0;
        case WM_SETCURSOR:if(input.locked){SetCursor(nullptr);return TRUE;}break;
        case WM_INPUT: {
            RAWINPUT mouse{}; UINT size=sizeof(mouse);
            if(input.locked && GetRawInputData((HRAWINPUT)param,RID_INPUT,&mouse,&size,sizeof(RAWINPUTHEADER))==size
               &&mouse.header.dwType==RIM_TYPEMOUSE) {
                auto& m=mouse.data.mouse;
                if(m.usFlags&MOUSE_MOVE_ABSOLUTE) {
                    if(input.absolute) {
                        input.dx+=MulDiv(m.lLastX-input.lastX,GetSystemMetrics(SM_CXSCREEN),65535);
                        input.dy+=MulDiv(m.lLastY-input.lastY,GetSystemMetrics(SM_CYSCREEN),65535);
                    }
                    input.absolute=true;
                    input.lastX=m.lLastX;input.lastY=m.lLastY;
                } else {
                    input.absolute=false; input.dx+=m.lLastX;input.dy+=m.lLastY;
                }
            }
            break;
        }
    }
    return DefWindowProcW(hwnd,msg,key,param);
}
struct Stage {
    Batch world,dynamic,alpha,hand;
    Frame frame{};
    std::vector<Fx> effects;
    float kick{},speed{};
    int count{};
    int loaded=-1;
    Stage() { select(0); }
    void select(int level) {
        if(loaded==level)return;
        world.clear();
        if(level)buildRange(world,level);
        else buildArena(world);
        loaded=level;
    }
    void reset(const State& state) {
        select(state.level);
        frame={};effects.clear();count=0;kick=speed=0;
        // A checkpoint can already contain destroyed pillars. Restore settled rubble.
        for(auto& b:state.bodies) if(b.id&&b.kind==Kind::Pillar&&!b.active&&count<4)
            frame.breaks[count++]={b.home,10,{0,0,1},float(b.id)};
    }
    void animate(const Game& game,float elapsed,float aspect) {
        auto& s=game.s;
        for(auto& fx:effects)fx.age+=elapsed;
        std::erase_if(effects,[](auto& e){return e.age>2.4f;});
        for(auto& r:frame.breaks)r.age+=elapsed;
        auto& p=s.player;
        for(const Event& e:game.events) {
            if(e.cue==Cue::Clatter)continue;
            effects.push_back({e,0});
            if(e.cue==Cue::Break&&count<4)frame.breaks[count++]={e.pos,0,e.dir,float(e.id)};
            if(e.cue==Cue::Fire||e.cue==Cue::Vent||e.cue==Cue::Overheat)
                speed=(e.value>250?14.f:7.f)*46;
            if(e.cue==Cue::Perfect||e.cue==Cue::Catch)speed=-145;
        }
        // Damped FOV spring, independent of presentation rate.
        for(float t=elapsed;t>0;t-=dt) {
            float step=std::min(t,dt);
            speed+=(-18*18*kick-2*.92f*18*speed)*step;
            kick+=speed*step;
        }
        Vec3 right=forward(p.yaw+pi/2,0),aim=p.aim();
        frame.view={p.eye(),right,cross(aim,right),aim,(72+kick)*pi/180,aspect};
        frame.level=s.level;frame.time=s.time;frame.flash=0;frame.kick=kick/14;
        frame.point=p.eye()+aim*.5f;
        frame.radiance=Vec3{1.8f,1.05f,.24f}*std::min(1.f,s.bank.power()/25000);
        for(auto& b:s.bodies) if(b.active&&b.id==s.bank.source&&b.stasis>0) {
            frame.point=b.pos;
            frame.radiance={9,5.1f,1.6f};
        }
        for(auto& fx:effects) if(fx.age<.33f&&(fx.event.cue==Cue::Fire||fx.event.cue==Cue::Break)) {
            frame.flash=std::max(frame.flash,std::exp(-fx.age*20));
            frame.point=fx.event.pos+fx.event.dir*(fx.event.cue==Cue::Fire?std::min(fx.age*fx.event.value,7.f):0);
            frame.radiance=Vec3{4,41,74}*std::exp(-fx.age*11);
        }
        if(s.finale>0) {
            frame.point={0,6,38};
            frame.radiance=Vec3{1850,1210,380}*std::exp(-s.finale*4.8f);
        }
        buildFrame(dynamic,alpha,hand,game,frame.view,effects);
    }
};
struct Client {
    Game game{FragmentPool{}};
    Stage stage;
    Interface ui;
    Progress progress;
    Screen parent=Title;
    Input pending;
    HWND hwnd;
    Hud hud;
    Renderer gpu;
    Audio audio;
    int width,height;
    bool automated;
    double accumulator{};
    Client(HWND window,int w,int h,bool automated,VideoSettings video):
        hwnd(window),hud(w,h),gpu(hwnd,w,h,hud.atlas,game.fragments,video),width(w),height(h),automated(automated) {
        hud.atlas.rgba.clear();hud.atlas.rgba.shrink_to_fit();
        if(!automated)progress.read(ui);
        stage.animate(game,0,float(width)/height);
        if(gpu.stats.video.active.upscale!=Upscale::Native) {
            gpu.begin(false);
            gpu.draw(stage.frame,stage.world,stage.dynamic,stage.alpha,stage.hand,
                     hud.draw(game,ui,gpu.stats,stage.effects));
            gpu.wait();
        }
    }
    void show(Screen screen) {
        input.lock(hwnd,!automated&&screen==Play&&input.focused);
        ui.screen=screen;ui.selected=0;
        pending={};pending.yaw=game.s.player.yaw;pending.pitch=game.s.player.pitch;
        accumulator=0;
    }
    void start(Screen screen,bool checkpoint=false) {
        if(checkpoint)game.retry();else game.restart();
        stage.reset(game.s);
        gpu.resetHistory();
        audio.reset();
        show(screen);
    }
    void launchTier(int level,bool preview=false) {
        game.load(level);
        if(level&&!preview) {
            ui.resumeLevel=level;
            progress.write(ui);
        }
        start(preview?Demo:Play);
    }
    void endDemo() {
        show(game.s.level?Levels:Title);
        if(game.s.level)ui.selected=game.s.level-1;
    }
    void finishTier() {
        int level=game.s.level;
        auto& best=ui.best.at(level-1);
        if(!best||game.s.tick<best)best=game.s.tick;
        ui.resumeLevel=level%6+1;
        progress.write(ui);
        show(Won);
    }
    void controls() {
        auto& key=input.pressed;
        if(key['T'])ui.timer=!ui.timer;
        if(key['M'])ui.muted=!ui.muted;
        if(key['H'])ui.hidden=!ui.hidden;
        if(key[VK_F1])ui.hints=!ui.hints;
        if(key[VK_F3])ui.telemetry=!ui.telemetry;
        if(key[VK_F4]) {ui.uncapped=!ui.uncapped;ui.telemetry=true;}
        if(key[VK_OEM_MINUS]||key[VK_OEM_PLUS]) {
            ui.sensitivity=std::clamp(ui.sensitivity+(key[VK_OEM_PLUS]?.0002f:-.0002f),.0004f,.006f);
            ui.telemetry=true;
        }
        auto screen=ui.screen;
        bool lostFocus=input.lostFocus;
        input.lostFocus=false;
        if((!input.focused||lostFocus)&&(screen==Play||screen==Demo)) {
            if(screen==Play)show(Pause);else endDemo();
            return;
        }
        if(!input.focused)return;
        if(key[VK_F2]&&(screen==Play||screen==Title||screen==Pause||screen==Graphics)) {
            if(screen==Graphics)show(parent);
            else { parent=screen==Play?Pause:screen;show(Graphics); }
            return;
        }
        if(key[VK_ESCAPE]) {
            if(screen==Play)show(Pause);
            else if(screen==Pause)show(Play);
            else if(screen==Guide||screen==Graphics)show(parent);
            else if(screen==Demo)endDemo();
            else if(screen==Title)input.quit=true;
            else show(Title);
            return;
        }
        if(screen==Demo)return;
        if(screen==Play) {
            if(key['R']||key[VK_BACK]) {start(Play,key[VK_BACK]);return;}
            pending.yaw+=input.dx*ui.sensitivity;
            pending.pitch=std::clamp(pending.pitch-input.dy*ui.sensitivity,-1.54f,1.54f);
            pending.move=float(input.held['W']-input.held['S']);
            pending.side=float(input.held['D']-input.held['A']);
            pending.brake=input.held[VK_SHIFT];pending.inject=input.held['E'];
            pending.jump|=key[VK_SPACE];pending.fire|=key[VK_LBUTTON];
            pending.grab|=key[VK_RBUTTON];pending.vent|=key['Q'];
            return;
        }
        int rows=screen==Guide?1:screen==Won?3:screen==Graphics?4:screen==Levels?7:screen==Title?6:5;
        int hover=hud.hover(float(input.x),float(input.y),screen);
        if(input.moved&&hover>=0)ui.selected=hover;
        if(key[VK_UP]||key['W'])ui.selected=(ui.selected+rows-1)%rows;
        if(key[VK_DOWN]||key['S'])ui.selected=(ui.selected+1)%rows;
        if(screen==Levels&&key['D']&&ui.selected<6){launchTier(ui.selected+1,true);return;}
        if(key[VK_LBUTTON]&&hover>=0)ui.selected=hover;
        else if(!key[VK_RETURN]&&!key[VK_SPACE]&&
                !(screen==Graphics&&ui.selected<3&&(key[VK_LEFT]||key[VK_RIGHT])))return;
        if(screen==Graphics) {
            if(ui.selected==3){show(parent);return;}
            auto& v=gpu.stats.video;
            auto desired=v.active;
            auto cycle=[&](int i,int n){return (i+(key[VK_LEFT]?n-1:1))%n;};
            if(ui.selected==0&&v.dlssAvailable)desired.upscale=Upscale(cycle(int(desired.upscale),3));
            if(ui.selected==1&&v.reflexAvailable) {
                int min=desired.multiplier>1?1:0;
                desired.reflex=Reflex(min+cycle(int(desired.reflex)-min,3-min));
            }
            if(ui.selected==2&&v.maxMultiplier>1)desired.multiplier=1+cycle(desired.multiplier-1,v.maxMultiplier);
            gpu.settings(desired);return;
        }
        if(screen==Guide)show(parent);
        else if(screen==Won) {
            if(ui.selected==0)launchTier(game.s.level%6+1);
            else if(ui.selected==1)launchTier(game.s.level);
            else show(Title);
        } else if(screen==Levels) {
            if(ui.selected==6)show(Title);
            else launchTier(ui.selected+1);
        } else if(ui.selected==1||ui.selected==3) {parent=screen;show(ui.selected==1?Guide:Graphics);}
        else if(screen==Title) {
            if(ui.selected==5)input.quit=true;
            else if(ui.selected==2){show(Levels);ui.selected=ui.resumeLevel-1;}
            else if(ui.selected==4)launchTier(0,true);
            else launchTier(ui.resumeLevel);
        } else if(screen==Pause) {
            if(ui.selected==2)start(Play);
            else show(ui.selected==0?Play:Title);
        }
    }
    void render(float elapsed,const std::string& capture={}) {
        if(automated)gpu.begin(false);
        bool play=ui.screen==Play||ui.screen==Demo;
        if(play) {
            accumulator+=elapsed;
            while(accumulator>=dt) {
                uint32_t previous=game.s.tick;
                game.step(ui.screen==Demo?(game.s.level?walkthrough(game):demo(game)):pending);
                pending.jump=pending.grab=pending.fire=pending.vent=false;
                accumulator-=dt;
                if(game.s.tick<previous) {
                    stage.reset(game.s);
                    gpu.resetHistory();
                    pending.yaw=game.s.player.yaw;
                    pending.pitch=game.s.player.pitch;
                    audio.reset();
                }
            }
            stage.animate(game,elapsed,float(width)/height);
        }
        audio.update(game,play,ui.muted||!input.focused);
        auto& overlay=hud.draw(game,ui,gpu.stats,stage.effects);
        gpu.draw(stage.frame,stage.world,stage.dynamic,stage.alpha,stage.hand,overlay,capture);
        game.events.clear();
        if(play&&game.s.won) {
            if(ui.screen==Play)finishTier();
            else if(!automated)endDemo();
        }
    }
    void run() {
        RAWINPUTDEVICE mouse{1,2,0,hwnd};
        if(!RegisterRawInputDevices(&mouse,1,sizeof(mouse)))throw std::runtime_error("Cannot register mouse input");
        timeBeginPeriod(1);
        auto previous=Clock::now();
        while(!input.quit) {
            gpu.begin(!ui.uncapped && (ui.screen==Play||ui.screen==Demo));
            MSG msg;
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                gpu.message(msg.message);
                if(msg.message==WM_QUIT)input.quit=true;
                TranslateMessage(&msg);DispatchMessageW(&msg);
            }
            controls();
            input.clear();
            if(input.quit)break;
            auto now=Clock::now();
            float elapsed=std::min(.10f,std::chrono::duration<float>(now-previous).count());
            previous=now;
            ui.fps=ui.fps*.94f+.06f/std::max(.0001f,elapsed);
            render(elapsed);
            if(!input.focused)Sleep(80);
            else if(ui.screen!=Play && ui.screen!=Demo)Sleep(13);
            else if(!ui.uncapped&&!gpu.stats.video.pacing) {
                // Wait before polling the next input sample, never after it.
                const auto deadline=now+std::chrono::microseconds(6944);
                auto remain=std::chrono::duration_cast<std::chrono::milliseconds>(deadline-Clock::now()).count();
                if(remain>1)Sleep(DWORD(remain-1));
                while(Clock::now()<deadline)SwitchToThread();
            }
        }
        input.lock(hwnd,false);
        timeEndPeriod(1);
    }
    void verifyControls() {
        // Drive this private window's input handlers. No system input injection,
        // cursor capture, foreground change or audible output during the check.
        ui.muted=true;
        auto require=[](bool pass,const char* msg) { if(!pass)throw std::runtime_error(msg); };
        auto press=[&](UINT vk) {
            procedure(hwnd,WM_KEYDOWN,vk,0);
            procedure(hwnd,WM_KEYUP,vk,0);
            controls();input.clear();
        };
        procedure(hwnd,WM_SETFOCUS,0,0);
        press(VK_DOWN);press(VK_RETURN);render(0);
        require(ui.screen==Guide,"Field manual selection failed");
        press(VK_ESCAPE);
        procedure(hwnd,WM_MOUSEMOVE,0,MAKELPARAM(width/6,height*55/100));
        procedure(hwnd,WM_LBUTTONDOWN,0,0);
        procedure(hwnd,WM_LBUTTONUP,0,0);
        controls();input.clear();
        require(ui.screen==Play&&game.s.level==1&&!pending.fire,"Start button leaked into combat");
        procedure(hwnd,WM_KEYDOWN,'W',0);
        while(game.s.tick<100) {controls();input.clear();render(dt);}
        procedure(hwnd,WM_KEYUP,'W',0);controls();input.clear();
        while(!game.catchTarget()&&game.s.tick<240)render(dt);
        procedure(hwnd,WM_RBUTTONDOWN,0,0);
        procedure(hwnd,WM_RBUTTONUP,0,0);
        controls();input.clear();
        render(dt*.5f);render(dt*.5f);
        require(game.s.bank.power()>3000,"Missed a buffered mouse catch");
        procedure(hwnd,WM_KILLFOCUS,0,0);
        procedure(hwnd,WM_SETFOCUS,0,0);
        controls();input.clear();
        require(ui.screen==Pause,"Focus loss failed to pause");
        press(VK_RETURN);
        require(ui.screen==Play,"Resume failed");
        procedure(hwnd,WM_KEYDOWN,'W',0);
        bool jumped=false,stepped=false;
        for(int t=0;t<360 && !game.s.checkpoint;t++) {
            if(!jumped&&game.s.player.pos.z>6) { press(VK_SPACE);jumped=true; }
            if(!stepped&&game.s.stepped) {press(VK_SPACE);stepped=true;}
            controls();input.clear();render(dt);
        }
        procedure(hwnd,WM_KEYUP,'W',0);
        require(jumped&&stepped&&game.s.checkpoint==1,"Keyboard shrapnel stepping failed");
        press(VK_BACK);render(dt);
        require(game.s.checkpoint==1&&game.s.player.pos.z>=16,"Checkpoint retry failed");
        gpu.wait();
        const auto startTime=Clock::now();
        press('R');render(dt);gpu.wait();
        auto ms=std::chrono::duration<double,std::milli>(Clock::now()-startTime).count();
        require(game.s.tick==1&&game.s.checkpoint==0&&game.s.bank.power()==0,"Full restart failed");
        press(VK_ESCAPE);press(VK_UP);press(VK_RETURN);
        require(ui.screen==Title,"Return to menu failed");
        press(VK_DOWN);press(VK_DOWN);press(VK_RETURN);press(VK_DOWN);
        require(ui.screen==Levels&&ui.selected==1,"Tier selection failed");
        press('D');render(dt);
        require(ui.screen==Demo&&game.s.level==2,"Walkthrough selection failed");
        press(VK_ESCAPE);press(VK_RETURN);
        require(ui.screen==Play&&game.s.level==2&&game.s.tick==0,"Direct tier start failed");
        Interface records=ui;
        records.best={843,1074,1985,4147,2461,3133};
        std::stringstream profile;
        Progress::encode(profile,records);
        Interface restored;
        Progress::decode(profile,restored);
        require(restored.resumeLevel==2&&restored.best==records.best,"Campaign progress failed to round-trip");
        for(auto bad:{"K-RANGE-04 5 1 2","K-RANGE-04 7 0 0 0 0 0 0","OLD 1 0 0 0 0 0 0"}) {
            std::istringstream malformed(bad);
            Progress::decode(malformed,restored);
            require(restored.resumeLevel==2&&restored.best==records.best,"Accepted an invalid campaign profile");
        }
        std::ofstream("controls.txt")<<"Menu, mouse catch, pause, recovery, stepping, retry, tier selection and records passed.\n"
            <<"Restart input to GPU fence (ms) "<<ms<<"\n";
        require(ms<150,"Restart took 150 ms or more");
    }
    void verifyGraphics(bool requireSdk) {
        ui.muted=true;
        auto& v=gpu.stats.video;
        std::ofstream out("graphics.txt");
        auto require=[&](bool ok,const char* why) {
            if(!ok) {
                out<<why<<"  "<<v.message<<std::endl;
                throw std::runtime_error(std::string(why)+"  "+v.message);
            }
        };
        auto press=[&](UINT vk) {
            gpu.begin(false);
            procedure(hwnd,WM_KEYDOWN,vk,0);
            procedure(hwnd,WM_KEYUP,vk,0);
            controls();input.clear();
            render(dt);
        };
        auto runFrames=[&](Upscale mode,int multiplier,Reflex reflex) {
            uint64_t evaluations=v.evaluations,resets=v.resets,fg=v.fgFrames;
            uint64_t sleeps=v.sleeps,markers=v.markers,cameras=v.cameras;
            start(Demo);
            for(int i=0;i<32;++i)render(dt);
            gpu.wait();
            require(v.active==VideoSettings{mode,reflex,multiplier},"Requested settings did not survive gameplay");
            require(v.evaluations-evaluations==(mode==Upscale::Native?0:32),"Incorrect DLSS evaluation count");
            if(mode!=Upscale::Native)require(v.resets-resets==1,"Invalid history reset count");
            if(v.reflexAvailable)require(v.sleeps-sleeps==32&&v.markers-markers>=192&&v.cameras-cameras==32,
                "Incomplete Reflex frame markers or camera submissions");
            require(v.fgFrames-fg==(multiplier>1?32:0)&&!v.lastFgStatus,"Frame Generation status failed");
            out<<"OK    "<<v.renderWidth<<" x "<<v.renderHeight<<"    DLSS evaluations "<<v.evaluations-evaluations
               <<"    Reflex "<<int(reflex)<<"    FG "<<multiplier<<"x"<<std::endl;
            press(VK_ESCAPE);press(VK_F2);
            require(ui.screen==Graphics,"Could not reopen graphics menu");
        };
        procedure(hwnd,WM_SETFOCUS,0,0);
        require(!requireSdk||(v.dlssAvailable&&v.reflexAvailable),"DLSS and Reflex are required by this test");
        const auto initial=v.active;
        const int maxMultiplier=v.maxMultiplier;
        runFrames(Upscale::Native,1,initial.reflex);
        press(VK_RIGHT);
        const auto sr=v.dlssAvailable?Upscale::Quality:Upscale::Native;
        press(VK_DOWN);press(VK_RIGHT);
        runFrames(sr,1,v.reflexAvailable?Reflex::Boost:Reflex::Off);
        press(VK_RIGHT);
        const auto balanced=v.dlssAvailable?Upscale::Balanced:Upscale::Native;
        press(VK_DOWN);press(VK_RIGHT);
        runFrames(balanced,1,Reflex::Off);
        if(maxMultiplier>1) {
            for(int i=2;i<=maxMultiplier;++i) {
                press(VK_DOWN);press(VK_DOWN);press(VK_RIGHT);
                runFrames(balanced,i,Reflex::On);
            }
            press(VK_DOWN);press(VK_DOWN);press(VK_RIGHT);
            require(v.active.multiplier==1,"Could not disable Frame Generation");
            press(VK_UP);press(VK_UP);
        }
        press(VK_RIGHT);
        runFrames(Upscale::Native,1,maxMultiplier>1?Reflex::On:Reflex::Off);
        require(v.maxMultiplier==maxMultiplier,"Frame Generation support changed during swap-chain recreation");
        out<<"Graphics menu, runtime mode changes and gameplay passed. Hidden window, no generated frame count test.\n";
        require(bool(out),"Cannot write graphics.txt");
    }
    void verifyCampaign(bool capture,bool record,VideoSettings requested) {
        ui.muted=true;
        std::ofstream out(record?"recording.txt":capture?"campaign-captures.txt":"campaign.txt");
        auto& v=gpu.stats.video;
        out<<gpu.stats.adapter<<"    "<<width<<" x "<<height<<"    "<<(capture||record?"Capture":"Unpaced replay")<<"\n";
        out<<"tier,frames,seconds,render_fps,gpu_p99_ms,wall_p99_ms,peak_local_mib,kills,breaches,checkpoints\n";
        procedure(hwnd,WM_SETFOCUS,0,0);
        auto enter=[&] {
            procedure(hwnd,WM_KEYDOWN,VK_RETURN,0);
            procedure(hwnd,WM_KEYUP,VK_RETURN,0);
            controls();input.clear();
        };
        if(capture) {
            render(0,"range-title.bmp");show(Levels);ui.selected=3;
            render(0,"range-select.bmp");show(Title);
        }
        bool meets=true;
        constexpr int moments[6][6]={
            {1,176,248,303,410,690},{1,160,262,440,735,892},
            {1,267,476,964,1428,1632},{1,206,282,447,915,3960},
            {1,371,667,973,1710,1960},{1,499,705,1030,2860,3160}};
        for(int level=1;level<=6;level++) {
            enter();
            if(ui.screen!=Play||game.s.level!=level)throw std::runtime_error("Tier progression failed");
            auto& timings=gpu.stats.timings;
            timings.assign(16000,{});
            std::vector<double> wall,deviceTimes;
            auto started=Clock::now(),last=started;
            auto before=v.evaluations;
            for(int i=1;i<=int(timings.size())&&!game.s.won;++i) {
                if(game.s.dead)throw std::runtime_error("Campaign route failed on tier "+std::to_string(level));
                pending=walkthrough(game);
                std::string file;
                if(capture)for(int moment:moments[level-1])if(i==moment)
                    file="tier-"+std::to_string(level)+"-"+std::to_string(i)+".bmp";
                // Emit the first frame of each group, including the final
                // partial group. The optional WAV export pads the same way.
                if(record&&i%4==1)file="-";
                stage.frame.sample=i;
                render(dt,file);
                auto now=Clock::now();
                wall.push_back(std::chrono::duration<double,std::milli>(now-last).count());
                last=now;
            }
            gpu.wait();
            const double seconds=std::chrono::duration<double>(Clock::now()-started).count();
            stage.frame.sample=0;
            if(ui.screen!=Won||!game.s.won||!ui.best[level-1]||ui.resumeLevel!=level%6+1)
                throw std::runtime_error("Tier failed to register a clear");
            if(v.active.upscale!=requested.upscale||(requested.upscale!=Upscale::Native&&v.evaluations-before!=wall.size()))
                throw std::runtime_error("Campaign lost the selected reconstruction mode");
            for(size_t i=0;i<wall.size();++i) {
                double ms=std::accumulate(timings[i].begin(),timings[i].end(),0.);
                if(!(ms>0))throw std::runtime_error("Missing campaign timing");
                deviceTimes.push_back(ms);
            }
            auto p99=[](auto& values){std::sort(values.begin(),values.end());return values[size_t(.99*(values.size()-1))];};
            double gpuTime=p99(deviceTimes),wallTime=p99(wall),fps=wall.size()/seconds;
            out<<level<<','<<wall.size()<<','<<seconds<<','<<fps<<','<<gpuTime<<','<<wallTime<<','<<gpu.stats.peakMiB
               <<','<<game.s.kills<<','<<game.s.breaches<<','<<game.s.checkpoint<<std::endl;
            meets=meets&&fps>=120&&gpuTime<=9.5&&wallTime<=9.5&&gpu.stats.peakMiB<=11200000000./1048576.;
            render(0,capture?"tier-"+std::to_string(level)+"-clear.bmp":"");
        }
        out<<"All six tiers passed. Budget "<<(capture||record?"untimed":meets?"PASS":"FAIL")<<"\n";
        if(!out)throw std::runtime_error("Cannot write campaign report");
        if(!capture&&!record&&!meets)throw std::runtime_error("Campaign render budget exceeded");
    }
    void verify(bool capture,double bootMs,VideoSettings requested,bool visible,bool requireReflex) {
        ui.muted=true;
        const auto reference=fractureSites();
        if(!gpu.stats.synced||memcmp(reference.data(),game.fragments.data(),sizeof(reference)))
            throw std::runtime_error("GPU sites do not match the fixed-step CPU replay reference");
        if(capture) {
            for(auto screen:{Title,Guide,Pause,Graphics}) {
                show(screen);
                render(0,"screen-"+std::to_string(int(screen))+".bmp");
            }
        }
        start(Demo);
        std::vector<double> gpuTimes,frameTimes;
        auto& passTimes=gpu.stats.timings;
        passTimes.resize(4800);
        frameTimes.reserve(passTimes.size());
        int fractures=0;
        auto start=Clock::now(),last=start;
        for(int tick=1;tick<=4800&&!game.s.won;tick++) {
            if(visible) {
                gpu.begin(false);
                MSG msg;
                while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                    gpu.message(msg.message);
                    TranslateMessage(&msg);DispatchMessageW(&msg);
                    if(msg.message==WM_QUIT||input.quit||input.pressed[VK_ESCAPE])
                        throw std::runtime_error("Benchmark cancelled");
                }
            }
            bool save=capture&&(tick==1||tick==143||tick==175||tick==248||tick==285||tick==425||
                tick==576||tick==655||tick==1000||tick==1250||tick==1450||tick==1610);
            stage.frame.sample=tick;
            render(dt,save?"tick-"+std::to_string(tick)+".bmp":"");
            auto now=Clock::now();
            frameTimes.push_back(std::chrono::duration<double,std::milli>(now-last).count());
            last=now;fractures=stage.count;
        }
        gpu.wait();
        double total=std::chrono::duration<double>(Clock::now()-start).count();
        stage.frame.sample=0;
        for(size_t i=0;i<frameTimes.size();++i) {
            double elapsed=std::accumulate(passTimes[i].begin(),passTimes[i].end(),0.);
            if(!(elapsed>0))throw std::runtime_error("Missing GPU timing for tick "+std::to_string(i+1));
            gpuTimes.push_back(elapsed);
        }
        if(!game.s.won||fractures<1)throw std::runtime_error("Replay did not breach the pillar and complete the arena");
        if(capture) {
            show(Won);
            render(0,"screen-5.bmp");
        }
        if(!capture) {
            std::ofstream samples("frames.csv");
            samples<<"tick,gpu_ms,wall_ms,visibility_ms,shading_ms,reconstruction_ms,post_ui_ms\n";
            for(size_t i=0;i<gpuTimes.size();i++) {
                samples<<i+1<<','<<gpuTimes[i]<<','<<frameTimes[i];
                for(auto ms:passTimes[i])samples<<','<<ms;
                samples<<'\n';
            }
            if(!samples)throw std::runtime_error("Cannot write frame timings beside the executable");
        }
        auto p99=[](std::vector<double>& t) { std::sort(t.begin(),t.end());return t[size_t(.99*(t.size()-1))]; };
        double p99gpu=p99(gpuTimes),p99wall=p99(frameTimes);
        bool meets=p99gpu<=9.5&&p99wall<=9.5&&gpu.stats.peakMiB>0&&gpu.stats.peakMiB<=11200000000./1048576.
                   &&gpu.stats.asyncDispatches>0&&gpu.stats.volumeUpdates>=game.s.tick
                   &&game.s.tick/total>=120 && bootMs<12000;
        auto& v=gpu.stats.video;
        std::vector<double> latency(v.latencyMs.begin(),v.latencyMs.begin()+std::min<size_t>(v.latencyCount,v.latencyMs.size()));
        double p99latency=latency.empty()?0:p99(latency);
        auto mode=v.active.upscale;
        bool srMatch=requested.upscale==mode && (mode==Upscale::Native||(v.warmups==1&&v.evaluations-v.warmups==game.s.tick));
        bool fgMatch=requested.multiplier==v.active.multiplier && (requested.multiplier==1||
                     (v.fgFrames==game.s.tick&&v.presentations>=.95*requested.multiplier*v.fgFrames&&v.lastFgStatus==0));
        bool reflexMatch=v.reflexAvailable?(v.active.reflex==requested.reflex&&v.sleeps>=game.s.tick&&v.markers>=game.s.tick*6)
                                          :!requireReflex;
        if(requested.multiplier>1)meets=meets&&v.presentations/total>=240;
        std::ofstream out(capture?"capture.txt":"benchmark.txt");
        out<<std::fixed<<std::setprecision(3)
            <<"Impulse Bank  /  "<<gpu.stats.adapter<<"  /  "<<width<<" x "<<height<<"\n"
            <<"Render source          "<<v.renderWidth<<" x "<<v.renderHeight<<"\n"
            <<"Super resolution       "<<(mode==Upscale::Native?"Native":mode==Upscale::Quality?"DLSS Quality K":"DLSS Balanced K")<<"\n"
            <<"DLSS gameplay frames   "<<v.evaluations-v.warmups<<" (warmups "<<v.warmups<<", total resets "<<v.resets<<")\n"
            <<"NVIDIA Reflex          "<<(!v.reflexAvailable?"Unavailable":v.active.reflex==Reflex::Boost?"On + Boost":v.active.reflex==Reflex::On?"On":"Off")<<"\n"
            <<"Reflex sleeps/markers  "<<v.sleeps<<" / "<<v.markers<<"\n"
            <<"Camera submissions     "<<v.cameras<<"\n"
            <<"Sim to GPU end (ms)    "<<(latency.empty()?"Unavailable":"median "+std::to_string(latency[latency.size()/2])+
                ", p99 "+std::to_string(p99latency)+", n="+std::to_string(latency.size()))<<"\n"
            <<"Frame generation       "<<v.active.multiplier<<"x (max "<<v.maxMultiplier<<"x, status "<<v.lastFgStatus<<")\n"
            <<"FG presents / renders  "<<v.presentations<<" / "<<v.fgFrames<<"\n"
            <<"FG presents per second "<<v.presentations/total<<"\n"
            <<"SDK status             "<<(v.message.empty()?"OK":v.message)<<"\n"
            <<"Requested mode check   "<<(srMatch&&fgMatch&&reflexMatch?"PASS":"FAIL")<<"\n"
            <<"DXR inline diffuse bounce + glossy reflections, 120 Hz fixed-step replay\n"
            <<"Startup to ready (ms)   "<<bootMs<<"\n"
            <<"PSO hits/misses/saved  "<<gpu.stats.psoHits<<" / "<<gpu.stats.psoMisses<<" / "<<gpu.stats.psoSaves<<"\n"
            <<"Frames                 "<<game.s.tick<<"\n"
            <<"Pillar fractures       "<<fractures<<"\n"
            <<"Async shard dispatches "<<gpu.stats.asyncDispatches<<"\n"
            <<"Velocity grid updates  "<<gpu.stats.volumeUpdates<<"\n"
            <<"Shard renderer         "<<(gpu.stats.meshShaders?"Mesh shader":"Instanced")<<"\n"
            <<"Heavy site readback    "<<(gpu.stats.synced?"512 matched":"CPU fallback")<<"\n"
            <<"Time to render (s)     "<<total<<"\n"
            <<"Throughput (frames/s)  "<<game.s.tick/total<<"\n"
            <<"GPU p99 (ms)           "<<p99gpu<<"\n"
            <<"Wall p99 (ms)          "<<p99wall<<"\n"
            <<"Peak local MiB sampled "<<gpu.stats.peakMiB<<"\n"
            <<"Render budget check    "<<(capture?"not timed":(meets?"PASS":"FAIL"))<<"\n"
            <<(visible?"Visible":"Hidden")<<" swap chain, one frame per physics tick, audio output muted.\n"
            <<"No monitor scanout, input latency or human listening measurement.\n";
        if(!out)throw std::runtime_error("Cannot write benchmark report beside the executable");
        if(!srMatch||!fgMatch||!reflexMatch)throw std::runtime_error("Requested graphics path was not active. See report");
        if(!capture&&!meets)throw std::runtime_error("Render budget exceeded. See benchmark.txt");
    }
};
int launch(HINSTANCE instance,const std::string& args) {
    auto t=Clock::now();
    bool capture=args.find("--capture")!=std::string::npos;
    bool record=args.find("--record-campaign")!=std::string::npos;
    bool campaign=record||args.find("--capture-campaign")!=std::string::npos||args.find("--check-campaign")!=std::string::npos;
    bool checkControls=args.find("--check-controls")!=std::string::npos;
    bool checkGraphics=args.find("--check-graphics")!=std::string::npos;
    bool prewarm=args.find("--prewarm")!=std::string::npos;
    bool automated=campaign||capture||checkControls||checkGraphics||prewarm||args.find("--benchmark")!=std::string::npos;
    bool visible=automated&&!checkControls&&!checkGraphics&&!prewarm&&args.find("--visible")!=std::string::npos;
    bool windowed=args.find("--windowed")!=std::string::npos;
    bool fourK=args.find("--4k")!=std::string::npos;
    VideoSettings video;
    if(args.find("--dlss-quality")!=std::string::npos)video.upscale=Upscale::Quality;
    if(args.find("--dlss-balanced")!=std::string::npos)video.upscale=Upscale::Balanced;
    if(args.find("--reflex-off")!=std::string::npos)video.reflex=Reflex::Off;
    if(args.find("--reflex-boost")!=std::string::npos)video.reflex=Reflex::Boost;
    if(args.find("--fg-2x")!=std::string::npos)video.multiplier=2;
    if(args.find("--fg-3x")!=std::string::npos)video.multiplier=3;
    if(video.multiplier>1&&video.reflex==Reflex::Off)video.reflex=Reflex::On;
    SetProcessDPIAware();
    wchar_t exe[32768];
    GetModuleFileNameW(nullptr,exe,32768);
    fs::current_path(fs::path(exe).parent_path());
    WNDCLASSW cls{};
    cls.hInstance=instance;cls.lpfnWndProc=procedure;cls.lpszClassName=L"ImpulseBank";
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    cls.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassW(&cls);
    DWORD style=windowed?WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX:WS_POPUP;
    int w=automated?(capture||record?1600:2560):windowed?1280:GetSystemMetrics(SM_CXSCREEN);
    int h=automated?(capture||record?900:1440):windowed?720:GetSystemMetrics(SM_CYSCREEN);
    if(fourK&&automated){ w=3840;h=2160; }
    RECT bounds{0,0,w,h}; AdjustWindowRect(&bounds,style,FALSE);
    auto hwnd=CreateWindowW(cls.lpszClassName,L"Impulse Bank",style,windowed?CW_USEDEFAULT:0,0,
        bounds.right-bounds.left,bounds.bottom-bounds.top,nullptr,nullptr,instance,nullptr);
    if(!hwnd)throw std::runtime_error("Could not create game window");
    if(!automated||visible) {
        ShowWindow(hwnd,SW_SHOW);UpdateWindow(hwnd);
        loading(hwnd,5);
    }
    {
        auto client=std::make_unique<Client>(hwnd,w,h,automated,video);
        const double bootMs=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
        if(prewarm) {
            const auto& stats=client->gpu.stats;
            std::ofstream report("prewarm.txt");
            report<<stats.adapter<<"\nPSO hits / misses / saved  "<<stats.psoHits<<" / "<<stats.psoMisses
                  <<" / "<<stats.psoSaves<<"\nStartup to ready (ms)      "<<bootMs<<"\n";
            if(!report||(!stats.psoHits&&!stats.psoSaves)||(stats.psoMisses&&!stats.psoSaves))
                throw std::runtime_error("Incomplete pipeline cache. Check write permissions and driver support.");
        }
        else if(campaign)client->verifyCampaign(capture,record,video);
        else if(checkGraphics)client->verifyGraphics(args.find("--require-streamline")!=std::string::npos);
        else if(checkControls)client->verifyControls();
        else if(automated)client->verify(capture,bootMs,
            video,visible,args.find("--reflex-")!=std::string::npos);
        else client->run();
    }
    DestroyWindow(hwnd);
    return 0;
}
} // namespace ib

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR args,int) {
    HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    int code=1;
    try {
        code=ib::launch(instance,args);
    } catch(const std::exception& e) {
        ib::input.lock(nullptr,false);
        std::ofstream("error.log")<<e.what()<<'\n';
        if(!strstr(args,"--capture")&&!strstr(args,"--benchmark")&&!strstr(args,"--check-")&&!strstr(args,"--prewarm")&&!strstr(args,"--record-campaign"))
            MessageBoxA(nullptr,e.what(),"Impulse Bank",MB_ICONERROR);
    }
    if(SUCCEEDED(hr))CoUninitialize();
    return code;
}
