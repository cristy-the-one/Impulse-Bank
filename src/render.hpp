#pragma once
#include "scene.hpp"
#include <memory>
#include <string>
#include <windows.h>

namespace ib {
void loading(HWND window,int percent);
struct PixelData {
    int w{},h{};
    std::vector<uint32_t> rgba;
};
struct UiVertex { float x,y,u,v; uint32_t color, tex; };
struct Overlay {
    std::vector<UiVertex> vertices;
    bool cover{};
};
struct Stats {
    std::string adapter;
    double gpuMs{}, peakMiB{};
    bool synced{};
};
struct Rupture { Vec3 pos; float age; Vec3 dir; float seed; };
struct Frame {
    View view{};
    float time{}, kick{}, flash{};
    Vec3 point{}, radiance{};
    Rupture breaks[4]{};
};
class Renderer {
    struct Impl;
    std::unique_ptr<Impl> p;
public:
    Stats stats;
    Renderer(HWND hwnd,int width,int height,const PixelData& atlas,FragmentPool& pool);
    ~Renderer();
    void draw(Frame frame, const Batch& world, const Batch& dynamic, const Batch& transparent,
              const Batch& hand, const Overlay& ui, const std::string& capture = {});
    void wait();
};
}
