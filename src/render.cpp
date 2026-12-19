#include "render.hpp"
#include "streamline.hpp"
#include "meshes.hpp"
#include "pipeline_cache.hpp"
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <wincodec.h>
#include <fstream>
#include <stdexcept>
#include <string>
#include <cstring>
#include <cfloat>

namespace ib {
using Microsoft::WRL::ComPtr;
using Resource=ComPtr<ID3D12Resource>;
using PSO=ComPtr<ID3D12PipelineState>;
using Heap=ComPtr<ID3D12DescriptorHeap>;
using Address=D3D12_GPU_VIRTUAL_ADDRESS;
static constexpr auto colorFormat=DXGI_FORMAT_R8G8B8A8_UNORM, hdrFormat=DXGI_FORMAT_R16G16B16A16_FLOAT;
static constexpr int frames=2, shadowSize=3072, capacity=32768, meshCount=(int)Mesh::Count;
static constexpr auto readState=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
static constexpr auto computeRead=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
static constexpr auto depthWrite=D3D12_RESOURCE_STATE_DEPTH_WRITE;
static constexpr auto targetState=D3D12_RESOURCE_STATE_RENDER_TARGET;
static constexpr auto accelState=D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
static constexpr auto uavState=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
static constexpr auto gpuHeap=D3D12_HEAP_TYPE_DEFAULT, uploadHeap=D3D12_HEAP_TYPE_UPLOAD;

static void check(HRESULT hr,const char* where) {
    if(FAILED(hr)) {
        char msg[512];
        snprintf(msg,sizeof(msg),"%s (HRESULT %08lx)",where,hr);
        throw std::runtime_error(msg);
    }
}
#define DX(call) check((call),#call)
static PixelData loadArt(const wchar_t* name) {
    ComPtr<IWICImagingFactory> factory;
    DX(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)));
    ComPtr<IWICBitmapDecoder> file;
    DX(factory->CreateDecoderFromFilename(name,nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&file));
    ComPtr<IWICBitmapFrameDecode> frame;
    DX(file->GetFrame(0,&frame));
    ComPtr<IWICFormatConverter> image;
    DX(factory->CreateFormatConverter(&image));
    DX(image->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
    UINT w,h;
    DX(image->GetSize(&w,&h));
    PixelData data{int(w),int(h),std::vector<uint32_t>(w*h)};
    DX(image->CopyPixels(nullptr,w*4,w*h*4,(BYTE*)data.rgba.data()));
    return data;
}
static void saveImage(const std::string& path, Resource src,int w,int h,int pitch) {
    BYTE* bytes;
    DX(src->Map(0,nullptr,(void**)&bytes));
    if(path=="-") {
        HANDLE pipe=GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD written=0;
        DWORD size=DWORD(w*h*4);
        bool ok=GetFileType(pipe)==FILE_TYPE_PIPE&&pitch==w*4&&
            WriteFile(pipe,bytes,size,&written,nullptr)&&written==size;
        src->Unmap(0,nullptr);
        if(!ok)throw std::runtime_error("Campaign recording requires a raw RGBA output pipe");
        return;
    }
    BITMAPFILEHEADER f{0x4d42, DWORD(54+w*h*4),0,0,54};
    BITMAPINFOHEADER b{40,w,-h,1,32,BI_RGB,DWORD(w*h*4)};
    std::ofstream out(path,std::ios::binary);
    out.write((char*)&f,sizeof(f)); out.write((char*)&b,sizeof(b));
    std::vector<BYTE> line(w*4);
    for(int y=0;y<h;y++) {
        memcpy(line.data(),bytes+y*pitch,w*4);
        for(int i=0;i<w*4;i+=4) std::swap(line[i],line[i+2]);
        out.write((char*)line.data(),w*4);
    }
    src->Unmap(0,nullptr);
    if(!out) throw std::runtime_error("Could not save frame capture");
}
static std::vector<char> shader(const char* name,bool optional=false) {
    std::string path=std::string("shaders/")+name+".cso";
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in && optional) return {};
    if(!in) throw std::runtime_error("Missing "+path);
    std::vector<char> data(size_t(in.tellg()));
    in.seekg(0); in.read(data.data(),data.size());
    return data;
}

struct Constants {
    Vec3 eye; float time;
    Vec3 right; float tanX;
    Vec3 up; float tanY;
    Vec3 dir; float kick;
    Vec3 source; float flash;
    Vec3 radiance; float pad;
    float width,height,invW,invH;
    Rupture breaks[4];
    temporal::Constants temporal;
    float step,slab,prevSlab,clearField;
    Vec3 wind; float level;
    float fieldBase,previousBase,padding[2];
};
static_assert(sizeof(Constants)==384);
struct BufferedFrame {
    ComPtr<ID3D12CommandAllocator> commands;
    ComPtr<ID3D12CommandAllocator> computeCommands;
    Resource target, memory, times, debris;
    BYTE* mapped{};
    UINT64 ready{};
    uint32_t sample{};
};
struct Renderer::Impl {
    Stats& stats;
    int w,h,rw{},rh{};
    ComPtr<IDXGIFactory6> factory;
    ComPtr<IDXGIAdapter3> adapter;
    ComPtr<ID3D12Device5> device;
    Streamline streamline;
    temporal::History history;
    HWND window{};
    bool generationLoaded{};
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandQueue> computeQueue;
    ComPtr<ID3D12GraphicsCommandList> computeList;
    ComPtr<ID3D12Fence> computeFence;
    UINT64 computeSerial{};
    ComPtr<ID3D12GraphicsCommandList4> cmd;
    ComPtr<ID3D12GraphicsCommandList6> meshCmd;
    ComPtr<IDXGISwapChain3> swap;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12QueryHeap> queries;
    HANDLE event{};
    UINT64 serial{},frequency{};
    UINT flags{};
    Heap rtv,dsv,srv;
    BufferedFrame buffers[frames];
    Geometry geo;
    Resource mesh, shadow, depth, hdr, atlas, art[3], tlas, scratch, blas[meshCount];
    Resource vectors, resolved, hudless, overlay;
    Resource volume[2];
    UINT fieldIndex{};
    float previousTime=-1,previousSlab{},previousBase{};
    PSO advection;
    bool depthReadable{},prepareSR{};
    PSO prepass, opaque, shadowPass, transparent, weapon, sky, film, hud, fracture, chips, dust;
    D3D12_VERTEX_BUFFER_VIEW vb{};
    std::vector<Resource> staging;
    Impl(HWND hwnd,int width,int height,const PixelData& font,Stats& info,FragmentPool& pool,VideoSettings video)
        :stats(info),w(width),h(height),streamline(info.video) {
        DX(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory)));
        for(UINT i=0;factory->EnumAdapterByGpuPreference(i,DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                IID_PPV_ARGS(&adapter))==S_OK;++i) {
            DXGI_ADAPTER_DESC1 desc{};
            adapter->GetDesc1(&desc);
            if(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE) continue;
            if(FAILED(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_12_0,IID_PPV_ARGS(&device)))) continue;
            D3D12_FEATURE_DATA_D3D12_OPTIONS5 o{};
            device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5,&o,sizeof(o));
            if(o.RaytracingTier>=D3D12_RAYTRACING_TIER_1_1) {
                std::wstring name=desc.Description;
                stats.adapter.assign(name.begin(),name.end());
                break;
            }
            device.Reset();
        }
        if(!device) throw std::runtime_error("Impulse Bank requires a DirectX 12 GPU with DXR 1.1.");
        loading(hwnd,22);
        D3D12_COMMAND_QUEUE_DESC q{};
        streamline.attach(device.Get(),factory.Get(),device->GetAdapterLuid());
        DX(streamline.queueDevice(device.Get())->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)));
        DX(queue->GetTimestampFrequency(&frequency));
        q.Type=D3D12_COMMAND_LIST_TYPE_COMPUTE;
        DX(streamline.queueDevice(device.Get())->CreateCommandQueue(&q,IID_PPV_ARGS(&computeQueue)));
        DX(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&computeFence)));
        D3D12_QUERY_HEAP_DESC query{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,5,0};
        DX(device->CreateQueryHeap(&query,IID_PPV_ARGS(&queries)));
        BOOL tearing=FALSE;
        factory->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,&tearing,sizeof(tearing));
        flags=tearing?DXGI_PRESENT_ALLOW_TEARING:0;
        window=hwnd;
        DX(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)));
        event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        for(int i=0;i<frames;i++) {
            auto& b=buffers[i];
            DX(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&b.commands)));
            DX(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_COMPUTE,IID_PPV_ARGS(&b.computeCommands)));
            b.debris=buffer(10240*128,gpuHeap,uavState);
            b.memory=buffer(8*1024*1024,uploadHeap);
            DX(b.memory->Map(0,nullptr,(void**)&b.mapped));
            b.times=buffer(5*sizeof(UINT64),D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
        }
        DX(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_COMPUTE,buffers[0].computeCommands.Get(),
                                     nullptr,IID_PPV_ARGS(&computeList)));
        DX(computeList->Close());
        DX(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,buffers[0].commands.Get(),nullptr,IID_PPV_ARGS(&cmd)));
        rtv=heap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV,frames+4);
        dsv=heap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV,2);
        srv=heap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,16);
        createVolume();
        shadow=makeDepth(shadowSize,shadowSize,1);
        D3D12_SHADER_RESOURCE_VIEW_DESC s{};
        s.Format=DXGI_FORMAT_R32_FLOAT; s.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        s.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        s.Texture2D.MipLevels=1;
        // Build both scene tables directly. A shader-visible heap cannot be
        // the source of a CPU descriptor copy. Only t3 varies by output path.
        for(int base : {0,6})device->CreateShaderResourceView(shadow.Get(),&s,handle(srv,base));
        loading(hwnd,38);
        atlas=upload(font,2);
        art[0]=upload(loadArt(L"art/01-kinetic-catch-arena.png"),3);
        art[1]=upload(loadArt(L"art/02-railgun-pebble-discharge.png"),4);
        art[2]=upload(loadArt(L"art/03-proving-ground-vista.png"),5);
        targets(video);
        loading(hwnd,62);
        PipelineCache cache(device.Get());
        pipelines(cache);
        loading(hwnd,87);
        createGeometry();
        syncSites(pool,cache);
        stats.psoHits=cache.hits;
        stats.psoMisses=cache.misses;
        stats.psoSaves=cache.save();
        loading(hwnd,100);
        staging.clear();
    }
    // Transfer the heavy sites once during warm-up. Simulation ticks never
    // wait on a readback and subsequent collisions belong entirely to Tier 1.
    void syncSites(FragmentPool& pool,PipelineCache& cache) {
        auto code=shader("proxiesCS");
        D3D12_COMPUTE_PIPELINE_STATE_DESC d{};
        d.pRootSignature=root.Get(); d.CS={code.data(),code.size()};
        PSO generate;
        DX(cache.compute(L"proxiesCS",d,generate));
        auto sites=buffer(sizeof(pool),gpuHeap,uavState);
        auto cpu=buffer(sizeof(pool),D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
        cmd->SetComputeRootSignature(root.Get());
        cmd->SetComputeRootUnorderedAccessView(6,sites->GetGPUVirtualAddress());
        cmd->SetPipelineState(generate.Get());
        cmd->Dispatch(8,1,1);
        barrier(sites,uavState,D3D12_RESOURCE_STATE_COPY_SOURCE);
        cmd->CopyBufferRegion(cpu.Get(),0,sites.Get(),0,sizeof(pool));
        submit();idle();
        void* data;
        DX(cpu->Map(0,nullptr,&data));
        memcpy(pool.data(),data,sizeof(pool));
        cpu->Unmap(0,nullptr);
        stats.synced=true;
    }
    ~Impl() {
        streamline.releaseTargets();
        if(event)CloseHandle(event);
    }
    void createSwap(bool generation) {
        // Avoid the Frame Generation copy and extra queue in competitive mode.
        // All previous back buffers have left the GPU before this point.
        for(auto& b:buffers) { b.target.Reset();b.ready=0; }
        swap.Reset();
        streamline.generationPlugin(generation);
        generationLoaded=generation&&stats.video.maxMultiplier>1;
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width=w; desc.Height=h; desc.BufferCount=frames;
        desc.Format=colorFormat; desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.SampleDesc.Count=1; desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.Flags=flags?DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING:0;
        ComPtr<IDXGISwapChain1> sc;
        DX(streamline.swapFactory(factory.Get())->CreateSwapChainForHwnd(queue.Get(),window,&desc,nullptr,nullptr,&sc));
        DX(sc.As(&swap));
        factory->MakeWindowAssociation(window,DXGI_MWA_NO_ALT_ENTER);
        for(int i=0;i<frames;i++) {
            DX(swap->GetBuffer(i,IID_PPV_ARGS(&buffers[i].target)));
            device->CreateRenderTargetView(buffers[i].target.Get(),nullptr,handle(rtv,i));
        }
    }
    void targets(VideoSettings video) {
        // Called during initialization or at a GPU idle point in a menu.
        streamline.releaseTargets();
        bool fg=video.multiplier>1&&stats.video.maxMultiplier>1;
        if(!swap||generationLoaded!=fg)createSwap(fg);
        streamline.configure(video,w,h);
        history.invalidate();
        rw=stats.video.renderWidth;rh=stats.video.renderHeight;
        depth=makeDepth(rw,rh,0);
        depthReadable=false;
        auto rt=[&](Resource& out,UINT slot,int width,int height,DXGI_FORMAT format,D3D12_RESOURCE_STATES state) {
            out=texture(width,height,format,D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET,state);
            device->CreateRenderTargetView(out.Get(),nullptr,handle(rtv,slot));
        };
        rt(hdr,frames,rw,rh,hdrFormat,readState);
        rt(vectors,frames+1,rw,rh,DXGI_FORMAT_R16G16_FLOAT,computeRead);
        device->CreateShaderResourceView(hdr.Get(),nullptr,handle(srv,1));
        resolved.Reset();hudless.Reset();overlay.Reset();
        if(stats.video.active.upscale!=Upscale::Native) {
            resolved=texture(w,h,hdrFormat,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,readState);
        }
        prepareSR=bool(resolved);
        device->CreateShaderResourceView(resolved?resolved.Get():hdr.Get(),nullptr,handle(srv,7));
        if(stats.video.active.multiplier>1) {
            rt(hudless,frames+2,w,h,colorFormat,computeRead);
            rt(overlay,frames+3,w,h,colorFormat,computeRead);
        }
    }
    void submit() {
        DX(cmd->Close());
        ID3D12CommandList* list=cmd.Get();
        queue->ExecuteCommandLists(1,&list);
    }
    void sync(UINT64 n) {
        if(fence->GetCompletedValue()<n) {
            DX(fence->SetEventOnCompletion(n,event));
            WaitForSingleObject(event,INFINITE);
        }
        if(fence->GetCompletedValue()==UINT64_MAX) DX(device->GetDeviceRemovedReason());
    }
    void readTimings(BufferedFrame& b) {
        UINT64* times;
        DX(b.times->Map(0,nullptr,(void**)&times));
        stats.gpuMs=double(times[4]-times[0])*1000/frequency;
        if(b.sample) {
            auto& row=stats.timings.at(b.sample-1);
            for(unsigned k=0;k<4;++k)row[k]=double(times[k+1]-times[k])*1000/frequency;
            b.sample=0;
        }
        b.times->Unmap(0,nullptr);
    }
    void idle() {
        DX(queue->Signal(fence.Get(),++serial));
        sync(serial);
        for(auto& b:buffers)if(b.sample)readTimings(b);
    }
    Resource make(const D3D12_RESOURCE_DESC& d,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state) {
        D3D12_HEAP_PROPERTIES props{};
        props.Type=type;
        Resource r;
        DX(device->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&r)));
        return r;
    }
    Resource buffer(UINT64 size,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state=D3D12_RESOURCE_STATE_GENERIC_READ) {
        D3D12_RESOURCE_DESC d{};
        d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width=size; d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
        d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if(state==uavState||state==accelState)d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        return make(d,type,state);
    }
    Resource texture(int x,int y,DXGI_FORMAT f,D3D12_RESOURCE_FLAGS flags,D3D12_RESOURCE_STATES state) {
        D3D12_RESOURCE_DESC d{};
        d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Format=f;
        d.Width=x; d.Height=y; d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
        d.Flags=flags;
        return make(d,gpuHeap,state);
    }
    Resource makeDepth(int x,int y,int i) {
        Resource t=texture(x,y,DXGI_FORMAT_R32_TYPELESS,D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL,i?readState:depthWrite);
        D3D12_DEPTH_STENCIL_VIEW_DESC d{};
        d.Format=DXGI_FORMAT_D32_FLOAT; d.ViewDimension=D3D12_DSV_DIMENSION_TEXTURE2D;
        device->CreateDepthStencilView(t.Get(),&d,handle(dsv,i));
        return t;
    }
    Heap heap(D3D12_DESCRIPTOR_HEAP_TYPE type,UINT count) {
        Heap result;
        D3D12_DESCRIPTOR_HEAP_DESC d{type,count};
        if(type==D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV)d.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        DX(device->CreateDescriptorHeap(&d,IID_PPV_ARGS(&result)));
        return result;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE handle(const Heap& heap,int offset) {
        auto result=heap->GetCPUDescriptorHandleForHeapStart();
        result.ptr+=device->GetDescriptorHandleIncrementSize(heap->GetDesc().Type)*offset;
        return result;
    }
    D3D12_GPU_DESCRIPTOR_HANDLE fieldView(UINT slot) {
        auto h=srv->GetGPUDescriptorHandleForHeapStart();
        h.ptr+=(12+slot)*device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        return h;
    }
    static constexpr auto fieldRead=D3D12_RESOURCE_STATES(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE|
                                                         D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    void createVolume() {
        D3D12_RESOURCE_DESC d{};
        d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE3D;
        d.Width=d.DepthOrArraySize=128;d.Height=64;
        d.Format=hdrFormat;d.MipLevels=d.SampleDesc.Count=1;
        d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        for(UINT i=0;i<2;++i) {
            volume[i]=make(d,gpuHeap,fieldRead);
            device->CreateShaderResourceView(volume[i].Get(),nullptr,handle(srv,12+i));
            device->CreateUnorderedAccessView(volume[i].Get(),nullptr,nullptr,handle(srv,14+i));
        }
    }
    void updateVolume(Address constants,const Constants& frame) {
        if(frame.step>0||frame.clearField>0) {
            UINT next=1-fieldIndex;
            barrier(volume[next],fieldRead,uavState);
            cmd->SetComputeRootSignature(root.Get());
            cmd->SetComputeRootConstantBufferView(0,constants);
            cmd->SetComputeRootDescriptorTable(8,fieldView(fieldIndex));
            cmd->SetComputeRootDescriptorTable(9,fieldView(2+next));
            cmd->SetPipelineState(advection.Get());
            // Only dispatch the 40 m slab near the player. Inactive bricks
            // are never sampled, including when a checkpoint rewinds time.
            cmd->Dispatch(16,8,8);
            barrier(volume[next],uavState,fieldRead);
            previousSlab=frame.slab;previousTime=frame.time;previousBase=frame.fieldBase;
            fieldIndex=next;
            ++stats.volumeUpdates;
        }
        cmd->SetGraphicsRootDescriptorTable(8,fieldView(fieldIndex));
    }
    void barrier(Resource& r,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to) {
        D3D12_RESOURCE_BARRIER b{};
        b.Transition={r.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,from,to};
        cmd->ResourceBarrier(1,&b);
    }
    void uavBarrier() {
        D3D12_RESOURCE_BARRIER b{}; b.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
        cmd->ResourceBarrier(1,&b);
    }
    Resource upload(const PixelData& pixels,int slot) {
        int pitch=(pixels.w*4+255)&~255;
        Resource temp=buffer(pitch*pixels.h,uploadHeap);
        BYTE* mapped{};
        DX(temp->Map(0,nullptr,(void**)&mapped));
        for(int y=0;y<pixels.h;y++) memcpy(mapped+pitch*y,pixels.rgba.data()+pixels.w*y,pixels.w*4);
        temp->Unmap(0,nullptr);
        Resource result=texture(pixels.w,pixels.h,colorFormat,D3D12_RESOURCE_FLAG_NONE,D3D12_RESOURCE_STATE_COPY_DEST);
        D3D12_TEXTURE_COPY_LOCATION src{temp.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT},dst{result.Get()};
        src.PlacedFootprint.Footprint={colorFormat,UINT(pixels.w),UINT(pixels.h),1,UINT(pitch)};
        cmd->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        barrier(result,D3D12_RESOURCE_STATE_COPY_DEST,readState);
        for(int base : {0,6})device->CreateShaderResourceView(result.Get(),nullptr,handle(srv,base+slot));
        staging.push_back(temp);
        return result;
    }
    enum Pass { DepthOnly, Surface, Shadow, Alpha, Gun, Sky, Post, UI, Debris, Dust };
    PSO pass(PipelineCache& cache,Pass type,const char* vs,const char* ps) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
        d.pRootSignature=root.Get();
        auto v=shader(vs),p=ps?shader(ps):std::vector<char>();
        d.VS={v.data(),v.size()}; d.PS={p.data(),p.size()};
        D3D12_INPUT_ELEMENT_DESC model[]{
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12}};
        D3D12_INPUT_ELEMENT_DESC ui[]{
            {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,8},
            {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,16},
            {"TEXCOORD",1,DXGI_FORMAT_R32_UINT,0,20}};
        if(type==UI)d.InputLayout={ui,4};
        else if(type<=Gun)d.InputLayout={model,2};
        d.SampleMask=UINT_MAX;
        d.SampleDesc.Count=1;
        d.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        d.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
        d.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        d.RasterizerState.DepthClipEnable=TRUE;
        if(type==Shadow) {
            d.RasterizerState.SlopeScaledDepthBias=1.5f;
            d.RasterizerState.DepthBias=80;
        }
        auto& b=d.BlendState.RenderTarget[0];
        b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        b.BlendEnable=type==Alpha||type==UI||type==Dust;
        b.SrcBlend=D3D12_BLEND_SRC_ALPHA;
        b.DestBlend=D3D12_BLEND_INV_SRC_ALPHA;
        b.BlendOp=b.BlendOpAlpha=D3D12_BLEND_OP_ADD;
        b.SrcBlendAlpha=D3D12_BLEND_ONE; b.DestBlendAlpha=D3D12_BLEND_INV_SRC_ALPHA;
        if(type!=Shadow&&type!=DepthOnly) {
            d.NumRenderTargets=1;
            d.RTVFormats[0]=(type==Post||type==UI)?colorFormat:hdrFormat;
            if(type!=Post&&type!=UI) {
                d.NumRenderTargets=2;
                d.RTVFormats[1]=DXGI_FORMAT_R16G16_FLOAT;
                d.BlendState.IndependentBlendEnable=TRUE;
                auto& motion=d.BlendState.RenderTarget[1];
                motion=b;motion.BlendEnable=FALSE;
                motion.RenderTargetWriteMask=(type==Alpha||type==Dust)?0:3;
            }
        }
        if(type!=Post&&type!=UI) {
            const bool visible=type==Surface||type==Gun||type==Sky;
            d.DSVFormat=DXGI_FORMAT_D32_FLOAT;
            d.DepthStencilState.DepthEnable=TRUE;
            d.DepthStencilState.DepthFunc=visible?D3D12_COMPARISON_FUNC_EQUAL:D3D12_COMPARISON_FUNC_LESS_EQUAL;
            d.DepthStencilState.DepthWriteMask=(visible||b.BlendEnable)?D3D12_DEPTH_WRITE_MASK_ZERO:D3D12_DEPTH_WRITE_MASK_ALL;
        }
        PSO result;
        if(type==Debris) {
            D3D12_FEATURE_DATA_D3D12_OPTIONS7 opts{};
            if(SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS7,&opts,sizeof(opts))) &&
               opts.MeshShaderTier>=D3D12_MESH_SHADER_TIER_1 && SUCCEEDED(cmd.As(&meshCmd))) {
                auto code=shader("debrisMS",true);
                if(!code.empty() && SUCCEEDED(cache.mesh(L"debrisMS",d,{code.data(),code.size()},result))) {
                    stats.meshShaders=true;
                    return result;
                }
                meshCmd.Reset();
            }
        }
        check(cache.graphics(type,d,result),vs);
        return result;
    }
    void pipelines(PipelineCache& cache) {
        D3D12_ROOT_PARAMETER params[10]{};
        D3D12_DESCRIPTOR_RANGE fieldSrv{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,10,0,0};
        D3D12_DESCRIPTOR_RANGE fieldUav{D3D12_DESCRIPTOR_RANGE_TYPE_UAV,1,1,0,0};
        params[8].ParameterType=params[9].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[8].DescriptorTable={1,&fieldSrv};
        params[9].DescriptorTable={1,&fieldUav};
        params[7].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
        params[7].Descriptor.ShaderRegister=9;
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;
        params[1].ParameterType=params[2].ParameterType=params[5].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
        params[2].Descriptor.ShaderRegister=1;
        params[5].Descriptor.ShaderRegister=8;
        params[3].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,6,2,0,0};
        params[3].DescriptorTable={1,&range};
        params[4].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[4].Constants={1,0,2};
        params[6].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
        D3D12_STATIC_SAMPLER_DESC samp{};
        samp.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        samp.AddressU=samp.AddressV=samp.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        samp.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;
        samp.MaxLOD=FLT_MAX;
        D3D12_ROOT_SIGNATURE_DESC r{10,params,1,&samp,D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
        ComPtr<ID3DBlob> code,msg;
        DX(D3D12SerializeRootSignature(&r,D3D_ROOT_SIGNATURE_VERSION_1,&code,&msg));
        DX(device->CreateRootSignature(0,code->GetBufferPointer(),code->GetBufferSize(),IID_PPV_ARGS(&root)));
        // Identical vertex bytecode keeps jitter and near-hand depth bit-exact.
        prepass=pass(cache,DepthOnly,"worldVS",nullptr);
        opaque=pass(cache,Surface,"worldVS","surfacePS");
        shadowPass=pass(cache,Shadow,"shadowVS",nullptr);
        transparent=pass(cache,Alpha,"worldVS","surfacePS");
        weapon=pass(cache,Gun,"worldVS","surfacePS");
        sky=pass(cache,Sky,"fullVS","skyPS");
        film=pass(cache,Post,"fullVS","filmPS");
        hud=pass(cache,UI,"hudVS","hudPS");
        chips=pass(cache,Debris,"debrisVS","surfacePS");
        dust=pass(cache,Dust,"dustVS","dustPS");
        D3D12_COMPUTE_PIPELINE_STATE_DESC d{};
        auto cs=shader("fractureCS");
        d.pRootSignature=root.Get(); d.CS={cs.data(),cs.size()};
        DX(cache.compute(L"fractureCS",d,fracture));
        cs=shader("advectionCS");
        d.CS={cs.data(),cs.size()};
        DX(cache.compute(L"advectionCS",d,advection));
    }
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS topInputs(UINT count) {
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS i{};
        i.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
        i.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_BUILD;
        i.NumDescs=count;
        return i;
    }
    void createGeometry() {
        UINT size=UINT(geo.vertices.size()*sizeof(Vertex));
        mesh=buffer(size,uploadHeap);
        void* data;
        DX(mesh->Map(0,nullptr,&data));
        memcpy(data,geo.vertices.data(),size);
        mesh->Unmap(0,nullptr);
        vb={mesh->GetGPUVirtualAddress(),size,sizeof(Vertex)};
        auto top=topInputs(capacity);
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO pre{};
        device->GetRaytracingAccelerationStructurePrebuildInfo(&top,&pre);
        tlas=buffer(pre.ResultDataMaxSizeInBytes,gpuHeap,accelState);
        scratch=buffer(std::max<UINT64>(pre.ScratchDataSizeInBytes,4<<20),gpuHeap,uavState);
        for(int i=0;i<meshCount;i++) {
            D3D12_RAYTRACING_GEOMETRY_DESC g{};
            g.Flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
            g.Triangles.VertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;
            g.Triangles.VertexCount=geo.shapes[i].count;
            g.Triangles.VertexBuffer={vb.BufferLocation+geo.shapes[i].offset*sizeof(Vertex),sizeof(Vertex)};
            D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
            auto& in=build.Inputs;
            in.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
            in.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
            in.NumDescs=1; in.pGeometryDescs=&g;
            device->GetRaytracingAccelerationStructurePrebuildInfo(&in,&pre);
            blas[i]=buffer(pre.ResultDataMaxSizeInBytes,gpuHeap,accelState);
            build.DestAccelerationStructureData=blas[i]->GetGPUVirtualAddress();
            build.ScratchAccelerationStructureData=scratch->GetGPUVirtualAddress();
            cmd->BuildRaytracingAccelerationStructure(&build,0,nullptr);
            uavBarrier();
        }
    }
    // Each back buffer owns a separate shard pool and allocator. The direct
    // queue waits on this dispatch before reading it, so b.ready also guards
    // reuse on the compute queue. No CPU readback or per-frame CPU wait.
    void simulateDebris(BufferedFrame& b,Address constants) {
        DX(b.computeCommands->Reset());
        DX(computeList->Reset(b.computeCommands.Get(),fracture.Get()));
        computeList->SetComputeRootSignature(root.Get());
        computeList->SetComputeRootConstantBufferView(0,constants);
        computeList->SetComputeRootUnorderedAccessView(6,b.debris->GetGPUVirtualAddress());
        computeList->Dispatch(160,1,1);
        DX(computeList->Close());
        ID3D12CommandList* lists[]={computeList.Get()};
        computeQueue->ExecuteCommandLists(1,lists);
        DX(computeQueue->Signal(computeFence.Get(),++computeSerial));
        ++stats.asyncDispatches;
    }
    void viewport(int x,int y) {
        D3D12_VIEWPORT v{0,0,float(x),float(y),0,1};
        D3D12_RECT rect{0,0,x,y};
        cmd->RSSetViewports(1,&v); cmd->RSSetScissorRects(1,&rect);
    }
    void draw(Frame f,const Batch& world,const Batch& dynamic,const Batch& alpha,const Batch& arm,
              const Overlay& ui,const std::string& capture) {
        streamline.submitStart();
        streamline.enableGeneration(!ui.cover);
        const bool fg=!ui.cover&&stats.video.active.multiplier>1;
        bool reconstructed=false;
        if(ui.cover)history.invalidate();
        UINT idx=swap->GetCurrentBackBufferIndex();
        BufferedFrame& b=buffers[idx];
        sync(b.ready);
        if(b.ready)readTimings(b);
        if(serial%30==0) {
            DXGI_QUERY_VIDEO_MEMORY_INFO mem{};
            adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&mem);
            stats.peakMiB=std::max(stats.peakMiB,mem.CurrentUsage/1048576.);
        }
        DX(b.commands->Reset());
        DX(cmd->Reset(b.commands.Get(),nullptr));
        cmd->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0);
        cmd->SetGraphicsRootSignature(root.Get());
        ID3D12DescriptorHeap* hps[]={srv.Get()};
        cmd->SetDescriptorHeaps(1,hps);
        cmd->SetGraphicsRootDescriptorTable(3,srv->GetGPUDescriptorHandleForHeapStart());
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        auto dest=handle(rtv,idx);
        auto base=b.memory->GetGPUVirtualAddress();
        // Initialize the actual reconstruction model behind a full-screen menu.
        // The next gameplay frame starts with clean history and its own token.
        const bool warmup=ui.cover&&prepareSR;
        if(!ui.cover||warmup) {
            constexpr UINT instancesOffset=512, descOffset=instancesOffset+capacity*sizeof(Instance);
            constexpr UINT previousOffset=descOffset+capacity*sizeof(D3D12_RAYTRACING_INSTANCE_DESC);
            static_assert(previousOffset+capacity*sizeof(temporal::Transform)<=6*1024*1024);
            auto previous=reinterpret_cast<temporal::Transform*>(b.mapped+previousOffset);
            auto& v=f.view;
            auto motion=history.advance(v,rw,rh,w,h,resolved!=nullptr,false,world,dynamic,alpha,arm,
                                        previous,f.breaks,capacity,fg);
            cmd->SetGraphicsRootShaderResourceView(7,base+previousOffset);
            float t=tanf(v.fov/2);
            Constants c{v.eye,f.time,v.right,t*v.aspect,v.up,t,v.dir,f.kick,
                f.point,f.flash,f.radiance,0.f,float(w),float(h),1.f/w,1.f/h};
            memcpy(c.breaks,f.breaks,sizeof(c.breaks));
            c.temporal=motion.gpu;
            c.clearField=motion.reset||previousTime<0||f.time<previousTime;
            c.step=std::clamp(f.time-previousTime,0.f,.05f);
            c.prevSlab=previousSlab;
            c.level=float(f.level);
            c.fieldBase=f.level==4?std::floor(v.eye.y*.5f)*2-6:-2;
            c.previousBase=previousBase;
            c.slab=std::clamp(std::floor((v.eye.z+8)*.8f)-16.f,0.f,96.f);
            if(!c.clearField&&c.step>0)c.wind=(v.eye-motion.previous.eye)/c.step;
            memcpy(b.mapped,&c,sizeof(c));
            cmd->SetGraphicsRootConstantBufferView(0,base);
            cmd->IASetVertexBuffers(0,1,&vb);
            static_assert(sizeof(Instance)==64);
            auto objects=reinterpret_cast<Instance*>(b.mapped+instancesOffset);
            auto descriptors=reinterpret_cast<D3D12_RAYTRACING_INSTANCE_DESC*>(b.mapped+descOffset);
            cmd->SetGraphicsRootShaderResourceView(1,base+instancesOffset);
            UINT n=0,numRT=0;
            auto pack=[&](const Batch& batch,bool ray) {
                for(int m=0;m<meshCount;++m) {
                    auto& g=batch.groups[m];
                    if(n+g.size()>capacity)throw std::runtime_error("Exceeded instance budget");
                    if(g.empty())continue;
                    memcpy(objects+n,g.data(),g.size()*sizeof(Instance));
                    if(ray)for(size_t j=0;j<g.size();j++) {
                        auto& a=g[j];
                        if(dot(a.center-v.eye,a.center-v.eye)>70*70||a.alpha<1)continue;
                        D3D12_RAYTRACING_INSTANCE_DESC inst{};
                        float rows[3][4]={{a.x.x,a.y.x,a.z.x,a.center.x},
                            {a.x.y,a.y.y,a.z.y,a.center.y},{a.x.z,a.y.z,a.z.z,a.center.z}};
                        memcpy(inst.Transform,rows,sizeof(rows));
                        inst.InstanceID=n+j;
                        inst.InstanceMask=255;
                        inst.AccelerationStructure=blas[m]->GetGPUVirtualAddress();
                        descriptors[numRT++]=inst;
                    }
                    n+=UINT(g.size());
                }
            };
            pack(world,true);pack(dynamic,true);pack(alpha,false);
            const UINT armFirst=n;
            pack(arm,false);
            D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
            build.Inputs=topInputs(numRT);
            build.Inputs.InstanceDescs=base+descOffset;
            build.DestAccelerationStructureData=tlas->GetGPUVirtualAddress();
            build.ScratchAccelerationStructureData=scratch->GetGPUVirtualAddress();
            uavBarrier(); cmd->BuildRaytracingAccelerationStructure(&build,0,nullptr); uavBarrier();
            cmd->SetGraphicsRootShaderResourceView(2,tlas->GetGPUVirtualAddress());
            bool shattered=f.breaks[0].seed>0;
            if(shattered)simulateDebris(b,base);
            UINT first=0;
            auto drawGroup=[&](const Batch& group,UINT mode) {
                for(int m=0;m<meshCount;m++) {
                    UINT count=UINT(group.groups[m].size());
                    if(!count)continue;
                    UINT values[]={first,mode};
                    cmd->SetGraphicsRoot32BitConstants(4,2,values,0);
                    cmd->DrawInstanced(geo.shapes[m].count,count,geo.shapes[m].offset,0);
                    first+=count;
                }
            };
            auto sunZ=handle(dsv,1),mainZ=handle(dsv,0),scene=handle(rtv,frames);
            barrier(shadow,readState,depthWrite);
            viewport(shadowSize,shadowSize);
            cmd->OMSetRenderTargets(0,nullptr,FALSE,&sunZ);
            cmd->ClearDepthStencilView(sunZ,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr);
            cmd->SetPipelineState(shadowPass.Get());
            drawGroup(world,0);drawGroup(dynamic,0);
            barrier(shadow,depthWrite,readState);
            barrier(hdr,readState,targetState);
            barrier(vectors,computeRead,targetState);
            if(depthReadable)barrier(depth,computeRead,depthWrite);
            viewport(rw,rh);
            // Resolve visibility before tracing diffuse and glossy rays. The
            // hand also occludes the surfaces behind it, even at native 4K.
            cmd->OMSetRenderTargets(0,nullptr,FALSE,&mainZ);
            cmd->ClearDepthStencilView(mainZ,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr);
            cmd->SetPipelineState(prepass.Get());
            first=armFirst;drawGroup(arm,2);
            first=0;drawGroup(world,0);drawGroup(dynamic,0);
            cmd->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,1);
            if(shattered) {
                // Submit visibility before joining the compute queue. Buffers
                // decay to COMMON between ExecuteCommandLists calls, and
                // promote on first read after the cross-queue fence.
                submit();
                DX(queue->Wait(computeFence.Get(),computeSerial));
                DX(cmd->Reset(b.commands.Get(),nullptr));
                cmd->SetGraphicsRootSignature(root.Get());
                cmd->SetDescriptorHeaps(1,hps);
                cmd->SetGraphicsRootDescriptorTable(3,srv->GetGPUDescriptorHandleForHeapStart());
                cmd->SetGraphicsRootConstantBufferView(0,base);
                cmd->SetGraphicsRootShaderResourceView(1,base+instancesOffset);
                cmd->SetGraphicsRootShaderResourceView(2,tlas->GetGPUVirtualAddress());
                cmd->SetGraphicsRootShaderResourceView(5,b.debris->GetGPUVirtualAddress());
                cmd->SetGraphicsRootShaderResourceView(7,base+previousOffset);
                cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                cmd->IASetVertexBuffers(0,1,&vb);
                viewport(rw,rh);
            }
            updateVolume(base,c);
            cmd->OMSetRenderTargets(2,&scene,TRUE,&mainZ);
            cmd->SetPipelineState(sky.Get());cmd->DrawInstanced(3,1,0,0);
            cmd->SetPipelineState(opaque.Get());first=0;
            drawGroup(world,0);drawGroup(dynamic,0);
            if(shattered) {
                cmd->SetPipelineState(chips.Get());
                if(meshCmd)meshCmd->DispatchMesh(10240/4,1,1);
                else cmd->DrawInstanced(24,10240,0,0);
            }
            cmd->SetPipelineState(transparent.Get());drawGroup(alpha,1);
            cmd->SetPipelineState(dust.Get());cmd->DrawInstanced(6,4096,0,0);
            cmd->SetPipelineState(weapon.Get());drawGroup(arm,2);
            cmd->OMSetRenderTargets(0,nullptr,FALSE,nullptr);
            barrier(vectors,targetState,computeRead);
            barrier(depth,depthWrite,computeRead);
            depthReadable=true;
            barrier(hdr,targetState,computeRead);
            if(resolved)barrier(resolved,readState,uavState);
            cmd->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,2);
            reconstructed=streamline.scene(cmd.Get(),v,motion,hdr.Get(),depth.Get(),vectors.Get(),resolved.Get());
            prepareSR=false;
            if(warmup) {
                if(reconstructed)++stats.video.warmups;
                history.invalidate();
            }
            if(resolved)barrier(resolved,uavState,readState);
            barrier(hdr,computeRead,readState);
            // Streamline owns compute bindings during reconstruction. Rebind
            // graphics state explicitly, then tone-map at presentation size.
            cmd->SetDescriptorHeaps(1,hps);
            cmd->SetGraphicsRootSignature(root.Get());
            cmd->SetGraphicsRootConstantBufferView(0,base);
            auto table=srv->GetGPUDescriptorHandleForHeapStart();
            if(reconstructed)table.ptr+=6*device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            cmd->SetGraphicsRootDescriptorTable(3,table);
            cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        } else {
            cmd->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,1);
            cmd->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,2);
        }
        cmd->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,3);
        viewport(w,h);
        if(fg)barrier(hudless,computeRead,targetState);
        else barrier(b.target,D3D12_RESOURCE_STATE_PRESENT,targetState);
        auto output=fg?handle(rtv,frames+2):dest;
        cmd->OMSetRenderTargets(1,&output,FALSE,nullptr);
        if(!ui.cover) {
            cmd->SetPipelineState(film.Get());cmd->DrawInstanced(3,1,0,0);
        } else {
            const float black[4]={0,0,0,1};cmd->ClearRenderTargetView(dest,black,0,nullptr);
        }
        if(fg) {
            barrier(hudless,targetState,D3D12_RESOURCE_STATE_COPY_SOURCE);
            barrier(b.target,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_DEST);
            cmd->CopyResource(b.target.Get(),hudless.Get());
            barrier(b.target,D3D12_RESOURCE_STATE_COPY_DEST,targetState);
            barrier(hudless,D3D12_RESOURCE_STATE_COPY_SOURCE,computeRead);
            cmd->OMSetRenderTargets(1,&dest,FALSE,nullptr);
        }
        auto drawHud=[&] {
            if(ui.vertices.empty())return;
            UINT bytes=UINT(ui.vertices.size()*sizeof(UiVertex));
            if(bytes>2*1024*1024)throw std::runtime_error("Exceeded UI budget");
            constexpr UINT offset=6*1024*1024;
            memcpy(b.mapped+offset,ui.vertices.data(),bytes);
            D3D12_VERTEX_BUFFER_VIEW v{base+offset,bytes,sizeof(UiVertex)};
            cmd->IASetVertexBuffers(0,1,&v);
            cmd->SetPipelineState(hud.Get());
            cmd->DrawInstanced(UINT(ui.vertices.size()),1,0,0);
        };
        drawHud();
        if(fg) {
            auto alphaTarget=handle(rtv,frames+3);
            barrier(overlay,computeRead,targetState);
            cmd->OMSetRenderTargets(1,&alphaTarget,FALSE,nullptr);
            const float clear[4]{};
            cmd->ClearRenderTargetView(alphaTarget,clear,0,nullptr);
            drawHud(); // source-over on transparent black yields premultiplied RGBA
            barrier(overlay,targetState,computeRead);
            streamline.hudless(cmd.Get(),hudless.Get(),overlay.Get());
        }
        Resource back;
        int pitch=(w*4+255)&~255;
        if(!capture.empty()) {
            back=buffer(pitch*h,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
            barrier(b.target,targetState,D3D12_RESOURCE_STATE_COPY_SOURCE);
            D3D12_TEXTURE_COPY_LOCATION src{b.target.Get()},dst{back.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
            dst.PlacedFootprint.Footprint={colorFormat,UINT(w),UINT(h),1,UINT(pitch)};
            cmd->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
            barrier(b.target,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_PRESENT);
        } else barrier(b.target,targetState,D3D12_RESOURCE_STATE_PRESENT);
        cmd->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,4);
        cmd->ResolveQueryData(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,5,b.times.Get(),0);
        submit();
        streamline.presentStart();
        DX(swap->Present(0,flags));
        streamline.presentEnd();
        b.ready=++serial;
        b.sample=f.sample;
        DX(queue->Signal(fence.Get(),serial));
        if(back) { sync(serial);saveImage(capture,back,w,h,pitch); }
        const bool failedSR=(!ui.cover||warmup)&&resolved&&!reconstructed;
        if(failedSR||(generationLoaded&&stats.video.active.multiplier==1)) {
            auto error=stats.video.message;
            auto fallback=stats.video.active;
            if(failedSR)fallback.upscale=Upscale::Native;
            fallback.multiplier=1;
            idle();targets(fallback);
            stats.video.message=error.empty()?"DLSS unavailable. Using native rendering.":error;
        }
    }
};
Renderer::Renderer(HWND hwnd,int width,int height,const PixelData& atlas,FragmentPool& pool,VideoSettings settings) {
    p=std::make_unique<Impl>(hwnd,width,height,atlas,stats,pool,settings);
}
void Renderer::settings(VideoSettings desired) {
    if(desired==stats.video.active)return;
    if(desired.upscale==stats.video.active.upscale&&desired.multiplier==stats.video.active.multiplier) {
        if(stats.video.reflexAvailable)
            stats.video.active.reflex=desired.multiplier>1&&desired.reflex==Reflex::Off?Reflex::On:desired.reflex;
        return;
    }
    p->idle();p->targets(desired);
}
void Renderer::begin(bool capped){p->streamline.begin(capped);}
void Renderer::message(UINT id){p->streamline.message(id);}
void Renderer::resetHistory(){p->history.invalidate();}
Renderer::~Renderer(){ if(p)try { p->idle(); } catch(...){} }
void Renderer::draw(Frame frame,const Batch& world,const Batch& dynamic,const Batch& alpha,
                    const Batch& arm,const Overlay& ui,const std::string& capture) {
    p->draw(frame,world,dynamic,alpha,arm,ui,capture);
}
void Renderer::wait(){p->idle();}
}
