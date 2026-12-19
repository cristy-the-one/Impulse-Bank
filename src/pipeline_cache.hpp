#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace ib {
namespace pipeline_file {
constexpr char path[]="pipeline-cache.bin";
constexpr size_t limit=64*1024*1024;
struct Header { uint32_t magic,bytes,checksum; };
constexpr uint32_t magic=0x31504249; // IBP1

inline uint32_t checksum(const std::vector<BYTE>& data) {
    uint32_t hash=2166136261u;
    for(BYTE b:data) hash=(hash^b)*16777619u;
    return hash;
}
inline std::vector<BYTE> read() {
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    auto size=file.tellg();
    Header header{};
    if(!file.seekg(0).read(reinterpret_cast<char*>(&header),sizeof(header)) ||
       header.magic!=magic || !header.bytes || header.bytes>limit ||
       size!=std::streamoff(sizeof(header)+header.bytes)) return {};
    std::vector<BYTE> data(header.bytes);
    if(!file.read(reinterpret_cast<char*>(data.data()),header.bytes) ||
       checksum(data)!=header.checksum) return {};
    return data;
}
inline bool write(const std::vector<BYTE>& data) {
    auto temp=std::string(path)+"."+std::to_string(GetCurrentProcessId())+".tmp";
    Header header{magic,uint32_t(data.size()),checksum(data)};
    std::ofstream file(temp,std::ios::binary|std::ios::trunc);
    if(!file) return false;
    file.write(reinterpret_cast<const char*>(&header),sizeof(header));
    file.write(reinterpret_cast<const char*>(data.data()),data.size());
    file.close();
    if(file && MoveFileExA(temp.c_str(),path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileA(temp.c_str());
    return false;
}
}

// Startup only. D3D12 checks adapter and driver compatibility when opening
// the library, then compares each full descriptor (including shader code).
class PipelineCache {
    using Library=Microsoft::WRL::ComPtr<ID3D12PipelineLibrary>;
    using State=Microsoft::WRL::ComPtr<ID3D12PipelineState>;
    struct Entry { std::wstring name; State state; };
    ID3D12Device2* device;
    std::vector<BYTE> blob; // CreatePipelineLibrary borrows this until release.
    Library library;
    std::vector<Entry> ready;
    // D3D12 pipeline streams align the entire type/payload pair to a pointer.
    template<class T> struct alignas(void*) Part {
        D3D12_PIPELINE_STATE_SUBOBJECT_TYPE type;
        T value;
    };
public:
    uint32_t hits{},misses{};
    explicit PipelineCache(ID3D12Device2* dev):device(dev),blob(pipeline_file::read()) {
        if(!blob.empty()) device->CreatePipelineLibrary(blob.data(),blob.size(),IID_PPV_ARGS(&library));
    }

    HRESULT graphics(unsigned pass,const D3D12_GRAPHICS_PIPELINE_STATE_DESC& desc,State& state) {
        auto name=L"graphics"+std::to_wstring(pass);
        if(library && SUCCEEDED(library->LoadGraphicsPipeline(name.c_str(),&desc,IID_PPV_ARGS(&state)))) {
            ++hits;
        } else {
            ++misses;
            HRESULT hr=device->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&state));
            if(FAILED(hr)) return hr;
        }
        ready.push_back({name,state});
        return S_OK;
    }
    HRESULT mesh(const wchar_t* name,const D3D12_GRAPHICS_PIPELINE_STATE_DESC& d,
                 D3D12_SHADER_BYTECODE code,State& state) {
        // Match the instanced path's color, motion and depth state exactly.
        D3D12_RT_FORMAT_ARRAY targets{};
        targets.NumRenderTargets=d.NumRenderTargets;
        for(UINT i=0;i<d.NumRenderTargets;++i)targets.RTFormats[i]=d.RTVFormats[i];
        struct {
            Part<ID3D12RootSignature*> root;
            Part<D3D12_SHADER_BYTECODE> ms,ps;
            // Explicit topology must match the driver's serialized pipeline.
            Part<D3D12_PRIMITIVE_TOPOLOGY_TYPE> topology;
            Part<D3D12_BLEND_DESC> blend;
            Part<D3D12_RASTERIZER_DESC> raster;
            Part<D3D12_DEPTH_STENCIL_DESC> depth;
            Part<D3D12_RT_FORMAT_ARRAY> colors;
            Part<DXGI_FORMAT> depthFormat;
            Part<DXGI_SAMPLE_DESC> samples;
            Part<UINT> mask;
        } stream{
            {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE,d.pRootSignature},
            {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_MS,code},
            {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS,d.PS},
            {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PRIMITIVE_TOPOLOGY,d.PrimitiveTopologyType},
            {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_BLEND,d.BlendState},
            {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RASTERIZER,d.RasterizerState},
            {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL,d.DepthStencilState},
            {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RENDER_TARGET_FORMATS,targets},
            {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL_FORMAT,d.DSVFormat},
            {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_DESC,d.SampleDesc},
            {D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_MASK,d.SampleMask}
        };
        D3D12_PIPELINE_STATE_STREAM_DESC desc{sizeof(stream),&stream};
        Microsoft::WRL::ComPtr<ID3D12PipelineLibrary1> reader;
        if(library && SUCCEEDED(library.As(&reader)) &&
           SUCCEEDED(reader->LoadPipeline(name,&desc,IID_PPV_ARGS(&state)))) {
            ++hits;
        } else {
            HRESULT hr=device->CreatePipelineState(&desc,IID_PPV_ARGS(&state));
            if(FAILED(hr)) return hr;
            ++misses;
        }
        ready.push_back({name,state});
        return S_OK;
    }
    HRESULT compute(const wchar_t* name,const D3D12_COMPUTE_PIPELINE_STATE_DESC& desc,State& state) {
        if(library && SUCCEEDED(library->LoadComputePipeline(name,&desc,IID_PPV_ARGS(&state)))) {
            ++hits;
        } else {
            ++misses;
            HRESULT hr=device->CreateComputePipelineState(&desc,IID_PPV_ARGS(&state));
            if(FAILED(hr)) return hr;
        }
        ready.push_back({name,state});
        return S_OK;
    }
    uint32_t save() const {
        if(!misses) return 0;
        // StorePipeline cannot replace a stale name. Rebuild the complete
        // set, preserving hits, and publish only a fully serialized library.
        Library next;
        if(FAILED(device->CreatePipelineLibrary(nullptr,0,IID_PPV_ARGS(&next)))) return 0;
        for(const auto& item:ready)
            if(FAILED(next->StorePipeline(item.name.c_str(),item.state.Get()))) return 0;
        size_t size=next->GetSerializedSize();
        if(!size || size>pipeline_file::limit) return 0;
        std::vector<BYTE> data(size);
        if(FAILED(next->Serialize(data.data(),size)) || !pipeline_file::write(data)) return 0;
        return uint32_t(ready.size());
    }
};
}
