#pragma once

#include <memory>

namespace ib {
class Game;

// Construct and destroy on the render thread. A missing audio endpoint is silent.
class Audio {
public:
    Audio();
    ~Audio();
    bool available() const;
    void update(const Game& game, bool playing, bool muted);
    void reset();
private:
    struct Output;
    std::unique_ptr<Output> output;
};
}
