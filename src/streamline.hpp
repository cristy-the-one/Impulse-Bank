#pragma once
#include "temporal.hpp"
#include "video.hpp"
#include <windows.h>
#include <dxgi1_6.h>
#include <d3d12.h>
#include <memory>

namespace ib {
// SDK-free public surface. All entry points degrade to the native renderer
// when built without Streamline or when the platform rejects a feature.
class Streamline {
    struct Runtime;
    std::unique_ptr<Runtime> rt;
    VideoStatus& status;
public:
    explicit Streamline(VideoStatus& status);
    ~Streamline();
    void attach(ID3D12Device* device, IDXGIFactory2* factory, LUID adapter);
    ID3D12Device* queueDevice(ID3D12Device* native) const;
    IDXGIFactory2* swapFactory(IDXGIFactory2* native) const;
    void generationPlugin(bool load);
    void configure(VideoSettings wanted, int w, int h);
    void releaseTargets();
    void begin(bool capped);
    void message(UINT id);
    void submitStart();
    void presentStart();
    void presentEnd();
    void enableGeneration(bool gameplay);
    bool scene(ID3D12GraphicsCommandList* cmd,const View& view,const temporal::Motion& motion,
               ID3D12Resource* color,ID3D12Resource* depth,ID3D12Resource* vectors,ID3D12Resource* output);
    void hudless(ID3D12GraphicsCommandList* cmd,ID3D12Resource* scene,ID3D12Resource* hud);
};
}
