#include "game.hpp"
#include "bvh.hpp"
#include <limits>
#include <optional>

namespace ib {
namespace {
using enum Kind;
constexpr float gravity = 21.f;
constexpr float radius = .36f, height = 1.8f;
constexpr Vec3 up{0,1,0};
constexpr float inf = std::numeric_limits<float>::infinity();

float floorAt(float z) {
    if (z > 9 && z < 34) return -50;
    return z < 65 ? 0.f : 3.f;
}

void decay(float& t) { t = std::max(0.f, t-dt); }

Vec3 limit(Vec3 v, float speed) {
    float n = length(v);
    return n > speed ? v*(speed/n) : v;
}

Vec3 slew(Vec3 impulse, Vec3 aim, bool perfect) {
    float power = length(impulse);
    Vec3 a = norm(impulse);
    constexpr float angle = 3*pi*dt; // 540 degrees per second
    float d = dot(a,aim);
    if (perfect || d >= std::cos(angle)) return aim*power;
    Vec3 tangent = aim - a*d;
    if (length(tangent)<.0001f) tangent = cross(a,std::abs(a.y) > .9f ? Vec3{1,0,0} : up);
    return norm(a*std::cos(angle) + norm(tangent)*std::sin(angle))*power;
}

// Slab intersection with the box expanded by the moving body's half extents.
// Relative displacement also covers a target crossing a shot during one tick.
float sweep(Vec3 from, Vec3 delta, Vec3 center, Vec3 half) {
    float t0=0, t1=1;
    auto axis = [&](float offset, float travel, float extent) {
        if (std::abs(travel) < 1e-7f) return std::abs(offset) <= extent;
        float a = (-extent-offset)/travel, b = (extent-offset)/travel;
        if (a>b) std::swap(a,b);
        t0=std::max(t0,a);
        t1=std::min(t1,b);
        return t0 <= t1;
    };
    Vec3 o = from-center;
    return axis(o.x,delta.x,half.x) && axis(o.y,delta.y,half.y) && axis(o.z,delta.z,half.z) ? t0 : inf;
}

bool solid(Kind k) {
    return k==Gate || k==Pillar || k==Boss || k==Gyro || k==Ram;
}

float catchRadius(const State& s, Kind k) {
    if (k==Shard) return 1.2f+.4f*float(std::max(0,s.flow-1));
    return k==Shell ? 7.f : 6.4f;
}

bool catchable(const Body& b) {
    if (!b.active || b.stasis>0 || b.friendly || length(b.vel)<1.5f) return false;
    if (b.kind==Ram) return b.state==2;
    if (b.kind==Block) return b.vel.y<0;
    return b.kind==Shell || b.kind==Pendulum || b.kind==Shard;
}

void setBody(State& s, Body& b, Kind k, Vec3 pos, Vec3 half, float mass) {
    b = {};
    b.kind=k;
    b.pos=b.home=pos;
    b.half=half;
    b.mass=mass;
    b.id=s.nextId++;
    b.active=true;
    b.hp=k==Boss ? 3 : 1;
    b.yaw=pi;
}

// A tick borrows state. All persistent simulation data, including the RNG,
// buffered inputs and suspended machines, lives in State.
struct Tick {
    Game& game;
    State& s;
    Player& p;
    Bank& bank;
    Input in;
    std::optional<BodyBvh<primaryCount>> solids{};

    // Fit only if a projectile is live. A piercing slug and subsequent shots
    // can share the fit since deactivated targets are skipped at the leaves.
    const BodyBvh<primaryCount>& collisionIndex() {
        if (!solids) solids.emplace(s,dt);
        return *solids;
    }

    void emit(Cue cue, const Body& b, float value, Vec3 dir={}) {
        game.events.push_back({cue,b.pos,dir,value,b.kind,b.id});
    }

    void chain() {
        s.flow = std::min(s.flow+1,4);
        s.flowTime=2.8f;
    }

    void stop(float seconds) { s.hitstop=std::max(s.hitstop,seconds); }

    void die(Kind cause) {
        if (s.dead || s.won) return;
        s.dead=true;
        s.deathTime=.1f;
        game.events.push_back({Cue::Death,p.eye(),{},0,cause});
    }

    Body* projectile(Kind k, Vec3 pos, Vec3 velocity, float size, float mass) {
        for (size_t i=0; i<primaryCount; ++i) {
            Body& b=s.bodies[i];
            // Never reuse a disabled piece of level geometry or a defeated enemy.
            if (b.active || (b.id && b.kind!=Shell && b.kind!=Wave && b.kind!=Slug)) continue;
            setBody(s,b,k,pos,{size,size,size},mass);
            b.vel=velocity;
            return &b;
        }
        return nullptr;
    }

    void arrest(Body& b) {
        Vec3 incoming=b.vel*b.mass;
        // The first 45 ms inside the capture envelope reward contact timing.
        bool perfect=length(b.pos-b.vel*.045f-p.eye()) >= catchRadius(s,b.kind);
        bank.impulse=incoming*(perfect ? 1.15f : 1.f);
        bank.perfect=perfect;
        bank.source=b.id;
        bank.mass=b.kind==Shard ? b.mass : 0;
        bank.heat=perfect ? 0 : .04f;
        b.stasis=1.4f;
        b.vel={};
        if (b.kind==Ram) { b.state=3; b.timer=1.8f; }
        if (!p.grounded && p.vel.y<0) p.vel.y=0;
        p.grabTime=0;
        chain();
        emit(perfect ? Cue::Perfect : Cue::Catch,b,bank.power(),norm(incoming));
        stop(perfect ? .065f : .03f);
    }

    void catchInput() {
        decay(p.cooldown);
        if (p.grabBuffer>0 && !bank.power() && !p.grabTime && !p.cooldown) {
            p.grabTime=.14f;
            p.grabBuffer=0;
        }
        if (p.grabTime>0) {
            if (const Body* target=game.catchTarget()) arrest(s.bodies[target-s.bodies.data()]);
            else {
                decay(p.grabTime);
                if (!p.grabTime) {
                    p.cooldown=.22f;
                    game.events.push_back({Cue::Whiff,p.eye()});
                }
            }
        }
    }

    Body* recipient() {
        Body* best=nullptr;
        float nearest=16;
        constexpr Vec3 shardPad{.25f,.25f,.25f};
        Vec3 ray=p.aim()*16;
        BodyIndex(s).query(Bounds::swept(p.eye(),shardPad,ray),[&](size_t i) {
            Body& b=s.bodies[i];
            if (b.friendly || (b.kind!=Ram && b.kind!=Block &&
                b.kind!=Shard && b.kind!=Shell)) return;
            Vec3 pad=b.kind==Shard ? shardPad : Vec3{};
            float t=sweep(p.eye(),ray,b.pos,b.half+pad)*16;
            if (t<nearest) { best=&b; nearest=t; }
        });
        return best;
    }

    void discharge() {
        Body* shot=p.injectShot ? recipient() : nullptr;
        if (p.injectShot && !shot) return;
        bool injected=shot!=nullptr;
        if (!shot && bank.mass>0) {
            for (Body& b:s.bodies) {
                if (!b.active || b.id!=bank.source || b.stasis<=0) continue;
                // Reuse a captured stone, preserving its actual mass.
                shot=&b;
                break;
            }
        }
        if (!shot) shot=projectile(Slug,p.eye(),{},.035f,.15f);
        if (!shot) return;
        float speed=std::min(420.f,bank.power()/shot->mass);
        Vec3 direction=norm(bank.impulse);
        if (!injected) shot->pos=p.eye();
        shot->vel=direction*speed;
        shot->friendly=true;
        shot->stasis=0;
        shot->timer=0;
        emit(Cue::Fire,*shot,speed,direction);
        if (speed>=60) chain();
        p.fireBuffer=0;
        bank={};
    }

    void operateBank() {
        if (!bank.power()) return;
        if (!in.brake || p.fireBuffer>0) bank.impulse=slew(bank.impulse,p.aim(),bank.perfect);
        bank.age+=dt;
        float load=std::clamp(bank.power()/35000.f,.2f,1.f);
        bank.heat+=dt*load*(1-.35f*float(std::max(s.flow-1,0))/3.f)/4.5f;
        if (bank.heat>=1) {
            Vec3 recoil=-norm(bank.impulse);
            p.vel=recoil*26;
            p.grounded=false;
            BodyIndex(s).query(Bounds::swept(p.eye(),{6,6,6}),[&](size_t i) {
                Body& b=s.bodies[i];
                if (b.kind!=Shard && b.kind!=Shell) return;
                Vec3 d=b.pos-p.eye();
                if (length(d)<6) { b.vel+=norm(d)*(6-length(d))*5; b.stasis=0; }
            });
            game.events.push_back({Cue::Overheat,p.eye(),recoil,26});
            bank={};
            stop(.065f);
        } else if (p.ventBuffer>0) {
            // A finite-energy dampener limits launch speed. A 21,600 N s
            // Ram charge gives 28 m/s, while tiny banks stay mass limited.
            float power=bank.power();
            float speed=std::min({42.f,power/85.f,28.f*std::sqrt(power/21600.f)});
            Vec3 launch=forward(p.yaw,std::clamp(.48f+p.pitch*.65f,.4f,1.42f));
            p.vel=launch*speed;
            p.grounded=false;
            p.ventBuffer=p.jumpBuffer=p.coyote=0;
            game.events.push_back({Cue::Vent,p.pos,launch,speed});
            bank={};
        } else if (p.fireBuffer>0) {
            // Once accepted, a shot waits for the physical slew to finish.
            // In particular a head-on Ram catch needs a full 180 degree turn.
            if (dot(norm(bank.impulse),p.aim())>.9999f) discharge();
            else p.fireBuffer+=dt;
        }
    }

    void move() {
        if (p.grounded) p.coyote=.1f;
        Vec3 wish=limit(forward(p.yaw,0)*in.move+forward(p.yaw+pi/2,0)*in.side,1);
        // A vent or surf has enough tangential speed to run the side wall.
        // Press into it to stay attached and jump to redirect away from it.
        bool wallRun=!p.grounded && !in.brake && std::abs(p.pos.x)>10-radius-.08f
                     && std::abs(p.vel.z)>14 && wish.x*p.pos.x>1;
        if (p.jumpBuffer>0 && (p.coyote>0 || wallRun)) {
            p.vel.y=8.6f;
            if (wallRun) {
                p.vel.x=-std::copysign(8.f,p.pos.x);
                wallRun=false;
            }
            p.coyote=p.jumpBuffer=0;
            p.grounded=false;
            game.events.push_back({Cue::Jump,p.pos,up,p.vel.y});
        }
        decay(p.coyote);
        Vec3 planar{p.vel.x,0,p.vel.z};
        bool surfing=bank.power()>3000;
        if (length(wish)>0 && !in.brake) {
            float drive=dot(planar,wish);
            Vec3 drift=planar-wish*drive;
            planar+=wish*std::clamp(10-drive,0.f,(p.grounded ? 65 : 28)*dt);
            planar-=limit(drift,(p.grounded ? 21 : 8)*dt);
            if (p.grounded && !surfing && drive>10)
                planar-=wish*std::min(drive-10,52*dt);
        } else {
            float friction=in.brake ? 75.f : (p.grounded ? (surfing ? 24.f : 82.f) : 14.f);
            planar-=limit(planar,friction*dt);
        }
        p.vel.x=planar.x;
        p.vel.z=planar.z;
        if (surfing) {
            float drag=.085f*(1+.12f*bank.age*bank.age)*(in.brake ? .2f : 1.f);
            Vec3 acceleration=bank.impulse*(drag/85.f);
            // At surfing speed, forward drive can counter mild downward
            // drag. Looking down a few degrees at the far lip stays viable,
            // while a steep aim still pulls the player out of the air.
            if (!p.grounded && in.move>0 && acceleration.y<0)
                acceleration.y+=std::min({-acceleration.y,7.f,dot(planar,planar)*.012f});
            p.vel+=acceleration*dt;
        }
        p.vel=limit(p.vel,42);
        p.vel.y-=gravity*dt*(wallRun ? .3f : 1.f);
        Vec3 old=p.pos;
        p.pos+=p.vel*dt;
        auto wall=[](float& x,float& v,float lo,float hi) {
            float bounded=std::clamp(x,lo,hi);
            if (x!=bounded) { x=bounded; v=0; }
        };
        wall(p.pos.x,p.vel.x,-10+radius,10-radius);
        wall(p.pos.z,p.vel.z,-5+radius,142-radius);
        wall(p.pos.y,p.vel.y,-60,23-height);
        if (old.z < 65-radius && p.pos.z >= 65-radius && p.pos.y<3) {
            p.pos.z=65-radius-.0001f;
            p.vel.z=0;
        }
        float floor=floorAt(p.pos.z);
        if (p.pos.z>=65-radius && p.pos.y>=3) floor=3;
        if (old.y<-.01f && floor>=0) {
            // A player below the far lip collides with its face, never warps up.
            p.pos.z=old.z;
            p.vel.z=0;
            floor=floorAt(p.pos.z);
        }
        // Resolve in order. Each contact can push the player into a solid
        // outside the initial query box, and only the primary pool applies.
        for (size_t i=0;i<primaryCount;++i) {
            Body& b=s.bodies[i];
            if (!b.active || b.friendly || (!solid(b.kind) && b.kind!=Block && b.kind!=Pendulum)) continue;
            Vec3 d=p.pos-b.pos;
            float x=b.half.x+radius-std::abs(d.x), z=b.half.z+radius-std::abs(d.z);
            if (x<=0 || z<=0 || d.y+height < -b.half.y) continue;
            float top=b.pos.y+b.half.y;
            if (old.y>=top-.09f && p.vel.y<=0) {
                floor=std::max(top,floor);
                if (b.kind==Pendulum) p.pos+=b.vel*dt;
            } else if (p.pos.y<top) {
                if ((b.kind==Ram && b.state==2) || (b.kind==Block && b.vel.y<-4)
                    || (b.kind==Pendulum && length(b.vel)>5)) die(b.kind);
                // Suspended weights act as one-way stepping stones. A
                // block that has landed is solid until the crane resets.
                if ((b.kind==Block && b.state!=1) || b.kind==Pendulum) continue;
                if (x<z) { p.pos.x+=std::copysign(x,d.x); p.vel.x=0; }
                else { p.pos.z+=std::copysign(z,d.z); p.vel.z=0; }
            }
        }
        bool land=p.pos.y<=floor && p.vel.y<=0;
        if (land) {
            if (!p.grounded && p.vel.y<-3) game.events.push_back({Cue::Land,p.pos,up,-p.vel.y});
            if (p.vel.y<-30) die(Block);
            p.pos.y=floor;
            p.vel.y=0;
        }
        p.grounded=land;
        if (p.pos.y<-9) die(Block);
    }

    void fracture(Body& pillar, Vec3 dir, float speed) {
        pillar.active=false;
        size_t first=primaryCount+128*(s.breaches%4);
        ++s.breaches;
        emit(Cue::Break,pillar,speed,dir);
        chain();
        stop(speed>250 ? .11f : .065f);
        for (int i=0;i<128;++i) {
            const auto& site=game.fragments[first-primaryCount+i];
            Vec3 offset=site.offset;
            Body& b=s.bodies[first+i];
            float mass=site.mass, r=.045f*std::cbrt(mass);
            setBody(s,b,Shard,pillar.pos+offset,{r,r*.75f,r*.9f},mass);
            Vec3 outward=norm({offset.x,offset.y*.22f,offset.z});
            b.vel=(outward+dir*.2f)*site.speed+up*site.lift;
            b.yaw=site.angle;
            s.seed=site.seed;
        }
    }

    void destroy(Body& enemy, float speed, Vec3 dir) {
        enemy.active=false;
        ++s.kills;
        chain();
        stop(speed>250 ? .11f : .065f);
        emit(Cue::Kill,enemy,speed,dir);
        if (enemy.kind==Boss) {
            s.won=true;
            emit(Cue::Win,enemy,s.time);
        }
    }

    bool impact(Body& b, const Body& shot, float speed) {
        Vec3 dir=norm(shot.vel);
        if (b.kind==Pillar && (speed>60 || speed*shot.mass>5000)) {
            fracture(b,dir,speed);
            return speed>250;
        }
        bool lethal=false;
        if (b.kind==Gyro) lethal=speed>250;
        if (b.kind==Ram) {
            bool radiator=b.state==3 || dot(dir,forward(b.yaw,0))>.35f;
            lethal=radiator && speed>8;
        }
        if (b.kind==Boss && b.state==2 && speed>250) {
            // With the faceplate open only a hit on the clutch counts.
            Vec3 clutch=b.pos+Vec3{0,-3,-3};
            Vec3 delta=shot.vel*dt;
            Vec3 pad=shot.half+Vec3{2.3f,2.3f,.2f};
            if (sweep(shot.pos,delta,clutch,pad)!=inf) {
                lethal=--b.hp<=0;
                b.state=0;
                b.timer=.5f;
                chain();
                stop(.11f);
            }
        }
        if (lethal) destroy(b,speed,dir);
        else emit(Cue::Hit,b,speed,dir);
        return false;
    }

    void spent(Body& b) {
        if (b.kind==Block) {
            b.pos=b.home;
            b.friendly=false;
            b.timer=1;
            b.vel={};
        } else if (b.kind==Ram) destroy(b,length(b.vel),norm(b.vel));
        else b.active=false;
    }

    void fly(Body& shot) {
        if (shot.kind!=Slug) shot.vel.y-=gravity*dt;
        Vec3 delta=shot.vel*dt;
        float speed=length(shot.vel);
        // Process nearest contacts first. A piercing slug can cross several
        // adjacent fracture volumes and still hit a target on the same step.
        for (;;) {
            Body* target=nullptr;
            float best=inf;
            collisionIndex().query(Bounds::swept(shot.pos,shot.half,delta),[&](size_t i) {
                Body& b=s.bodies[i];
                if (b.friendly || !solid(b.kind)) return;
                float t=sweep(shot.pos,delta-b.vel*dt,b.pos,b.half+shot.half);
                if (t<best) { target=&b; best=t; }
            });
            if (!target) break;
            if (!impact(*target,shot,speed)) { spent(shot); return; }
        }
        shot.pos+=delta;
        if (std::abs(shot.pos.x)>10 || shot.pos.z < -5 || shot.pos.z > 142 ||
            shot.pos.y>25 || shot.pos.y<floorAt(shot.pos.z)+shot.half.y) spent(shot);
    }

    void fragment(Body& b) {
        if (b.state==1) return; // sleeping, still eligible for direct injection
        b.vel.y-=gravity*dt;
        b.pos+=b.vel*dt;
        b.yaw+=length(b.vel)*dt;
        if (std::abs(b.pos.x)>10-b.half.x) {
            b.pos.x=std::copysign(10-b.half.x,b.pos.x);
            b.vel.x*=-.4f;
        }
        if (b.pos.z < -5 || b.pos.z>142 || b.pos.y<-20) { b.active=false; return; }
        float ground=floorAt(b.pos.z)+b.half.y;
        if (b.pos.y <= ground) {
            if (b.vel.y<-2.5f) emit(Cue::Clatter,b,-b.vel.y,up);
            b.pos.y=ground;
            b.vel={b.vel.x*.65f,std::abs(b.vel.y)*.32f,b.vel.z*.65f};
            if (length(b.vel)<.65f) { b.vel={}; b.state=1; }
        }
    }

    void fallingBlock(Body& b) {
        if (b.timer>0) return;
        if (b.state==1) { b.pos=b.home; b.state=0; }
        b.vel.y-=gravity*dt;
        b.pos+=b.vel*dt;
        float ground=floorAt(b.pos.z)+b.half.y;
        if (b.pos.y<=ground) {
            b.pos.y=ground;
            emit(Cue::Hit,b,-b.vel.y,-up);
            b.vel={};
            b.state=1;
            b.timer=1.5f;
        }
    }

    void pendulum(Body& b) {
        constexpr float rope=9.4f, amplitude=.9f;
        b.timer+=dt*9/(rope*amplitude);
        float a=amplitude*std::sin(b.timer);
        b.pos={rope*std::sin(a),11-rope*std::cos(a),58};
        b.vel=Vec3{std::cos(a),std::sin(a),0}*(9*std::cos(b.timer));
    }

    void shell(Body& b) {
        b.vel.y-=gravity*dt;
        Vec3 d=b.vel*dt;
        if (sweep(b.pos,d,p.pos+up*(height/2),b.half+Vec3{radius,height/2,radius})!=inf) {
            b.active=false;
            die(Shell);
            return;
        }
        collisionIndex().query(Bounds::swept(b.pos,b.half,d),[&](size_t i) {
            const Body& other=s.bodies[i];
            if ((other.kind==Pillar || other.kind==Gate) &&
                sweep(b.pos,d,other.pos,other.half+b.half)!=inf) b.active=false;
        });
        if (!b.active) return;
        b.pos+=d;
        if (b.pos.y<=floorAt(b.pos.z)+.18f || std::abs(b.pos.x)>10 ||
            b.pos.z < -5 || b.pos.z>142 || b.pos.y>25) b.active=false;
    }

    void machine(Body& b) {
        // A Ram can start or finish a charge between two projectile slots.
        if (b.kind==Ram) solids.reset();
        Vec3 d=p.eye()-b.pos;
        if (b.state==2 && b.kind==Ram) {
            b.pos+=b.vel*dt;
            if (!b.timer || std::abs(b.pos.x)>8.85f || b.pos.z<66.6f || b.pos.z>103) {
                b.state=3;
                b.timer=2.2f;
                b.vel={};
            }
            return;
        }
        if (b.timer>0) return;
        if (b.state==1) {
            if (b.kind==Ram) {
                b.state=2;
                b.timer=1.4f;
                b.vel=forward(b.yaw,0)*18;
                emit(Cue::Shoot,b,18,norm(b.vel));
            } else {
                b.state=2;
                b.timer=1.75f;
                // Elevate the 45 m/s mortar for the time to the last locked range.
                float range=std::hypot(d.x,d.z);
                float t=std::max(.04f,range/45);
                Vec3 velocity=forward(b.yaw,0)*45+up*(d.y/t+.5f*gravity*t);
                if (Body* shell=projectile(Shell,b.pos,velocity,.18f,35))
                    emit(Cue::Shoot,*shell,length(velocity),norm(velocity));
            }
        } else {
            b.state=0;
            bool near=b.home.z<65 ? (p.pos.z>32 && p.pos.z<65) :
                                    (p.pos.z>64 && p.pos.z<105);
            if (!near || length(d)>26) return;
            b.state=1;
            b.timer=1;
            b.yaw=std::atan2(d.x,d.z);
            emit(Cue::Charge,b,b.timer,norm(d));
        }
    }

    void colossus(Body& b) {
        if (b.timer>0 || p.pos.z<105) return;
        if (b.state==1) {
            b.state=2;
            b.timer=3.4f;
            if (Body* wave=projectile(Wave,{0,3,129},{},0,40000))
                emit(Cue::Shoot,*wave,9.5f,{0,0,-1});
        } else {
            b.state=1;
            b.timer=1.3f;
            emit(Cue::Charge,b,b.timer,{0,0,-1});
        }
    }

    void machines() {
        for (Body& b:s.bodies) {
            if (s.dead || s.won) return;
            if (!b.active) continue;
            if (b.stasis>0) {
                decay(b.stasis);
                if (!b.stasis && b.id==bank.source) bank.mass=0;
                continue;
            }
            if (b.friendly) { fly(b); continue; }
            if (b.kind!=Pendulum) decay(b.timer);
            switch (b.kind) {
                case Block: fallingBlock(b); break;
                case Pendulum: pendulum(b); break;
                case Shard: fragment(b); break;
                case Gyro: case Ram: machine(b); break;
                case Boss: colossus(b); break;
                case Shell: shell(b); break;
                case Wave: {
                    b.half.x+=9.5f*dt;
                    float range=std::hypot(b.pos.x-p.pos.x,b.pos.z-p.pos.z);
                    if (p.pos.z>105 && p.pos.y<3.65f && std::abs(range-b.half.x)<.45f) die(Wave);
                    if (b.half.x>27) b.active=false;
                    break;
                }
                case Gate:
                    b.active=std::any_of(s.bodies.begin(),s.bodies.begin()+primaryCount,
                        [](const Body& other) { return other.active && other.home.z>65 &&
                            (other.kind==Gyro || other.kind==Ram); });
                    break;
                default: break;
            }
        }
    }
};
} // namespace

FragmentPool fractureSites() {
    uint32_t seed=42;
    auto sample=[&] {
        seed^=seed<<13;
        seed^=seed>>17;
        seed^=seed<<5;
        return float(seed>>8)*(1.f/16777216);
    };
    FragmentPool pool;
    for(size_t n=0;n<pool.size();++n) {
        int i=n%128;
        pool[n]={{(float(i%4)+.15f+.7f*sample())*.5f-1,
                  (float(i/16)+.15f+.7f*sample())*.75f-3,
                  (float(i/4%4)+.15f+.7f*sample())*.5f-1},
                 6+34*sample(),6+19*sample(),2+8*sample(),sample()*2*pi,seed};
    }
    return pool;
}

Game::Game(const FragmentPool& pool):fragments(pool) {
    events.reserve(256);
    s.player.grounded=true;
    size_t i=0;
    auto place=[&](Kind kind, Vec3 pos, Vec3 half, float mass)->Body& {
        Body& body=s.bodies[i++];
        setBody(s,body,kind,pos,half,mass);
        return body;
    };
    auto drop=[&](float x,float z,float delay) {
        place(Block,{x,floorAt(z)+12,z},{1,1,1},2500).timer=delay;
    };
    drop(0,5.5f,.35f);
    drop(-5,5,1.55f);
    for (float z:{39.f,73.f,110.f}) { drop(4.5f,z,.15f); drop(-4.5f,z,1.42f); }
    for (Vec3 pos:{Vec3{0,3,43},Vec3{0,6,82},Vec3{6.2f,6,87},Vec3{-6.2f,6,87}})
        place(Pillar,pos,{1,3,1},13750);
    place(Pendulum,{0,1.6f,58},{1.3f,1.3f,1.3f},4000).vel={9,0,0};
    place(Gyro,{0,1.6f,49},{1.3f,1.6f,1.3f},2100);
    place(Ram,{0,4.15f,78},{1.05f,1.15f,1.5f},1200);
    place(Gyro,{0,4.6f,96},{1.3f,1.6f,1.3f},2100);
    place(Gate,{0,9,105},{10,6,.25f},900);
    place(Boss,{0,12,132},{5,9,3},40000);
    initial=saved=s;
}

void Game::restart() {
    events.clear();
    s=saved=initial;
}

void Game::retry() {
    events.clear();
    s=saved;
}

const Body* Game::catchTarget() const {
    if (s.dead || s.won || s.bank.power()>0 || s.player.cooldown>0) return nullptr;
    const Body* best=nullptr;
    float score=inf;
    const Player& p=s.player;
    float reach=std::max(catchRadius(s,Shell),catchRadius(s,Shard));
    BodyIndex(s).query(Bounds::swept(p.eye(),{reach,reach,reach}),[&](size_t i) {
        const Body& b=s.bodies[i];
        if (!catchable(b)) return;
        Vec3 d=b.pos-p.eye();
        float range=length(d);
        if (range>catchRadius(s,b.kind)) return;
        // A nearby stone can be harvested without pixel hunting. A threat
        // approaching head-on gets priority over incidental falling debris.
        float facing=dot(norm(d),p.aim());
        if (range>2.4f && facing<-.2f) return;
        float rank=range-facing*2;
        if (b.kind==Shell || b.kind==Ram) rank-=6;
        if (rank<score) { score=rank; best=&b; }
    });
    return best;
}

void Game::step(Input in) {
    if (s.won) return;
    if (s.dead) {
        decay(s.deathTime);
        if (!s.deathTime) retry();
        return;
    }
    ++s.tick;
    s.time=float(s.tick)*dt;
    Player& p=s.player;
    p.yaw=in.yaw;
    p.pitch=std::clamp(in.pitch,-1.54f,1.54f);
    if (in.grab) p.grabBuffer=.12f;
    if (in.jump) p.jumpBuffer=.12f;
    if (in.fire) { p.fireBuffer=.12f; p.injectShot=in.inject; }
    if (in.vent) p.ventBuffer=.12f;
    if (s.hitstop>0) { decay(s.hitstop); return; }
    decay(s.flowTime);
    if (s.flowTime<=0) s.flow=0;
    Tick tick{*this,s,p,s.bank,in};
    tick.catchInput();
    tick.operateBank();
    tick.move();
    tick.machines();
    decay(p.grabBuffer);
    decay(p.jumpBuffer);
    decay(p.fireBuffer);
    decay(p.ventBuffer);

    int zone=p.pos.z>=105 ? 3 : p.pos.z>=65 ? 2 : p.pos.z>=34 ? 1 : 0;
    if (zone>s.checkpoint && p.grounded && !s.dead && !s.won) {
        s.checkpoint=zone;
        events.push_back({Cue::Checkpoint,p.pos,{},float(zone)});
        // Normalize the respawn pose and remove live projectiles so a
        // checkpoint can't trap the player in a repeated lethal collision.
        saved=s;
        saved.player={};
        saved.player.grounded=true;
        saved.player.pos={0,zone==1 ? 0.f : 3.f,zone==1 ? 35.f : zone==2 ? 67.f : 107.f};
        for (Body& b:saved.bodies) {
            if (!b.active) continue;
            if (b.kind==Wave || b.kind==Shell || b.kind==Slug) b.active=false;
            if (b.kind==Gyro || b.kind==Ram || b.kind==Boss) {
                b.pos=b.home;
                b.vel={};
                b.state=0;
                b.stasis=0;
                b.timer=.4f;
                b.friendly=false;
            }
        }
    }
}
} // namespace ib
