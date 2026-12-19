#pragma once
#include "game.hpp"

namespace ib {
// Input-only walkthrough shared by tier previews and the campaign regression
// suite. All movement, cooldowns, damage and completion use Game::step.
inline Input walkthrough(const Game& game) {
    using enum Kind;
    const auto& s=game.s;
    auto& p=s.player;
    float z=p.pos.z;
    bool armed=s.bank.power()>0;
    auto catchable=game.catchTarget();
    Input in{};
    const Body *enemy=nullptr,*gate=nullptr,*wave=nullptr;
    auto aim=[&](Vec3 target) {
        Vec3 d=target-p.eye();
        in.yaw=std::atan2(d.x,d.z);
        in.pitch=std::atan2(d.y,std::hypot(d.x,d.z));
    };
    for(auto& b:s.bodies)if(b.active) {
        if(b.kind==Wave)wave=&b;
        if(b.kind==Gate)gate=&b;
        if(b.kind==Ram||b.kind==Gyro||b.kind==Hopper||b.kind==Striker||b.kind==Boss)
            if(!enemy||b.home.z<enemy->home.z)enemy=&b;
    }
    if(s.level==1) {
        if(!s.stepped) {
            in.grab=catchable&&catchable->home.z==12&&z>6;
            in.move=z<6.95f||(armed&&z<11.15f);
            in.jump=armed&&p.grounded&&z>6.2f;
        } else if(z<17) {
            in.move=1;in.jump=p.grounded&&z<15;
        } else if(gate) {
            in.move=z<21;
            in.grab=catchable;
            in.fire=armed;
        } else if(!enemy||z<31)in.move=1;
        else {
            aim(enemy->pos);
            in.grab=catchable&&catchable->kind==Ram;
            in.fire=armed&&s.bank.age>.14f;
            in.brake=true;
        }
    }
    if(s.level==2) {
        const bool atLaunch=s.checkpoint==0||(s.checkpoint==1&&enemy&&enemy->home.z>100);
        if(atLaunch) {
            float edge=s.checkpoint?75.f:9.f;
            in.move=z<edge-1.6f||!p.grounded;
            in.jump=p.grounded&&!armed&&catchable&&catchable->kind==Pendulum&&z>edge-3;
            in.grab=catchable&&catchable->kind==Pendulum&&z>edge-3&&p.pos.y>.65f;
            in.vent=armed;
        } else if(enemy) {
            aim(enemy->pos);in.brake=true;
            in.grab=catchable&&catchable->kind==Shell;
            in.fire=armed&&s.bank.age>.08f;
        } else in.move=1;
    }
    if(s.level==3||s.level==5) {
        if(!enemy) {in.move=1;return in;}
        float dist=length(enemy->pos-p.eye());
        bool waiting=enemy->kind==Ram&&dist<21;
        if(catchable)in.grab=catchable->kind!=Shard||(enemy->kind==Ram&&s.level==3);
        if(s.level==5&&waiting&&catchable&&catchable->kind==Girder&&!s.bank.power())in.grab=false;
        if(armed) {
            if(s.level==5&&enemy->kind==Ram&&enemy->state!=3)
                for(auto& q:s.bodies)if(q.kind==Hopper&&q.active){enemy=&q;break;}
            aim(enemy->pos+enemy->vel*(dist/420.f));
            bool ram=enemy->kind==Ram;
            in.fire=(!ram||enemy->state==3)&&s.bank.age>.11f;
            in.brake=true;
        } else if(waiting) {
            aim(enemy->pos);
            in.brake=true;
        } else if(dist>15)in.move=1;
        else {
            aim(enemy->pos);in.brake=true;
        }
    }
    if(s.level==4) {
        in.yaw=s.checkpoint%2?pi:0;
        in.pitch=armed?1.22f:.25f;
        in.grab=catchable&&catchable->kind==Lift&&catchable->tier==s.checkpoint&&p.grounded;
        in.move=armed;
        in.vent=armed&&p.pos.y>(s.checkpoint+1)*50-12;
    }
    if(s.level==6&&enemy) {
        aim(enemy->pos+Vec3{0,-3,-3});
        if(wave) {
            float until=(std::hypot(wave->pos.x-p.pos.x,wave->pos.z-z)-wave->half.x)/wave->phase;
            in.vent=p.grounded&&until>0&&until<.58f;
        }
        in.grab=catchable||(!p.grounded&&p.vel.y<-15&&p.pos.y<16);
        in.brake=true;
        in.fire=armed&&s.bank.age>.21f;
        in.inject=s.bank.perfect;
    }
    return in;
}
}
