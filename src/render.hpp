#pragma once
#include "scene.hpp"
#include "video.hpp"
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
    VideoStatus video;
    uint32_t psoHits{}, psoMisses{}, psoSaves{};
    std::string adapter;
    double gpuMs{}, peakMiB{};
    std::vector<std::array<double,4>> timings;
    uint32_t asyncDispatches{};
    uint32_t volumeUpdates{};
    bool synced{};
    bool meshShaders{};
};
struct Rupture { Vec3 pos; float age; Vec3 dir; float seed; };
struct Frame {
    View view{};
    float time{}, kick{}, flash{};
    Vec3 point{}, radiance{};
    Rupture breaks[4]{};
    uint32_t sample{}; // one-based benchmark frame, zero during interactive play
    int level{};
};
class Renderer {
public:
    Stats stats;
private:
    struct Impl;
    std::unique_ptr<Impl> p;
public:
    Renderer(HWND hwnd,int width,int height,const PixelData& atlas,FragmentPool& pool,VideoSettings settings={});
    void settings(VideoSettings desired);
    void begin(bool capped);
    void message(UINT id);
    void resetHistory();
    ~Renderer();
    void draw(Frame frame, const Batch& world, const Batch& dynamic, const Batch& transparent,
              const Batch& hand, const Overlay& ui, const std::string& capture = {});
    void wait();
};
}
