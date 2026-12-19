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
    return k==Gate || k==Pillar || k==Boss || k==Gyro || k==Ram || k==Hopper || k==Striker;
}

// Decks share the same world coordinates as the architectural models. The
// shaft has one-way landings, so query the highest deck below the player's feet.
constexpr float ends[]={142,62,142,90,29,112,58};
float floorBelow(int level,float z,float y) {
    if(level==0)return floorAt(z);
    if(level==1&&z>8&&z<16)return -50;
    if(level==2&&((z>10&&z<60)||(z>76&&z<126)))return -50;
    if(level==4) {
        for(int i=8;i>=0;--i)
            if(y+.05f>=i*50 && (i%2?z>=18:z<=6))return i*50.f;
        return -50;
    }
    return 0;
}

float catchRadius(const State& s, Kind k) {
    if(s.level==6&&k==Shard)return 6;
    if(k==Lift)return 8;
    if(k==Girder)return 8;
    if (k==Shard) return 1.2f+.4f*float(std::max(0,s.flow-1));
    return k==Shell ? 7.f : 6.4f;
}

bool catchable(const Body& b) {
    if (!b.active || b.stasis>0 || b.friendly || length(b.vel)<1.5f) return false;
    if (b.kind==Ram) return b.state==2;
    if (b.kind==Block) return b.vel.y<0;
    if (b.kind==Lift) return b.vel.y>9;
    if (b.kind==Girder) return b.vel.y<0;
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
        float window=s.level==6?.14f:.045f;
        bool perfect=length(b.pos-b.vel*window-p.eye()) >= catchRadius(s,b.kind);
        bank.impulse=incoming*(perfect ? 1.15f : 1.f);
        bank.perfect=perfect;
        bank.source=b.id;
        bank.mass=b.kind==Shard || (s.level==2 && b.kind==Shell) ? b.mass : 0;
        bank.heat=perfect ? 0 : .04f;
        b.stasis=1.4f;
        if(s.level==1&&b.kind==Block&&b.home.z==12)b.stasis=4;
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
            else if(s.level && !p.grounded && !p.arrested && p.vel.y<-14) {
                // Arrest the engineer's own fall. The remaining impulse can
                // still power a light shot or a short corrective vent.
                float impact=-p.vel.y;
                bank.impulse=-up*(85*impact);
                p.vel.y=0;
                p.arrested=true;
                p.grabTime=0;
                game.events.push_back({Cue::Arrest,p.pos,up,impact});
                chain();
            } else {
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
        if (s.level==2&&shot->kind==Shell) {
            // Compensate for gravity on the return arc to the painted hopper.
            for(const auto& b:s.bodies)if(b.active&&b.kind==Hopper) {
                Vec3 d=b.pos-p.eye();
                if(dot(norm(d),direction)>.985f) {
                    float flight=length(d)/speed;
                    direction=norm(d+up*(gravity*flight*flight*.5f));
                    break;
                }
            }
        }
        shot->vel=direction*speed;
        shot->friendly=true;
        shot->stasis=0;
        shot->timer=0;
        emit(Cue::Fire,*shot,speed,direction);
        if (speed>=60) chain();
        p.fireBuffer=0;
        bank={};
    }

    void counterInject() {
        for(Body& b:s.bodies)if(b.kind==Boss&&b.active) {
            Vec3 clutch=b.pos+Vec3{0,-3,-3},d=clutch-p.eye();
            if(b.state!=2||!bank.perfect||length(d)>45||dot(norm(d),p.aim())<.986f)return;
            game.events.push_back({Cue::Inject,clutch,{0,0,1},bank.power(),Boss,b.id});
            bank={};p.fireBuffer=0;
            ++s.crossings;
            chain();stop(.11f);
            if(--b.hp==0)destroy(b,420,{0,0,1});
            else {
                // The two safety couplings eject the engineer skyward.
                b.state=0;b.timer=4.4f;
                p.vel={0,36,0};p.grounded=false;
                for(auto& q:s.bodies)if(q.kind==Wave||q.kind==Shell)q.active=false;
                game.events.push_back({Cue::Vent,p.pos,up,36});
            }
            return;
        }
    }

    bool strikeVent() {
        int next=s.checkpoint+1;
        if(next>8||p.pos.y<50*next-16||p.pos.y>50*next+19)return false;
        for(Body& b:s.bodies)if(b.kind==Striker&&b.active&&b.tier==next) {
            game.events.push_back({Cue::Vent,p.pos,norm(b.pos-p.pos),42});
            destroy(b,42,norm(b.pos-p.pos));
            float dz=(next%2?23.f:1.f)-p.pos.z;
            float gap=50*next-p.pos.y;
            float vy=std::sqrt(2*gravity*std::max(1.5f,gap+2));
            float flight=(vy+std::sqrt(std::max(0.f,vy*vy-2*gravity*gap)))/gravity;
            p.vel={-p.pos.x/flight,vy,dz/flight};
            p.grounded=false;p.ventBuffer=p.jumpBuffer=p.coyote=0;
            bank={};
            return true;
        }
        return false;
    }

    void operateBank() {
        if(s.level==6&&p.ventBuffer>0&&p.grounded) {
            p.vel={0,13,0};p.grounded=false;
            p.ventBuffer=p.coyote=p.jumpBuffer=0;
            game.events.push_back({Cue::Vent,p.pos,up,13});
            bank={};
            return;
        }
        if (!bank.power()) return;
        if(s.level==6&&p.fireBuffer>0&&p.injectShot) {counterInject();return;}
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
            if(s.level==4&&strikeVent())return;
            // A finite-energy dampener limits launch speed. A 21,600 N s
            // Ram charge gives 28 m/s, while tiny banks stay mass limited.
            float power=bank.power();
            float speed=std::min({42.f,power/85.f,28.f*std::sqrt(power/21600.f)});
            Vec3 launch=forward(p.yaw,std::clamp(.48f+p.pitch*.65f,.4f,1.42f));
            if(s.level==2&&power>70000) {
                speed=40;
                launch=forward(p.yaw,std::clamp(.46f+p.pitch*.25f,.44f,.49f));
            }
            p.vel=launch*speed;
            if(s.level==2&&power>70000&&launch.z>.79f) {
                // Compensate for boarding height. A launch from the top of
                // the bob would otherwise sail past the receiving pier.
                float landing=(s.checkpoint?130.f:64.f)+std::clamp(p.pitch*5.f,-1.f,1.f);
                float time=(landing-p.pos.z)/p.vel.z;
                if(time>1&&time<2)
                    p.vel.y=.5f*gravity*(time+dt)-p.pos.y/time;
            }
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
        bool surfing=bank.power()>3000&&!(s.level==1&&!s.stepped);
        // The mechanical launch shoes hold a loaded engineer at the lip
        // while they line up the first turn or the next 50 m lift.
        if(s.level==2&&bank.power()>70000&&bank.age<1.4f)surfing=false;
        if(s.level==4&&p.grounded&&(in.move<=0||p.pitch<.64f))surfing=false;
        if (length(wish)>0 && !in.brake) {
            float drive=dot(planar,wish);
            Vec3 drift=planar-wish*drive;
            planar+=wish*std::clamp(10-drive,0.f,(p.grounded ? 65 : 28)*dt);
            planar-=limit(drift,(p.grounded ? 21 : 8)*dt);
            if (p.grounded && !surfing && drive>10)
                planar-=wish*std::min(drive-10,52*dt);
        } else {
            float friction=in.brake ? 75.f : (p.grounded ? (surfing ? 24.f : 82.f) : 14.f);
            bool coast=!p.grounded&&!in.brake&&((s.level==2&&length(planar)>25)||
                       (s.level==4&&s.kills>s.checkpoint&&bank.power()==0));
            if(!coast)planar-=limit(planar,friction*dt);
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
            if(s.level==4&&bank.power()>35000) {
                // The magnetic rails guide a steeply aimed lift toward the
                // alternating receiving deck. Looking level still surfs freely.
                float dz=(s.checkpoint%2?10.f:14.f)-p.pos.z;
                if(p.pitch>.64f&&p.aim().z*dz>0&&!in.brake) {
                    float drive=std::clamp(dz*3.f,-14.f,14.f);
                    acceleration.x=(-p.pos.x*2-p.vel.x)*6;
                    acceleration.z=(drive-p.vel.z)*9;
                    acceleration.y=std::max(acceleration.y,70.f);
                }
            }
            p.vel+=acceleration*dt;
        }
        p.vel=limit(p.vel,42);
        p.vel.y-=gravity*dt*(wallRun ? .3f : 1.f);
        if(s.level==4&&s.kills>s.checkpoint&&!p.grounded&&!in.brake) {
            // The receiving brake only pulls horizontally after clearing
            // the lip. Until then the rider stays in the open centre bore.
            float high=p.pos.y-50*(s.checkpoint+1);
            if(high<0)p.vel.z=0;
            else {
                float flight=(p.vel.y+std::sqrt(p.vel.y*p.vel.y+2*gravity*high))/gravity;
                float dz=(s.checkpoint%2?1.f:23.f)-p.pos.z;
                p.vel.z=std::clamp(dz/std::max(.08f,flight),-18.f,18.f);
            }
        }
        Vec3 old=p.pos;
        p.pos+=p.vel*dt;
        auto wall=[](float& x,float& v,float lo,float hi) {
            float bounded=std::clamp(x,lo,hi);
            if (x!=bounded) { x=bounded; v=0; }
        };
        wall(p.pos.x,p.vel.x,-10+radius,10-radius);
        wall(p.pos.z,p.vel.z,-5+radius,ends[s.level]-radius);
        // The atrium's striped safety strip stops an accidental walk into
        // the first shaft. Jumping releases the strip immediately.
        if(s.level==1&&!s.stepped&&p.grounded&&old.z<=8&&p.pos.z>8-radius) {
            p.pos.z=8-radius;p.vel.z=0;
        }
        wall(p.pos.y,p.vel.y,-60,s.level==4?421.f:s.level==6?45.f:23-height);
        if(s.level==4&&old.y<50*(s.checkpoint+1)&&p.pos.y>50*s.checkpoint+25) {
            if(s.checkpoint%2)wall(p.pos.z,p.vel.z,7.8f,29-radius);
            else wall(p.pos.z,p.vel.z,-5+radius,16.2f);
        }
        if (!s.level&&old.z < 65-radius && p.pos.z >= 65-radius && p.pos.y<3) {
            p.pos.z=65-radius-.0001f;
            p.vel.z=0;
        }
        float floor=floorBelow(s.level,p.pos.z,old.y);
        if (!s.level&&p.pos.z>=65-radius && p.pos.y>=3) floor=3;
        if (old.y<-.01f && floor>=0&&s.level!=4) {
            // A player below the far lip collides with its face, never warps up.
            p.pos.z=old.z;
            p.vel.z=0;
            floor=floorBelow(s.level,p.pos.z,old.y);
        }
        // Resolve in order. Each contact can push the player into a solid
        // outside the initial query box, and only the primary pool applies.
        for (size_t i=0;i<primaryCount;++i) {
            Body& b=s.bodies[i];
            if (!b.active || b.friendly || (!solid(b.kind) && b.kind!=Block && b.kind!=Pendulum&&b.kind!=Girder)) continue;
            if(s.level==1&&b.kind==Block&&b.home.z==12&&!b.stasis)continue;
            if(s.level==4&&b.kind==Striker)continue;
            Vec3 d=p.pos-b.pos;
            float x=b.half.x+radius-std::abs(d.x), z=b.half.z+radius-std::abs(d.z);
            if (x<=0 || z<=0 || d.y+height < -b.half.y) continue;
            float top=b.pos.y+b.half.y;
            if(b.kind==Gate&&s.level==1)top=24; // the bulkhead reaches the roof
            if(s.level==2&&b.kind==Pendulum&&old.y>=.7f&&old.y<top&&p.vel.y<9&&std::abs(b.pos.z-b.home.z)<4) {
                // Catch the moving tread on the upswing of a jump.
                p.pos.y=top;p.vel.y=0;
                p.pos+=b.vel*dt;
                floor=p.pos.y;
                continue;
            }
            if (old.y>=top-.09f && p.vel.y<=0) {
                if (b.kind==Pendulum) {
                    // Resolve feet against the moving tread at the end of
                    // the tick so the upswing doesn't cancel a grounded jump.
                    p.pos+=b.vel*dt;
                    top+=b.vel.y*dt;
                }
                floor=std::max(top,floor);
                if(s.level==1&&b.kind==Block&&b.home.z==12&&p.pos.y<=top+.03f)s.stepped=true;
            } else if (p.pos.y<top) {
                if ((b.kind==Ram && b.state==2) || (b.kind==Block && b.vel.y<-4&&s.level!=1)
                    || (b.kind==Girder&&b.vel.y<-4) ||
                    (b.kind==Pendulum && length(b.vel)>5&&s.level!=2)) die(b.kind);
                // Suspended weights act as one-way stepping stones. A
                // block that has landed is solid until the crane resets.
                if ((b.kind==Block && b.state!=1) || b.kind==Pendulum) continue;
                if (x<z) { p.pos.x+=std::copysign(x,d.x); p.vel.x=0; }
                else { p.pos.z+=std::copysign(z,d.z); p.vel.z=0; }
            }
        }
        bool land=p.pos.y<=floor && p.vel.y<=0;
        if (land) {
            p.arrested=false;
            if (!p.grounded && p.vel.y<-3) game.events.push_back({Cue::Land,p.pos,up,-p.vel.y});
            if (p.vel.y<-30 && s.level!=2) die(Block);
            if(!p.grounded&&s.level==2&&floor==0)p.vel.z=std::clamp(p.vel.z,-9.f,9.f);
            p.pos.y=floor;
            p.vel.y=0;
        }
        p.grounded=land;
        if (p.pos.y<-9||(s.level==4&&p.pos.y<s.checkpoint*50-11)) die(Block);
        if(s.level==1&&!s.stepped&&p.pos.z>=16)die(Block);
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
            if(s.level==6) {
                s.finale=dt;
                p.vel={};bank={};
                return;
            }
            s.won=true;
            emit(Cue::Win,enemy,s.time);
        }
    }

    enum class Contact { Absorb, Pierce, Reflect };
    Contact impact(Body& b, Body& shot, float speed) {
        Vec3 dir=norm(shot.vel);
        if (b.kind==Pillar && (speed>60 || speed*shot.mass>5000)) {
            fracture(b,dir,speed);
            return speed>250?Contact::Pierce:Contact::Absorb;
        }
        if(s.level==1&&b.kind==Gate&&s.stepped&&shot.kind==Slug&&speed>250) {
            emit(Cue::Hit,b,speed,dir);b.active=false;
            chain();stop(.11f);return Contact::Absorb;
        }
        bool lethal=false;
        if(b.kind==Hopper)lethal=speed>18||(shot.kind==Shell&&speed>5);
        if(b.kind==Striker&&s.level!=4)lethal=speed>28;
        if (b.kind==Gyro) {
            lethal=speed>250;
            if(s.level) {
                Vec3 d=b.pos-shot.pos;
                Vec3 hit=shot.pos+dir*dot(d,dir)-b.pos;
                lethal=lethal&&length(hit)<.96f;
                if(!lethal) {
                    emit(Cue::Deflect,b,speed,dir);
                    // Outward impulse from the sloped face. Re-enter flight
                    // clear of the expanded slab, losing energy on the plate.
                    Vec3 normal=norm(Vec3{-dir.x,.56f,-dir.z});
                    shot.vel=(dir-normal*(2*dot(dir,normal)))*(.63f*speed);
                    shot.pos=b.pos+norm(shot.vel)*(length(b.half)+length(shot.half)+.1f);
                    return Contact::Reflect;
                }
            }
        }
        if (b.kind==Ram) {
            bool radiator=b.state==3 || dot(dir,forward(b.yaw,0))>.35f;
            lethal=radiator && speed>8;
        }
        if (b.kind==Boss && !s.level && b.state==2 && speed>250) {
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
        return Contact::Absorb;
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
            switch(impact(*target,shot,speed)) {
                case Contact::Absorb:spent(shot);return;
                case Contact::Reflect:return;
                case Contact::Pierce:break;
            }
        }
        shot.pos+=delta;
        if (std::abs(shot.pos.x)>10 || shot.pos.z < -5 || shot.pos.z > ends[s.level] ||
            shot.pos.y>(s.level==4?425:45) || shot.pos.y<floorBelow(s.level,shot.pos.z,shot.pos.y)+shot.half.y) spent(shot);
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
        float ground=floorBelow(s.level,b.pos.z,b.pos.y)+b.half.y;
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
        float ground=floorBelow(s.level,b.pos.z,b.pos.y)+b.half.y;
        if(s.level==1&&b.home.z==12)ground=-6;
        if (b.pos.y<=ground) {
            b.pos.y=ground;
            emit(Cue::Hit,b,-b.vel.y,-up);
            b.vel={};
            b.state=1;
            b.timer=s.level==1?4-std::sqrt(2*(b.home.y-ground)/gravity):1.5f;
        }
    }

    void pendulum(Body& b) {
        if(s.level==2) {
            b.phase+=dt*.81f;
            float a=.82f*std::sin(b.phase);
            b.pos=b.home+Vec3{0,21.4f*(1-std::cos(a)),21.4f*std::sin(a)};
            b.vel=Vec3{0,std::sin(a),std::cos(a)}*(21.4f*.82f*.81f*std::cos(b.phase));
            return;
        }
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
        if (b.pos.y<=floorBelow(s.level,b.pos.z,b.pos.y)+.18f || std::abs(b.pos.x)>10 ||
            b.pos.z < -5 || b.pos.z>ends[s.level] || b.pos.y>45) b.active=false;
    }

    void mortar(Body& b,float speed) {
        Vec3 d=p.eye()-b.pos;
        float travel=std::max(s.level==2?.43f:.22f,std::hypot(d.x,d.z)/speed);
        Vec3 v=d/travel+up*(gravity*travel*.5f);
        if(Body* shell=projectile(Shell,b.pos,v,.28f,55))emit(Cue::Shoot,*shell,length(v),norm(v));
    }

    void sentry(Body& b) {
        Vec3 d=p.eye()-b.pos;
        if(b.kind==Ram) {
            solids.reset();
            if(b.state==2) {
                for(auto& q:s.bodies)if(q.active&&q.kind==Pillar&&
                    sweep(b.pos,b.vel*dt,q.pos,b.half+q.half)!=inf) {
                    fracture(q,norm(b.vel),length(b.vel));b.timer=0;break;
                }
                b.pos+=b.vel*dt;
                if(b.timer<=0||std::abs(b.pos.x)>8.75f||b.pos.z<1||b.pos.z>ends[s.level]-2) {
                    b.vel={};b.timer=2.6f;b.state=3;
                }
                return;
            }
            if(b.state==0&&s.level==1) {
                b.pos.x=b.home.x+std::sin(s.time*.95f)*3;
                b.vel.x=2.85f*std::cos(s.time*.95f);
                d=p.eye()-b.pos;
            }
        }
        if(b.timer>0)return;
        if(b.state==1) {
            b.state=2;
            if(b.kind==Ram) {
                b.timer=1.65f;
                b.vel=forward(b.yaw,0)*18;
                emit(Cue::Shoot,b,18,norm(b.vel));
            } else {
                mortar(b,b.kind==Hopper?28.f:37.f);
                b.timer=b.kind==Hopper?2.45f:2.9f;
            }
            return;
        }
        b.state=0;
        float range=b.kind==Ram?28.f:b.kind==Hopper?43.f:27.f;
        if(length(d)>range||(s.level==1&&p.pos.z<30)||(s.level==2&&p.pos.z<b.pos.z-20))return;
        b.yaw=std::atan2(d.x,d.z);
        b.vel={};
        b.timer=b.kind==Ram?1.12f:.95f;
        b.state=1;
        emit(Cue::Charge,b,b.timer,norm(d));
    }

    void striker(Body& b) {
        b.phase+=dt*(b.state==2?3.7f:1.75f);
        float a=(b.state==2?.92f:.39f)*std::sin(b.phase);
        Vec3 old=b.pos;
        b.pos=b.home+Vec3{8*std::sin(a),8*(1-std::cos(a)),0};
        b.vel=limit((b.pos-old)/dt,26);
        float distance=length(p.eye()-b.pos);
        if(b.state==2&&distance<2.1f)die(Striker);
        if(b.timer>0)return;
        if(b.state==1) {
            b.state=2;b.timer=1.4f;
            emit(Cue::Shoot,b,24,norm(b.vel));
        } else if(b.state==2) {
            b.state=0;b.timer=1.8f;
        } else if(distance<18) {
            b.state=1;b.timer=1.35f;
            emit(Cue::Charge,b,b.timer,norm(p.eye()-b.pos));
        }
    }

    void quake() {
        decay(s.pulse);
        if(s.pulse>0)return;
        s.pulse=4.8f;
        game.events.push_back({Cue::Pulse,p.pos,up,1,Girder});
        for(auto& b:s.bodies)if(b.kind==Pillar&&b.active) {
            fracture(b,norm(p.eye()-b.pos),56);
            break;
        }
        int n=0;
        for(auto& b:s.bodies)if(b.kind==Girder&&!b.friendly&&!b.stasis) {
            b.active=true;b.state=0;b.timer=.8f+n*.46f;
            b.pos=b.home={std::clamp(p.pos.x+(n==1?3.f:n==2?-3.f:0.f),-6.8f,6.8f),
                16,std::clamp(p.pos.z+n*4.f,0.f,110.f)};
            b.vel={};
            ++n;
        }
    }

    void inertia(Body& b) {
        int phase=3-b.hp;
        s.spin+=dt*(1.9f+phase*1.65f+(b.state==1?1.5f:0));
        if(b.state==2&&b.timer<=3.9f&&!b.phase) {
            b.phase=1;
            // Fracture a real pillar, divert its heaviest nearby fragment
            // toward the engineer and preserve its identity through the catch.
            Body* rock=nullptr;
            for(auto& q:s.bodies)if(q.kind==Pillar&&q.active) {
                auto first=primaryCount+(s.breaches%4)*128;
                fracture(q,norm(p.eye()-q.pos),140);
                rock=&s.bodies[first];
                for(size_t j=first;j<first+128;++j)if(s.bodies[j].mass>rock->mass)rock=&s.bodies[j];
                rock->half={.46f,.46f,.46f};
                break;
            }
            if(!rock)rock=projectile(Shell,b.pos-Vec3{0,3,4},{},.52f,260);
            if(rock) {
                float travel=.98f;
                rock->tier=1;
                rock->vel=(p.eye()-rock->pos)/travel+up*(gravity*.5f*travel);
                emit(Cue::Shoot,*rock,length(rock->vel),norm(rock->vel));
            }
        }
        if(b.timer>0)return;
        if(b.state==1) {
            b.state=2;b.timer=6.9f;b.phase=0;
            if(Body* wave=projectile(Wave,{0,0,39},{},0,40000)) {
                wave->phase=14.f+phase*2;
                emit(Cue::Shoot,*wave,wave->phase,{0,0,-1});
            }
        } else {
            b.state=1;b.timer=1.65f-.22f*phase;
            emit(Cue::Charge,b,b.timer,{0,0,-1});
        }
    }

    void machine(Body& b) {
        if(s.level) {sentry(b);return;}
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
        if(s.level==5)quake();
        for (Body& b:s.bodies) {
            if (s.dead || s.won || s.finale) return;
            if (!b.active) continue;
            if (b.stasis>0) {
                decay(b.stasis);
                if(s.level==1&&b.kind==Block&&b.home.z==12)
                    b.pos.y+=std::clamp(.35f-b.pos.y,-30*dt,30*dt);
                if (!b.stasis && b.id==bank.source) bank.mass=0;
                continue;
            }
            if (b.friendly) { fly(b); continue; }
            if (b.kind!=Pendulum) decay(b.timer);
            switch (b.kind) {
                case Block: fallingBlock(b); break;
                case Pendulum: pendulum(b); break;
                case Shard: fragment(b); break;
                case Hopper: case Gyro: case Ram: machine(b); break;
                case Boss: if(s.level==6)inertia(b);else colossus(b); break;
                case Lift: {
                    b.phase+=dt*1.55f;
                    b.pos=b.home+Vec3{2.1f*std::sin(b.phase),5+10*std::sin(b.phase),0};
                    b.vel={3.255f*std::cos(b.phase),15.5f*std::cos(b.phase),0};
                    break;
                }
                case Girder:
                    if(!b.timer&&!b.state) {
                        b.vel.y-=gravity*dt;b.pos+=b.vel*dt;
                        if(b.pos.y<=b.half.y) {
                            emit(Cue::Hit,b,-b.vel.y,-up);
                            b.pos.y=b.half.y;b.vel={};b.state=1;
                        }
                    }
                    break;
                case Striker:striker(b);break;
                case Shell: shell(b); break;
                case Wave: {
                    b.half.x+=(s.level?b.phase:9.5f)*dt;
                    float range=std::hypot(b.pos.x-p.pos.x,b.pos.z-p.pos.z);
                    if ((s.level?p.pos.y<2.05f:p.pos.z>105&&p.pos.y<3.65f) && std::abs(range-b.half.x)<.45f) die(Wave);
                    if (b.half.x>(s.level?55:27)) b.active=false;
                    break;
                }
                case Gate:
                    if(s.level)break;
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
    load(0);
}

void Game::load(int level) {
    events.clear();
    s={};
    s.level=level>=1&&level<=6?level:0;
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
    auto hammer=[&](float x,float z,float delay) {
        place(Block,{x,14,z},{1,1,1},2000).timer=delay;
    };
    auto monolith=[&](float x,float z) {place(Pillar,{x,3,z},{1,3,1},13750);};
    auto rig=[&](float x,float z) {place(Ram,{x,1.15f,z},{1.05f,1.15f,1.5f},1200);};
    auto turret=[&](Kind kind,float x,float z,float delay=0.f) {
        place(kind,{x,1.6f,z},{1.5f,1.6f,1.5f},2100).timer=delay;
    };
    switch(s.level) {
    case 1:
        place(Block,{0,14,12},{1.8f,.85f,1.9f},2000).timer=.55f;
        hammer(-6,4,.2f);hammer(6,4,1.7f);
        hammer(-4,21,.2f);hammer(4,21,1.7f);
        place(Gate,{0,4,30},{10,4,.35f},900);
        rig(0,45);
        break;
    case 2:
        for(float z:{9.f,75.f}) {
            auto& b=place(Pendulum,{0,1.6f,z},{1.3f,1.3f,1.3f},15000);
            b.phase=-1.24f;
        }
        turret(Hopper,3,70);turret(Hopper,-3,135);
        break;
    case 3:
        hammer(-4,4,.2f);hammer(4,4,1.5f);
        hammer(5,42,1.4f);hammer(-4,51,.1f);
        hammer(4,72,.5f);
        monolith(0,22);monolith(-4,32);monolith(4,32);monolith(0,56);
        rig(0,32);turret(Gyro,0,46);
        rig(0,69);turret(Gyro,-4,78);
        break;
    case 4:
        for(int i=0;i<8;i++) {
            auto& lift=place(Lift,{0,50.f*i,i%2?20.f:4.f},{1.65f,1.6f,1.35f},4200);
            lift.tier=i;lift.phase=-2.3f-i*.35f;
            auto& striker=place(Striker,{0,50.f*(i+1)+1.6f,i%2?2.f:22.f},{1,1,1},3600);
            striker.tier=i+1;
        }
        break;
    case 5:
        s.pulse=3;
        for(float z:{32.f,68.f})for(float x:{-6.f,6.f})monolith(x,z);
        // Let the player return the first charge before the shell arrives.
        rig(0,22);turret(Hopper,4,40,.9f);
        place(Striker,{-4,1.6f,44},{1,1,1},3600);
        turret(Gyro,0,60);rig(3,83);
        turret(Hopper,-4,96);
        place(Striker,{4,1.6f,90},{1,1,1},3600);
        turret(Gyro,0,102);
        for(int j=0;j<3;j++)place(Girder,{0,16,0},{3,.36f,.48f},3200).active=false;
        break;
    case 6:
        for(float z:{16.f,30.f})for(float x:{-6.f,6.f})monolith(x,z);
        place(Boss,{0,9,42},{5,9,3},40000).timer=.45f;
        break;
    default:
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
    }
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
    float reach=s.level?8.f:std::max(catchRadius(s,Shell),catchRadius(s,Shard));
    BodyIndex(s).query(Bounds::swept(p.eye(),{reach,reach,reach}),[&](size_t i) {
        const Body& b=s.bodies[i];
        if (!catchable(b)) return;
        if (s.level==2&&b.kind==Pendulum&&std::abs(b.pos.z-b.home.z)>5.5f)return;
        if (s.level==2&&b.kind==Pendulum&&b.home.z>60&&!s.kills)return;
        if (s.level==1&&b.kind==Block&&b.home.z!=12&&s.player.pos.z<16&&std::abs(p.pos.x)<3)return;
        if (s.level==6&&b.kind==Shard&&!b.tier)return;
        Vec3 d=b.pos-p.eye();
        float range=length(d);
        if (range>catchRadius(s,b.kind)) return;
        // A nearby stone can be harvested without pixel hunting. A threat
        // approaching head-on gets priority over incidental falling debris.
        float facing=dot(norm(d),p.aim());
        bool riding=s.level==2&&b.kind==Pendulum&&range<4.2f;
        if (range>2.4f && facing<-.2f&&s.level!=6&&b.kind!=Lift&&b.kind!=Girder&&!riding) return;
        float rank=range-facing*2;
        if (b.kind==Shell || b.kind==Ram) rank-=6;
        if(s.level==6&&b.tier)rank-=12;
        if (rank<score) { score=rank; best=&b; }
    });
    return best;
}

void Game::step(Input in) {
    if (s.won) return;
    if(s.finale>0) {
        s.finale+=dt;
        s.time+=dt;
        if(s.finale>=3.2f) {
            s.won=true;
            events.push_back({Cue::Win,s.player.pos,{},s.time,Boss});
        }
        return;
    }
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
    if(s.finale)return;
    tick.move();
    tick.machines();
    decay(p.grabBuffer);
    decay(p.jumpBuffer);
    decay(p.fireBuffer);
    decay(p.ventBuffer);

    if(s.level) {
        if(s.dead||s.level==6)return;
        int next=s.checkpoint;
        Vec3 spawn{};
        bool enemies=false;
        for(auto& b:s.bodies)if(b.active&&(b.kind==Ram||b.kind==Hopper||b.kind==Striker||b.kind==Gyro||b.kind==Gate))enemies=true;
        if(s.level==4) {
            if(p.grounded&&next<8&&p.pos.y>=50*(next+1)&&s.kills>next) {
                ++next;
                spawn={0,50.f*next,next%2?23.f:1.f};
            }
        } else if(p.grounded) {
            auto mark=[&](int i,float z,float at) {
                if(p.pos.z>=z&&next<i) {next=i;spawn={0,0,at};}
            };
            if(s.level==1&&s.stepped)mark(1,16,17);
            if(s.level==2&&p.pos.y<.1f) {
                mark(1,60,62);mark(2,126,128);s.crossings=next;
            }
            if(s.level==3&&s.kills>=2)mark(1,48,48);
            if(s.level==5&&s.kills>=3)mark(1,50,50);
        }
        if(next>s.checkpoint) {
            s.checkpoint=next;
            events.push_back({Cue::Checkpoint,p.pos,{},float(next)});
            saved=s;
            saved.player={};saved.player.pos=spawn;saved.player.grounded=true;
            if(s.level==4)saved.player.yaw=next%2?pi:0;
            saved.bank={};saved.flow=0;saved.hitstop=saved.flowTime=0;
            for(auto& b:saved.bodies) {
                if(!b.active)continue;
                if(b.kind==Wave||b.kind==Shell||b.kind==Slug||b.kind==Girder)b.active=false;
                if(b.kind==Ram||b.kind==Gyro||b.kind==Hopper||b.kind==Striker) {
                    b.pos=b.home;b.state=0;b.vel={};b.timer=1;b.stasis=0;b.friendly=false;
                }
            }
        }
        constexpr float exits[]={0,56,138,85,0,108};
        if(!enemies&&p.grounded&&(s.level==4?next==8:p.pos.z>=exits[s.level])) {
            s.won=true;
            events.push_back({Cue::Win,p.pos,{},s.time});
        }
        return;
    }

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
