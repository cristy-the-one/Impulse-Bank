#pragma once
#include <string>
#include <cstdint>
#include <array>

namespace ib {
enum class Upscale { Native, Quality, Balanced };
enum class Reflex { Off, On, Boost };
struct VideoSettings {
    Upscale upscale=Upscale::Native;
    Reflex reflex=Reflex::On;
    int multiplier=1; // 1 off, 2/3 are total presents per rendered frame
    bool operator==(const VideoSettings&) const = default;
};
struct VideoStatus {
    VideoSettings active{Upscale::Native, Reflex::Off, 1};
    bool dlssAvailable{}, reflexAvailable{}, pacing{};
    int maxMultiplier=1, renderWidth{}, renderHeight{}, outputWidth{}, outputHeight{};
    double pcLatencyMs{}; // driver timestamps, never a click-to-photon estimate
    std::array<double,2048> latencyMs{};
    uint64_t latencyCount{};
    std::string message;
    uint64_t evaluations{}, warmups{}, resets{}, sleeps{}, markers{}, cameras{}, presentations{}, fgFrames{};
    uint32_t lastFgStatus{};
};
}
