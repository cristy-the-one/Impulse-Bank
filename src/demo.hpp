#pragma once
#include "game.hpp"

namespace ib {
// The benchmark uses the same press edges and fixed-step simulation as live
// play. It has no way to modify physics, enemy timers or the capacitor.
inline Input demo(const Game& game) {
    const State& s=game.s;
    const Player& p=s.player;
    const Bank& bank=s.bank;
    const float z=p.pos.z;
    Input in{};
    const Body* target=game.catchTarget();
    bool gyro=false, ram=false, courtyard=false;
    const Body* boss=nullptr;
    for (const Body& b:s.bodies) {
        if (!b.active) continue;
        if (b.kind==Kind::Gyro) {
            if (b.home.z>65) gyro=true;
            else courtyard=true;
        }
        if (b.kind==Kind::Ram) ram=true;
        if (b.kind==Kind::Boss) boss=&b;
        if (b.kind==Kind::Wave && z>105) {
            float until=std::hypot(p.pos.x,p.pos.z-b.pos.z)-b.half.x;
            in.jump=until<2.8f && until>1.8f && p.grounded;
        }
    }
    if (z<9) {
        in.grab=target && target->kind==Kind::Block;
        if (bank.power()) {
            in.move=1;
            in.jump=z>=6 && p.grounded;
        }
    } else if (z<51) {
        in.move=1;
        if (courtyard) in.fire=bank.power() && z>34 && p.pos.y<1.45f;
        else if (target && target->kind==Kind::Shard && z<39.5f) in.grab=true;
        else if (bank.mass && bank.age>.2f) in.fire=true;
    } else if (z<65) {
        in.move=z<52.6f || !p.grounded ? 1.f : 0.f;
        in.grab=target && target->kind==Kind::Pendulum && length(target->vel)>7;
        in.vent=bank.power()>0;
    } else if (ram || gyro) {
        in.brake=!p.grounded && p.pos.z>66;
        if (!in.brake) {
            in.grab=target && (target->kind==Kind::Ram || target->kind==Kind::Shell ||
                (!ram && target->kind==Kind::Block));
            in.fire=bank.power() && bank.age>.36f;
        }
    } else if (z<105) {
        in.move=1;
    } else if (boss) {
        in.move=z<109 ? 1.f : (z>110.f ? -1.f : 0.f);
        in.pitch=std::atan2(9-p.eye().y,129-z);
        in.grab=target && target->kind==Kind::Block && !s.hitstop && z>=109;
        in.brake=bank.power() && !(boss->state==2 && bank.age>.28f);
        in.fire=boss->state==2 && bank.age>.28f;
    }
    return in;
}
} // namespace ib
