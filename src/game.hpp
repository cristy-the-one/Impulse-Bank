#pragma once
#include "math.hpp"
#include <array>
#include <cstddef>
#include <vector>

namespace ib {
constexpr float dt = 1.f / 120.f;
constexpr float eyeHeight = 1.65f;
constexpr std::size_t primaryCount = 128, fragmentCount = 512;
enum class Kind { Block, Pendulum, Pillar, Ram, Gyro, Boss, Shell, Shard, Slug, Wave, Gate,
                  Hopper, Striker, Lift, Girder };
enum class Cue { Catch, Perfect, Fire, Vent, Overheat, Break, Hit, Kill, Jump, Land,
                 Charge, Shoot, Death, Checkpoint, Win, Whiff, Clatter, Pulse, Arrest, Inject, Deflect };
struct Event {
    Cue cue;
    Vec3 pos{}, dir{}; // unit direction
    float value{}; // discharge speed, catch momentum, etc
    Kind kind{};
    uint32_t id{};
};
struct Body {
    Kind kind{};
    Vec3 pos{}, vel{}, half{}; // world center, m/s, axis-aligned half dimensions
    float mass{}, stasis{}, timer{}, yaw{};
    int state{}, hp{};
    uint32_t id{};
    bool active{}, friendly{};
    Vec3 home{}; // drop point / recovery position
    float phase{};
    int tier{};
};
struct Input {
    float side{}, move{}, yaw{}, pitch{}; // WASD axes -1..1 and absolute view radians
    bool jump{}, grab{}, fire{}, vent{}; // button press edges
    bool brake{}, inject{}; // held
};
struct Player {
    Vec3 pos{}, vel{}; // feet
    float yaw{}, pitch{}, coyote{}, grabTime{}, cooldown{}, jumpBuffer{}, grabBuffer{}, fireBuffer{};
    bool grounded{};
    float ventBuffer{};
    bool injectShot{}, arrested{};
    Vec3 eye() const { return pos + Vec3{0,eyeHeight,0}; }
    Vec3 aim() const { return forward(yaw,pitch); }
};
struct Bank {
    Vec3 impulse{};
    float heat{}, age{};
    bool perfect{};
    float mass{}; // captured shard mass, or 0 for standard tungsten
    uint32_t source{}; // tracks the actual frozen body
    float power() const { return length(impulse); }
};
struct State {
    Player player;
    Bank bank;
    std::array<Body, primaryCount + fragmentCount> bodies{};
    uint32_t seed{42}, tick{}, nextId{1};
    float time{}, hitstop{}, flowTime{}, deathTime{};
    int flow{}, checkpoint{}, kills{}, breaches{};
    bool dead{}, won{};
    int level{}, crossings{};
    float pulse{}, finale{}, spin{};
    bool stepped{};
};
// At startup we prepare four banks of 128 heavy fracture sites. The GPU and
// headless builds use the same integer stream, independent of presentation.
struct Fragment {
    Vec3 offset;
    float mass, speed, lift, angle;
    uint32_t seed;
};
using FragmentPool=std::array<Fragment,fragmentCount>;
static_assert(sizeof(Fragment)==32);
FragmentPool fractureSites();
class Game {
public:
    State s;
    FragmentPool fragments;
    std::vector<Event> events; // caller clears once per render
    explicit Game(const FragmentPool& pool=fractureSites());
    void load(int level); // 1..6 campaign, 0 original proving ground
    void restart(); // full
    void retry(); // checkpoint
    void step(Input input);
    const Body* catchTarget() const;
private:
    State initial, saved;
};
static_assert(sizeof(State) < 4*1024*1024);
}
