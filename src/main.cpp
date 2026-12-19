#include "audio.hpp"
#include "demo.hpp"
#include "hud.hpp"
#include <objbase.h>
#include <timeapi.h>
#include <windowsx.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <iomanip>
#include <stdexcept>

namespace ib {
using Clock=std::chrono::steady_clock;
using enum Screen;
namespace fs=std::filesystem;
struct Controls {
    bool quit{},focused{},locked{},moved{};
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
        locked=enable;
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
            input.focused=false;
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
                input.dx+=mouse.data.mouse.lLastX;input.dy+=mouse.data.mouse.lLastY;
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
    Stage() { buildArena(world); }
    void reset(const State& state) {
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
        frame.time=s.time;frame.flash=0;frame.kick=kick/14;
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
        buildFrame(dynamic,alpha,hand,game,frame.view,effects);
    }
};
struct Client {
    Game game;
    Stage stage;
    Interface ui;
    Screen parent=Title;
    Input pending;
    HWND hwnd;
    Hud hud;
    Renderer gpu;
    Audio audio;
    int width,height;
    bool automated;
    double accumulator{};
    Client(HWND window,int w,int h,bool automated):
        hwnd(window),hud(w,h),gpu(hwnd,w,h,hud.atlas),width(w),height(h),automated(automated) {
        hud.atlas.rgba.clear();hud.atlas.rgba.shrink_to_fit();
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
        audio.reset();
        show(screen);
    }
    void controls() {
        auto& key=input.pressed;
        if(key['T'])ui.timer=!ui.timer;
        if(key['M'])ui.muted=!ui.muted;
        if(key['H'])ui.hidden=!ui.hidden;
        if(key[VK_F1])ui.hints=!ui.hints;
        if(key[VK_F3])ui.telemetry=!ui.telemetry;
        if(key[VK_OEM_MINUS]||key[VK_OEM_PLUS]) {
            ui.sensitivity=std::clamp(ui.sensitivity+(key[VK_OEM_PLUS]?.0002f:-.0002f),.0004f,.006f);
            ui.telemetry=true;
        }
        auto screen=ui.screen;
        if(!input.focused&&(screen==Play||screen==Demo)) {show(screen==Play?Pause:Title);return;}
        if(key[VK_ESCAPE]) {
            if(screen==Play)show(Pause);
            else if(screen==Pause)show(Play);
            else if(screen==Guide)show(parent);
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
        int rows=screen==Guide?1:screen==Won?2:4;
        int hover=hud.hover(float(input.x),float(input.y),screen);
        if(input.moved&&hover>=0)ui.selected=hover;
        if(key[VK_UP]||key['W'])ui.selected=(ui.selected+rows-1)%rows;
        if(key[VK_DOWN]||key['S'])ui.selected=(ui.selected+1)%rows;
        if(key[VK_LBUTTON]&&hover>=0)ui.selected=hover;
        else if(!key[VK_RETURN]&&!key[VK_SPACE])return;
        if(screen==Guide)show(parent);
        else if(screen==Won) {
            if(ui.selected==0)start(Play);else show(Title);
        } else if(ui.selected==1) {parent=screen;show(Guide);}
        else if(screen==Title) {
            if(ui.selected==3)input.quit=true;
            else start(ui.selected==0?Play:Demo);
        } else if(screen==Pause) {
            if(ui.selected==2)start(Play);
            else show(ui.selected==0?Play:Title);
        }
    }
    void render(float elapsed,const std::string& capture={}) {
        bool play=ui.screen==Play||ui.screen==Demo;
        if(play) {
            accumulator+=elapsed;
            while(accumulator>=dt) {
                uint32_t previous=game.s.tick;
                game.step(ui.screen==Demo?demo(game):pending);
                pending.jump=pending.grab=pending.fire=pending.vent=false;
                accumulator-=dt;
                if(game.s.tick<previous) {
                    stage.reset(game.s);
                    pending.yaw=game.s.player.yaw;
                    pending.pitch=game.s.player.pitch;
                    audio.reset();
                }
            }
            stage.animate(game,elapsed,float(width)/height);
        }
        audio.update(game,play,ui.muted);
        auto& overlay=hud.draw(game,ui,gpu.stats,stage.effects);
        gpu.draw(stage.frame,stage.world,stage.dynamic,stage.alpha,stage.hand,overlay,capture);
        game.events.clear();
        if(play&&game.s.won&&!automated)show(Won);
    }
    void run() {
        RAWINPUTDEVICE mouse{1,2,0,hwnd};
        if(!RegisterRawInputDevices(&mouse,1,sizeof(mouse)))throw std::runtime_error("Cannot register mouse input");
        ShowWindow(hwnd,SW_SHOW);
        SetForegroundWindow(hwnd);
        timeBeginPeriod(1);
        auto previous=Clock::now();
        while(!input.quit) {
            MSG msg;
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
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
        }
        input.lock(hwnd,false);
        timeEndPeriod(1);
    }
    void verify(bool capture,double bootMs) {
        ui.muted=true;
        if(capture) {
            for(auto screen:{Title,Guide,Pause}) {
                show(screen);
                render(0,"screen-"+std::to_string(int(screen))+".bmp");
            }
        }
        start(Demo);
        std::vector<double> gpuTimes,frameTimes;
        int fractures=0;
        auto start=Clock::now(),last=start;
        for(int tick=1;tick<=4800&&!game.s.won;tick++) {
            bool save=capture&&(tick==1||tick==143||tick==175||tick==248||tick==285||tick==425||
                tick==576||tick==655||tick==1000||tick==1250||tick==1450||tick==1610);
            render(dt,save?"tick-"+std::to_string(tick)+".bmp":"");
            auto now=Clock::now();
            if(tick>2) {
                gpuTimes.push_back(gpu.stats.gpuMs);
                frameTimes.push_back(std::chrono::duration<double,std::milli>(now-last).count());
            }
            last=now;fractures=stage.count;
        }
        gpu.wait();
        double total=std::chrono::duration<double>(Clock::now()-start).count();
        if(!game.s.won||fractures<1)throw std::runtime_error("Replay did not breach the pillar and complete the arena");
        if(capture) {
            show(Won);
            render(0,"screen-5.bmp");
        }
        if(!capture) {
            std::ofstream samples("frames.csv");
            samples<<"gpu_ms,wall_ms\n";
            for(size_t i=0;i<gpuTimes.size();i++)samples<<gpuTimes[i]<<','<<frameTimes[i]<<'\n';
        }
        auto p99=[](std::vector<double>& t) { std::sort(t.begin(),t.end());return t[size_t(.99*(t.size()-1))]; };
        std::ofstream out(capture?"capture.txt":"benchmark.txt");
        out<<std::fixed<<std::setprecision(3)
            <<"Impulse Bank  /  "<<gpu.stats.adapter<<"  /  "<<width<<" x "<<height<<" native\n"
            <<"DXR inline diffuse bounce + glossy reflections, 120 Hz fixed-step replay\n"
            <<"Startup to ready (ms)   "<<bootMs<<"\n"
            <<"Frames                 "<<game.s.tick<<"\n"
            <<"Pillar fractures       "<<fractures<<"\n"
            <<"Time to render (s)     "<<total<<"\n"
            <<"Throughput (frames/s)  "<<game.s.tick/total<<"\n"
            <<"GPU p99 (ms)           "<<p99(gpuTimes)<<"\n"
            <<"Wall p99 (ms)          "<<p99(frameTimes)<<"\n"
            <<"Peak local MiB sampled "<<gpu.stats.peakMiB<<"\n"
            <<"Hidden swap chain, one frame per physics tick, audio output muted.\n"
            <<"No monitor scanout, input latency or human listening measurement.\n";
    }
};
int launch(HINSTANCE instance,const std::string& args) {
    auto t=Clock::now();
    bool capture=args.find("--capture")!=std::string::npos;
    bool automated=capture||args.find("--benchmark")!=std::string::npos;
    bool windowed=args.find("--windowed")!=std::string::npos;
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
    int w=automated?(capture?1600:2560):windowed?1280:GetSystemMetrics(SM_CXSCREEN);
    int h=automated?(capture?900:1440):windowed?720:GetSystemMetrics(SM_CYSCREEN);
    RECT bounds{0,0,w,h}; AdjustWindowRect(&bounds,style,FALSE);
    auto hwnd=CreateWindowW(cls.lpszClassName,L"Impulse Bank",style,windowed?CW_USEDEFAULT:0,0,
        bounds.right-bounds.left,bounds.bottom-bounds.top,nullptr,nullptr,instance,nullptr);
    if(!hwnd)throw std::runtime_error("Could not create game window");
    {
        auto client=std::make_unique<Client>(hwnd,w,h,automated);
        if(automated)client->verify(capture,std::chrono::duration<double,std::milli>(Clock::now()-t).count());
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
        if(!strstr(args,"--capture")&&!strstr(args,"--benchmark"))MessageBoxA(nullptr,e.what(),"Impulse Bank",MB_ICONERROR);
    }
    if(SUCCEEDED(hr))CoUninitialize();
    return code;
}
