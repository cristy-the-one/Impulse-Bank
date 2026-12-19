#include "render.hpp"
#include "meshes.hpp"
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
static std::vector<char> shader(const char* name) {
    std::string path=std::string("shaders/")+name+".cso";
    std::ifstream in(path,std::ios::binary|std::ios::ate);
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
};
struct BufferedFrame {
    ComPtr<ID3D12CommandAllocator> commands;
    Resource target, memory, times;
    BYTE* mapped{};
    UINT64 ready{};
};
struct Renderer::Impl {
    Stats& stats;
    int w,h;
    ComPtr<IDXGIFactory6> factory;
    ComPtr<IDXGIAdapter3> adapter;
    ComPtr<ID3D12Device5> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12GraphicsCommandList4> cmd;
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
    Resource mesh, shadow, depth, hdr, atlas, art[3], debris, tlas, scratch, blas[meshCount];
    PSO opaque, shadowPass, transparent, weapon, sky, film, hud, fracture, chips, dust;
    D3D12_VERTEX_BUFFER_VIEW vb{};
    std::vector<Resource> staging;
    Impl(HWND hwnd,int width,int height,const PixelData& font,Stats& info,FragmentPool& pool):stats(info),w(width),h(height) {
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
        DX(device->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)));
        DX(queue->GetTimestampFrequency(&frequency));
        D3D12_QUERY_HEAP_DESC query{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,2,0};
        DX(device->CreateQueryHeap(&query,IID_PPV_ARGS(&queries)));
        BOOL tearing=FALSE;
        factory->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,&tearing,sizeof(tearing));
        flags=tearing?DXGI_PRESENT_ALLOW_TEARING:0;
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width=w; desc.Height=h; desc.BufferCount=frames;
        desc.Format=colorFormat; desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.SampleDesc.Count=1; desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.Flags=tearing?DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING:0;
        ComPtr<IDXGISwapChain1> sc;
        DX(factory->CreateSwapChainForHwnd(queue.Get(),hwnd,&desc,nullptr,nullptr,&sc));
        DX(sc.As(&swap));
        factory->MakeWindowAssociation(hwnd,DXGI_MWA_NO_ALT_ENTER);
        DX(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)));
        event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        for(int i=0;i<frames;i++) {
            auto& b=buffers[i];
            DX(swap->GetBuffer(i,IID_PPV_ARGS(&b.target)));
            DX(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&b.commands)));
            b.memory=buffer(8*1024*1024,uploadHeap);
            DX(b.memory->Map(0,nullptr,(void**)&b.mapped));
            b.times=buffer(16,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
        }
        DX(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,buffers[0].commands.Get(),nullptr,IID_PPV_ARGS(&cmd)));
        rtv=heap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV,frames+1);
        dsv=heap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV,2);
        srv=heap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,6);
        for(int i=0;i<frames;i++) device->CreateRenderTargetView(buffers[i].target.Get(),nullptr,handle(rtv,i));
        hdr=texture(w,h,hdrFormat,D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET,readState);
        device->CreateRenderTargetView(hdr.Get(),nullptr,handle(rtv,frames));
        device->CreateShaderResourceView(hdr.Get(),nullptr,handle(srv,1));
        depth=makeDepth(w,h,0);
        shadow=makeDepth(shadowSize,shadowSize,1);
        D3D12_SHADER_RESOURCE_VIEW_DESC s{};
        s.Format=DXGI_FORMAT_R32_FLOAT; s.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        s.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        s.Texture2D.MipLevels=1;
        device->CreateShaderResourceView(shadow.Get(),&s,handle(srv,0));
        loading(hwnd,38);
        atlas=upload(font,2);
        art[0]=upload(loadArt(L"art/01-kinetic-catch-arena.png"),3);
        art[1]=upload(loadArt(L"art/02-railgun-pebble-discharge.png"),4);
        art[2]=upload(loadArt(L"art/03-proving-ground-vista.png"),5);
        loading(hwnd,62);
        pipelines();
        loading(hwnd,87);
        createGeometry();
        syncSites(pool);
        loading(hwnd,100);
        staging.clear();
    }
    // Transfer the heavy sites once during warm-up. Simulation ticks never
    // wait on a readback and subsequent collisions belong entirely to Tier 1.
    void syncSites(FragmentPool& pool) {
        auto code=shader("proxiesCS");
        D3D12_COMPUTE_PIPELINE_STATE_DESC d{};
        d.pRootSignature=root.Get(); d.CS={code.data(),code.size()};
        PSO generate;
        DX(device->CreateComputePipelineState(&d,IID_PPV_ARGS(&generate)));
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
    ~Impl() { if(event) CloseHandle(event); }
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
    void idle() {
        DX(queue->Signal(fence.Get(),++serial));
        sync(serial);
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
        device->CreateShaderResourceView(result.Get(),nullptr,handle(srv,slot));
        staging.push_back(temp);
        return result;
    }
    enum Pass { Surface, Shadow, Alpha, Gun, Sky, Post, UI, Debris, Dust };
    PSO pass(Pass type,const char* vs,const char* ps) {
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
        if(type!=Shadow) {
            d.NumRenderTargets=1;
            d.RTVFormats[0]=(type==Post||type==UI)?colorFormat:hdrFormat;
        }
        if(type!=Post&&type!=UI&&type!=Sky) {
            d.DSVFormat=DXGI_FORMAT_D32_FLOAT;
            d.DepthStencilState.DepthEnable=TRUE;
            d.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS_EQUAL;
            d.DepthStencilState.DepthWriteMask=b.BlendEnable?D3D12_DEPTH_WRITE_MASK_ZERO:D3D12_DEPTH_WRITE_MASK_ALL;
        }
        PSO result;
        check(device->CreateGraphicsPipelineState(&d,IID_PPV_ARGS(&result)),vs);
        return result;
    }
    void pipelines() {
        D3D12_ROOT_PARAMETER params[7]{};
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
        D3D12_ROOT_SIGNATURE_DESC r{7,params,1,&samp,D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
        ComPtr<ID3DBlob> code,msg;
        DX(D3D12SerializeRootSignature(&r,D3D_ROOT_SIGNATURE_VERSION_1,&code,&msg));
        DX(device->CreateRootSignature(0,code->GetBufferPointer(),code->GetBufferSize(),IID_PPV_ARGS(&root)));
        opaque=pass(Surface,"worldVS","surfacePS");
        shadowPass=pass(Shadow,"shadowVS",nullptr);
        transparent=pass(Alpha,"worldVS","surfacePS");
        weapon=pass(Gun,"worldVS","surfacePS");
        sky=pass(Sky,"fullVS","skyPS");
        film=pass(Post,"fullVS","filmPS");
        hud=pass(UI,"hudVS","hudPS");
        chips=pass(Debris,"debrisVS","surfacePS");
        dust=pass(Dust,"dustVS","dustPS");
        D3D12_COMPUTE_PIPELINE_STATE_DESC d{};
        auto cs=shader("fractureCS");
        d.pRootSignature=root.Get(); d.CS={cs.data(),cs.size()};
        DX(device->CreateComputePipelineState(&d,IID_PPV_ARGS(&fracture)));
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
        debris=buffer(10240*128,gpuHeap,uavState);
    }
    void viewport(int x,int y) {
        D3D12_VIEWPORT v{0,0,float(x),float(y),0,1};
        D3D12_RECT rect{0,0,x,y};
        cmd->RSSetViewports(1,&v); cmd->RSSetScissorRects(1,&rect);
    }
    void draw(Frame f,const Batch& world,const Batch& dynamic,const Batch& alpha,const Batch& arm,
              const Overlay& ui,const std::string& capture) {
        UINT idx=swap->GetCurrentBackBufferIndex();
        BufferedFrame& b=buffers[idx];
        sync(b.ready);
        if(b.ready) {
            UINT64* times;
            DX(b.times->Map(0,nullptr,(void**)&times));
            stats.gpuMs=double(times[1]-times[0])*1000/frequency;
            b.times->Unmap(0,nullptr);
        }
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
        if(!ui.cover) {
            auto& v=f.view;
            float t=tanf(v.fov/2);
            Constants c{v.eye,f.time,v.right,t*v.aspect,v.up,t,v.dir,f.kick,
                f.point,f.flash,f.radiance,0.f,float(w),float(h),1.f/w,1.f/h};
            memcpy(c.breaks,f.breaks,sizeof(c.breaks));
            memcpy(b.mapped,&c,sizeof(c));
            cmd->SetGraphicsRootConstantBufferView(0,base);
            cmd->IASetVertexBuffers(0,1,&vb);
            static_assert(sizeof(Instance)==64);
            constexpr UINT instancesOffset=256, descOffset=instancesOffset+capacity*sizeof(Instance);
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
            pack(world,true);pack(dynamic,true);pack(alpha,false);pack(arm,false);
            D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
            build.Inputs=topInputs(numRT);
            build.Inputs.InstanceDescs=base+descOffset;
            build.DestAccelerationStructureData=tlas->GetGPUVirtualAddress();
            build.ScratchAccelerationStructureData=scratch->GetGPUVirtualAddress();
            uavBarrier(); cmd->BuildRaytracingAccelerationStructure(&build,0,nullptr); uavBarrier();
            cmd->SetGraphicsRootShaderResourceView(2,tlas->GetGPUVirtualAddress());
            bool shattered=f.breaks[0].seed>0;
            if(shattered) {
                cmd->SetComputeRootSignature(root.Get());
                cmd->SetComputeRootConstantBufferView(0,base);
                cmd->SetComputeRootUnorderedAccessView(6,debris->GetGPUVirtualAddress());
                cmd->SetPipelineState(fracture.Get());
                cmd->Dispatch(160,1,1);
                barrier(debris,uavState,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
                cmd->SetGraphicsRootShaderResourceView(5,debris->GetGPUVirtualAddress());
            }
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
            viewport(w,h);
            cmd->OMSetRenderTargets(1,&scene,FALSE,nullptr);
            cmd->SetPipelineState(sky.Get());cmd->DrawInstanced(3,1,0,0);
            cmd->OMSetRenderTargets(1,&scene,FALSE,&mainZ);
            cmd->ClearDepthStencilView(mainZ,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr);
            cmd->SetPipelineState(opaque.Get());first=0;
            drawGroup(world,0);drawGroup(dynamic,0);
            if(shattered) {
                cmd->SetPipelineState(chips.Get());cmd->DrawInstanced(24,10240,0,0);
                barrier(debris,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,uavState);
            }
            cmd->SetPipelineState(transparent.Get());drawGroup(alpha,1);
            cmd->SetPipelineState(dust.Get());cmd->DrawInstanced(6,4096,0,0);
            cmd->ClearDepthStencilView(mainZ,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr);
            cmd->SetPipelineState(weapon.Get());drawGroup(arm,2);
            barrier(hdr,targetState,readState);
        }
        barrier(b.target,D3D12_RESOURCE_STATE_PRESENT,targetState);
        viewport(w,h);
        cmd->OMSetRenderTargets(1,&dest,FALSE,nullptr);
        if(!ui.cover) {
            cmd->SetPipelineState(film.Get());cmd->DrawInstanced(3,1,0,0);
        } else {
            const float black[4]={0,0,0,1};cmd->ClearRenderTargetView(dest,black,0,nullptr);
        }
        if(!ui.vertices.empty()) {
            UINT bytes=UINT(ui.vertices.size()*sizeof(UiVertex));
            if(bytes>2*1024*1024)throw std::runtime_error("Exceeded UI budget");
            constexpr UINT offset=6*1024*1024;
            memcpy(b.mapped+offset,ui.vertices.data(),bytes);
            D3D12_VERTEX_BUFFER_VIEW v{base+offset,bytes,sizeof(UiVertex)};
            cmd->IASetVertexBuffers(0,1,&v);
            cmd->SetPipelineState(hud.Get());
            cmd->DrawInstanced(UINT(ui.vertices.size()),1,0,0);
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
        cmd->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,1);
        cmd->ResolveQueryData(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,2,b.times.Get(),0);
        submit();
        DX(swap->Present(0,flags));
        b.ready=++serial;
        DX(queue->Signal(fence.Get(),serial));
        if(back) { sync(serial);saveImage(capture,back,w,h,pitch); }
    }
};
Renderer::Renderer(HWND hwnd,int width,int height,const PixelData& atlas,FragmentPool& pool) {
    p=std::make_unique<Impl>(hwnd,width,height,atlas,stats,pool);
}
Renderer::~Renderer(){ if(p)try { p->idle(); } catch(...){} }
void Renderer::draw(Frame frame,const Batch& world,const Batch& dynamic,const Batch& alpha,
                    const Batch& arm,const Overlay& ui,const std::string& capture) {
    p->draw(frame,world,dynamic,alpha,arm,ui,capture);
}
void Renderer::wait(){p->idle();}
}
