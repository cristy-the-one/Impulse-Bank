#include "streamline.hpp"

#ifdef IB_STREAMLINE
#include <wrl/client.h>
#include <bcrypt.h>
#include <wintrust.h>
#include <softpub.h>
#include <sl.h>
#include <sl_dlss.h>
#include <sl_dlss_g.h>
#include <sl_reflex.h>
#include <filesystem>
#include <fstream>
#include <span>

namespace ib {
namespace {
using Microsoft::WRL::ComPtr;
using Marker=sl::PCLMarker;
using Flags=sl::PreferenceFlags;
constexpr auto ok=sl::Result::eOk;
namespace fs=std::filesystem;
constexpr sl::Feature features[]={sl::kFeatureReflex,sl::kFeaturePCL,sl::kFeatureDLSS,
#ifdef IB_STREAMLINE_MFG
    sl::kFeatureDLSS_G,
#endif
};

// The pinned SDK is an explicit build input. Before loading executable code,
// verify both its exact build-time digest and the OS Authenticode trust chain.
bool verified(const fs::path& path) {
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file || file.tellg()<=0 || file.tellg()>16*1024*1024)return false;
    std::vector<BYTE> bytes(size_t(file.tellg()));
    file.seekg(0);
    if(!file.read(reinterpret_cast<char*>(bytes.data()),bytes.size()))return false;
    BCRYPT_ALG_HANDLE alg{};
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
    BYTE digest[32]{};
    auto result=BCryptHash(alg,nullptr,0,bytes.data(),ULONG(bytes.size()),digest,32);
    BCryptCloseAlgorithmProvider(alg,0);
    if(result<0)return false;
    const char* hex="0123456789abcdef";
    std::string hash;
    for(BYTE b:digest){hash+=hex[b>>4];hash+=hex[b&15];}
    if(hash!=IB_SL_INTERPOSER_SHA256)return false;
    WINTRUST_FILE_INFO item{sizeof(item)};
    item.pcwszFilePath=path.c_str();
    WINTRUST_DATA data{sizeof(data)};
    data.dwUIChoice=WTD_UI_NONE;data.fdwRevocationChecks=WTD_REVOKE_NONE;
    data.dwUnionChoice=WTD_CHOICE_FILE;data.pFile=&item;
    data.dwProvFlags=WTD_CACHE_ONLY_URL_RETRIEVAL;
    data.dwStateAction=WTD_STATEACTION_VERIFY;
    GUID action=WINTRUST_ACTION_GENERIC_VERIFY_V2;
    LONG trust=WinVerifyTrust(nullptr,&action,&data);
    data.dwStateAction=WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr,&action,&data);
    return trust==ERROR_SUCCESS;
}

sl::float4x4 matrix(const temporal::Matrix& m) {
    sl::float4x4 out;
    for(int i=0;i<4;i++) out[i]={m.m[i][0],m.m[i][1],m.m[i][2],m.m[i][3]};
    return out;
}
sl::float3 xyz(Vec3 v){return {v.x,v.y,v.z};}
} // namespace

struct Streamline::Runtime {
    HMODULE library{};
    VideoStatus& status;
    bool initialized{},attached{},allocated{},generating{},frameOpen{},tagged{};
    unsigned index{},ping{},minDimension{};
    uint64_t latestReport{};
    int appliedMode=-1,appliedLimit=-1;
    sl::FrameToken* frame{};
    sl::ViewportHandle viewport{0};
    ComPtr<ID3D12Device> device;
    ComPtr<IDXGIFactory2> factory;
    std::wstring directory;
    const wchar_t* pluginPath{};
    SL_FUN_DECL(slInit);
    SL_FUN_DECL(slShutdown);
    SL_FUN_DECL(slSetD3DDevice);
    SL_FUN_DECL(slUpgradeInterface);
    SL_FUN_DECL(slIsFeatureSupported);
    SL_FUN_DECL(slSetFeatureLoaded);
    SL_FUN_DECL(slGetFeatureFunction);
    SL_FUN_DECL(slGetNewFrameToken);
    SL_FUN_DECL(slSetConstants);
    SL_FUN_DECL(slSetTagForFrame);
    SL_FUN_DECL(slEvaluateFeature);
    SL_FUN_DECL(slFreeResources);
    SL_FUN_DECL(slDLSSGetOptimalSettings);
    SL_FUN_DECL(slDLSSSetOptions);
    SL_FUN_DECL(slReflexGetState);
    SL_FUN_DECL(slReflexSetOptions);
    SL_FUN_DECL(slReflexSleep);
    SL_FUN_DECL(slReflexSetCameraData);
    SL_FUN_DECL(slPCLSetMarker);
    SL_FUN_DECL(slPCLGetState);
    SL_FUN_DECL(slPCLSetOptions);
    SL_FUN_DECL(slDLSSGGetState);
    SL_FUN_DECL(slDLSSGSetOptions);

    bool check(sl::Result r,const char* operation) {
        if(r==ok)return true;
        status.message=std::string(operation)+" (Streamline "+std::to_string(int(r))+")";
        return false;
    }
    template<class T> bool api(T*& entry,const char* name) {
        entry=reinterpret_cast<T*>(GetProcAddress(library,name));
        return entry!=nullptr;
    }
    template<class T> bool feature(sl::Feature id,T*& entry,const char* name) {
        void* p{};
        if(slGetFeatureFunction(id,name,p)!=ok || !p)return false;
        entry=reinterpret_cast<T*>(p);
        return true;
    }
    explicit Runtime(VideoStatus& s):status(s) {
        wchar_t exe[32768];
        GetModuleFileNameW(nullptr,exe,32768);
        directory=fs::path(exe).parent_path().wstring();
        pluginPath=directory.c_str();
        fs::path dll=fs::path(directory)/L"sl.interposer.dll";
        if(!verified(dll)) {status.message="Streamline runtime missing or untrusted";return;}
        library=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!library) {status.message="Cannot load Streamline";return;}
#define ENTRY(name) api(name,#name)
        if(!(ENTRY(slInit)&&ENTRY(slShutdown)&&ENTRY(slSetD3DDevice)&&ENTRY(slUpgradeInterface)&&
            ENTRY(slIsFeatureSupported)&&ENTRY(slSetFeatureLoaded)&&ENTRY(slGetFeatureFunction)&&ENTRY(slGetNewFrameToken)&&
            ENTRY(slSetConstants)&&ENTRY(slSetTagForFrame)&&ENTRY(slEvaluateFeature)&&ENTRY(slFreeResources))) {
            status.message="Incomplete Streamline runtime";return;
        }
#undef ENTRY
        sl::Preferences p{};
        p.flags=Flags::eDisableCLStateTracking|Flags::eUseManualHooking|Flags::eUseFrameBasedResourceTagging;
        p.pathsToPlugins=&pluginPath;p.numPathsToPlugins=1;
        p.featuresToLoad=features;p.numFeaturesToLoad=UINT(std::size(features));
        p.engine=sl::EngineType::eCustom;p.engineVersion="0.3.0";
        p.projectId="16023108-f2b3-40d7-900d-5f15dba79ce1";
        p.renderAPI=sl::RenderAPI::eD3D12;
        initialized=check(slInit(p,sl::kSDKVersion),"Streamline initialization");
    }
    ~Runtime() {
        if(initialized)slShutdown();
        factory.Reset();device.Reset();
        if(library)FreeLibrary(library);
    }
    template<class T> bool upgrade(T* native,ComPtr<T>& proxy) {
        void* p=native;
        if(!check(slUpgradeInterface(&p),"DXGI proxy")||p==native||!p)return false;
        proxy.Attach(static_cast<T*>(p));
        return true;
    }
    bool marker(Marker m) {
        if(!frame||!slPCLSetMarker)return false;
        bool sent=check(slPCLSetMarker(m,*frame),"Latency marker");
        status.markers+=sent;
        return sent;
    }
    void reflex(bool cap) {
        status.pacing=false;
        if(!status.reflexAvailable)return;
        int mode=int(status.active.reflex),limit=cap?6944:0;
        if(mode!=appliedMode||limit!=appliedLimit) {
            sl::ReflexOptions options{};
            options.mode=mode==2?sl::eLowLatencyWithBoost:mode==1?sl::eLowLatency:sl::eOff;
            options.frameLimitUs=limit;
            if(!check(slReflexSetOptions(options),"Reflex options")) {
                status.reflexAvailable=false;status.active.reflex=Reflex::Off;
                status.maxMultiplier=status.active.multiplier=1;return;
            }
            appliedMode=mode;appliedLimit=limit;
        }
        if(frame&&check(slReflexSleep(*frame),"Reflex sleep")) {
            ++status.sleeps;
            status.pacing=cap;
        }
    }
    void latency() {
        if(!status.reflexAvailable||index%20)return;
        sl::ReflexState info{};
        if(slReflexGetState(info)!=ok||!info.latencyReportAvailable)return;
        const auto previous=latestReport;
        for(const auto& report:info.frameReport) {
            if(report.frameID<=previous||!report.simStartTime||report.gpuRenderEndTime<=report.simStartTime)continue;
            const double ms=(report.gpuRenderEndTime-report.simStartTime)*.001;
            status.latencyMs[status.latencyCount++%status.latencyMs.size()]=ms;
            if(report.frameID>latestReport) {
                latestReport=report.frameID;
                status.pcLatencyMs=ms;
            }
        }
    }
};

Streamline::Streamline(VideoStatus& s):rt(std::make_unique<Runtime>(s)),status(s){}
Streamline::~Streamline()=default;
void Streamline::attach(ID3D12Device* d,IDXGIFactory2* f,LUID luid) {
    auto& r=*rt;
    if(!r.initialized||!r.check(r.slSetD3DDevice(d),"D3D12 device")||
       !r.upgrade(d,r.device)||!r.upgrade(f,r.factory))return;
    r.attached=true;
    sl::AdapterInfo a{};
    a.deviceLUID=reinterpret_cast<uint8_t*>(&luid);a.deviceLUIDSizeInBytes=sizeof(luid);
    auto available=[&](sl::Feature id){return r.slIsFeatureSupported(id,a)==ok;};
#define FN(id,name) r.feature(id,r.name,#name)
    if(available(sl::kFeaturePCL)&&FN(sl::kFeaturePCL,slPCLGetState)&&
        FN(sl::kFeaturePCL,slPCLSetOptions)&&FN(sl::kFeaturePCL,slPCLSetMarker)) {
        sl::PCLOptions options{};
        sl::PCLState state{};
        if(r.check(r.slPCLSetOptions(options),"PCL options")&&r.slPCLGetState(state)==ok)
            r.ping=state.statsWindowMessage;
    }
    if(available(sl::kFeatureReflex)&&r.slPCLSetMarker&&FN(sl::kFeatureReflex,slReflexGetState)&&
       FN(sl::kFeatureReflex,slReflexSleep)&&FN(sl::kFeatureReflex,slReflexSetOptions)) {
        sl::ReflexState state{};
        status.reflexAvailable=r.slReflexGetState(state)==ok&&state.lowLatencyAvailable;
        FN(sl::kFeatureReflex,slReflexSetCameraData);
    }
    status.dlssAvailable=available(sl::kFeatureDLSS)&&FN(sl::kFeatureDLSS,slDLSSGetOptimalSettings)&&
                         FN(sl::kFeatureDLSS,slDLSSSetOptions);
#ifdef IB_STREAMLINE_MFG
    if(status.reflexAvailable&&available(sl::kFeatureDLSS_G)&&FN(sl::kFeatureDLSS_G,slDLSSGGetState)&&
       FN(sl::kFeatureDLSS_G,slDLSSGSetOptions)) {
        sl::DLSSGState state{};
        if(r.slDLSSGGetState(r.viewport,state,nullptr)==ok) {
            status.maxMultiplier=1+int(std::min(state.numFramesToGenerateMax,2u));
            r.minDimension=state.minWidthOrHeight;
        }
    }
#endif
#undef FN
    if(!status.dlssAvailable&&!status.reflexAvailable)status.message="NVIDIA features unavailable on this adapter";
}
ID3D12Device* Streamline::queueDevice(ID3D12Device* native) const {return rt->attached?rt->device.Get():native;}
IDXGIFactory2* Streamline::swapFactory(IDXGIFactory2* native) const {return rt->attached?rt->factory.Get():native;}
void Streamline::generationPlugin(bool load) {
    if(status.maxMultiplier>1 &&
       !rt->check(rt->slSetFeatureLoaded(sl::kFeatureDLSS_G,load),"Frame Generation plugin")) {
        status.maxMultiplier=status.active.multiplier=1;
    }
}

void Streamline::begin(bool capped) {
    auto& r=*rt;
    if(!r.attached||r.frameOpen)return;
    r.frameOpen=true;
    ++r.index;
    r.frame=nullptr;
    if(!r.check(r.slGetNewFrameToken(r.frame,&r.index),"Frame token"))return;
    r.reflex(capped);
    r.marker(Marker::eSimulationStart);
}
void Streamline::message(UINT id) {
    if(rt->ping&&id==rt->ping)rt->marker(Marker::ePCLatencyPing);
    if(id==WM_LBUTTONDOWN)rt->marker(Marker::eTriggerFlash);
}
void Streamline::submitStart() {
    rt->marker(Marker::eSimulationEnd);
    rt->marker(Marker::eRenderSubmitStart);
}
void Streamline::presentStart() {
    rt->marker(Marker::eRenderSubmitEnd);
    rt->marker(Marker::ePresentStart);
}
void Streamline::presentEnd() {
    auto& r=*rt;
    r.marker(Marker::ePresentEnd);
    if(r.generating) {
        sl::DLSSGState state{};
        if(r.check(r.slDLSSGGetState(r.viewport,state,nullptr),"Frame Generation state")) {
            status.lastFgStatus=uint32_t(state.status);
            status.presentations+=state.numFramesActuallyPresented;
            ++status.fgFrames;
            if(state.status!=sl::DLSSGStatus::eOk) {
                status.message="Frame Generation status "+std::to_string(status.lastFgStatus);
                status.active.multiplier=1;
                enableGeneration(false);
            }
        } else {
            status.active.multiplier=1;
            enableGeneration(false);
        }
    }
    r.latency();
    r.frameOpen=false;r.frame=nullptr;
}
void Streamline::releaseTargets() {
    enableGeneration(false);
    if(rt->allocated) {
        rt->check(rt->slFreeResources(sl::kFeatureDLSS,rt->viewport),"Release DLSS");
        rt->allocated=false;
    }
}
void Streamline::configure(VideoSettings wanted,int w,int h) {
    auto& r=*rt;
    status.outputWidth=status.renderWidth=w;
    status.outputHeight=status.renderHeight=h;
    if(r.attached)status.message.clear();
    if(std::min(w,h)<int(r.minDimension)) {
        status.maxMultiplier=1;
        status.message="Output resolution too low for Frame Generation";
    }
    wanted.multiplier=std::clamp(wanted.multiplier,1,status.maxMultiplier);
    if(wanted.multiplier>1&&wanted.reflex==Reflex::Off)wanted.reflex=Reflex::On;
    if(!status.reflexAvailable)wanted.reflex=Reflex::Off;
    if(!status.dlssAvailable)wanted.upscale=Upscale::Native;
    if(wanted.upscale!=Upscale::Native) {
        sl::DLSSOptions o{};
        o.mode=wanted.upscale==Upscale::Quality?sl::DLSSMode::eMaxQuality:sl::DLSSMode::eBalanced;
        o.outputWidth=w;o.outputHeight=h;
        o.colorBuffersHDR=sl::eTrue;o.useAutoExposure=sl::eTrue;
        o.qualityPreset=o.balancedPreset=sl::DLSSPreset::ePresetK;
        sl::DLSSOptimalSettings size{};
        if(r.check(r.slDLSSGetOptimalSettings(o,size),"DLSS resolution")&&
           size.optimalRenderWidth>0&&size.optimalRenderHeight>0&&
           size.optimalRenderWidth<=UINT(w)&&size.optimalRenderHeight<=UINT(h)&&
           r.check(r.slDLSSSetOptions(r.viewport,o),"DLSS options")) {
            status.renderWidth=size.optimalRenderWidth;
            status.renderHeight=size.optimalRenderHeight;
        } else {
            wanted.upscale=Upscale::Native;
            if(status.message.empty())status.message="DLSS unavailable at this resolution";
        }
    }
    status.active=wanted;
}
void Streamline::enableGeneration(bool gameplay) {
    auto& r=*rt;
    if(!gameplay&&r.frame&&r.tagged) {
        constexpr auto valid=sl::ResourceLifecycle::eValidUntilPresent;
        sl::ResourceTag empty[]={{nullptr,sl::kBufferTypeDepth,valid},{nullptr,sl::kBufferTypeMotionVectors,valid},
            {nullptr,sl::kBufferTypeScalingInputColor,valid},{nullptr,sl::kBufferTypeScalingOutputColor,valid},
            {nullptr,sl::kBufferTypeHUDLessColor,valid},{nullptr,sl::kBufferTypeUIColorAndAlpha,valid}};
        if(r.check(r.slSetTagForFrame(*r.frame,r.viewport,empty,UINT(std::size(empty)),nullptr),"Clear DLSS tags"))
            r.tagged=false;
    }
    bool enabled=gameplay&&status.active.multiplier>1&&status.reflexAvailable;
    if(enabled==r.generating)return;
    sl::DLSSGOptions o{};
    o.mode=enabled?sl::DLSSGMode::eOn:sl::DLSSGMode::eOff;
    o.numFramesToGenerate=enabled?status.active.multiplier-1:1;
    o.numBackBuffers=2;
    o.mvecDepthWidth=status.renderWidth;o.mvecDepthHeight=status.renderHeight;
    o.colorWidth=status.outputWidth;o.colorHeight=status.outputHeight;
    o.colorBufferFormat=o.hudLessBufferFormat=o.uiBufferFormat=DXGI_FORMAT_R8G8B8A8_UNORM;
    o.mvecBufferFormat=DXGI_FORMAT_R16G16_FLOAT;o.depthBufferFormat=DXGI_FORMAT_R32_FLOAT;
    o.enableUserInterfaceRecomposition=sl::eTrue;
    if(!r.slDLSSGSetOptions||!r.check(r.slDLSSGSetOptions(r.viewport,o),"Frame Generation options")) {
        status.active.multiplier=1;r.generating=false;return;
    }
    r.generating=enabled;
}
bool Streamline::scene(ID3D12GraphicsCommandList* cmd,const View& view,const temporal::Motion& motion,
                       ID3D12Resource* color,ID3D12Resource* depth,ID3D12Resource* vectors,ID3D12Resource* output) {
    auto& r=*rt;
    auto failure=[&]() {
        if(r.generating) {status.active.multiplier=1;enableGeneration(false);}
        return false;
    };
    if(!r.frame)return failure();
    if(r.slReflexSetCameraData) {
        sl::ReflexCameraData camera{};
        camera.worldToViewMatrix=matrix(temporal::worldToView(view));
        camera.viewToClipMatrix=matrix(motion.cameraViewToClip);
        camera.prevRenderedWorldToViewMatrix=matrix(temporal::worldToView(motion.previous));
        camera.prevRenderedViewToClipMatrix=matrix(temporal::projection(motion.previous));
        if(r.slReflexSetCameraData(r.viewport,*r.frame,camera)==ok)++status.cameras;
    }
    if(!output&&!r.generating)return false;
    sl::Constants c{};
    c.cameraViewToClip=matrix(motion.cameraViewToClip);
    c.clipToCameraView=matrix(motion.clipToCameraView);
    c.clipToPrevClip=matrix(motion.clipToPrevClip);
    c.prevClipToClip=matrix(motion.prevClipToClip);
    c.jitterOffset={motion.jitterX,motion.jitterY};
    c.mvecScale={1,1};c.cameraPinholeOffset={0,0};
    c.cameraPos=xyz(view.eye);c.cameraUp=xyz(view.up);
    c.cameraFwd=xyz(view.dir);c.cameraRight=xyz(view.right);
    c.cameraNear=temporal::nearPlane;c.cameraFar=1.e6f;
    c.cameraFOV=view.fov;c.cameraAspectRatio=view.aspect;
    c.cameraMotionIncluded=sl::eTrue;c.depthInverted=c.motionVectors3D=sl::eFalse;
    c.reset=motion.reset?sl::eTrue:sl::eFalse;
    status.resets+=motion.reset;
    if(!r.check(r.slSetConstants(c,*r.frame,r.viewport),"Frame constants"))return failure();
    constexpr auto tex=sl::ResourceType::eTex2d;
    constexpr auto valid=sl::ResourceLifecycle::eValidUntilPresent;
    constexpr auto evaluate=sl::ResourceLifecycle::eValidUntilEvaluate;
    constexpr auto read=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    sl::Resource z(tex,depth,read),mv(tex,vectors,read),src(tex,color,read),dst(tex,output,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    sl::Extent input{0,0,UINT(status.renderWidth),UINT(status.renderHeight)};
    sl::Extent full{0,0,UINT(status.outputWidth),UINT(status.outputHeight)};
    sl::ResourceTag tags[]={{&z,sl::kBufferTypeDepth,valid,&input},{&mv,sl::kBufferTypeMotionVectors,valid,&input},
        {&src,sl::kBufferTypeScalingInputColor,evaluate,&input},{&dst,sl::kBufferTypeScalingOutputColor,evaluate,&full}};
    r.tagged=true;
    if(!r.check(r.slSetTagForFrame(*r.frame,r.viewport,tags,output?4:2,cmd),"DLSS input tags"))return failure();
    if(!output)return false; // Native rendering only supplies depth and motion for FG.
    const sl::BaseStructure* args[]={&r.viewport};
    r.allocated=true;
    if(!r.check(r.slEvaluateFeature(sl::kFeatureDLSS,*r.frame,args,1,cmd),"DLSS evaluation"))return failure();
    ++status.evaluations;
    return true;
}
void Streamline::hudless(ID3D12GraphicsCommandList* cmd,ID3D12Resource* scene,ID3D12Resource* hud) {
    auto& r=*rt;
    if(!r.frame||!r.generating)return;
    constexpr auto tex=sl::ResourceType::eTex2d;
    constexpr auto valid=sl::ResourceLifecycle::eValidUntilPresent;
    sl::Resource background(tex,scene,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    sl::Resource overlay(tex,hud,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    sl::Extent full{0,0,UINT(status.outputWidth),UINT(status.outputHeight)};
    sl::ResourceTag tags[]={{&background,sl::kBufferTypeHUDLessColor,valid,&full},
                            {&overlay,sl::kBufferTypeUIColorAndAlpha,valid,&full}};
    if(!r.check(r.slSetTagForFrame(*r.frame,r.viewport,tags,2,cmd),"Frame Generation HUD tags")) {
        status.active.multiplier=1;enableGeneration(false);
    }
}
} // namespace ib
#else
namespace ib {
struct Streamline::Runtime {};
Streamline::Streamline(VideoStatus& s):status(s){s.message="Native build without Streamline";}
Streamline::~Streamline()=default;
void Streamline::attach(ID3D12Device*,IDXGIFactory2*,LUID){}
ID3D12Device* Streamline::queueDevice(ID3D12Device* d)const{return d;}
IDXGIFactory2* Streamline::swapFactory(IDXGIFactory2* f)const{return f;}
void Streamline::generationPlugin(bool){}
void Streamline::configure(VideoSettings,int w,int h) {
    status.outputWidth=status.renderWidth=w;status.outputHeight=status.renderHeight=h;
}
void Streamline::releaseTargets(){}
void Streamline::begin(bool){}
void Streamline::message(UINT){}
void Streamline::submitStart(){}
void Streamline::presentStart(){}
void Streamline::presentEnd(){}
void Streamline::enableGeneration(bool){}
bool Streamline::scene(ID3D12GraphicsCommandList*,const View&,const temporal::Motion&,
    ID3D12Resource*,ID3D12Resource*,ID3D12Resource*,ID3D12Resource*){return false;}
void Streamline::hudless(ID3D12GraphicsCommandList*,ID3D12Resource*,ID3D12Resource*){}
}
#endif
