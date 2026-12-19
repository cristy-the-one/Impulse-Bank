#include "demo.hpp"
#include "bvh.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>

namespace {
using namespace ib;

bool near(float a, float b, float tolerance=.001f) { return std::abs(a-b)<tolerance; }

const Event* event(const Game& g, Cue cue) {
    for (const Event& e:g.events) if (e.cue==cue) return &e;
    return nullptr;
}

void run(Game& g, int frames, Input in={}) {
    for (int i=0;i<frames;++i) g.step(in);
}

void captureTiming() {
    Game g;
    g.step({.grab=true});
    run(g,15);
    assert(g.s.player.grabTime>0 && !g.s.player.cooldown);
    g.step({});
    assert(!g.s.player.grabTime && near(g.s.player.cooldown,.22f));
    assert(event(g,Cue::Whiff));
    run(g,27);
    assert(!g.s.player.cooldown);

    while (g.s.tick<200 && !g.catchTarget()) g.step({});
    const Body* b=g.catchTarget();
    assert(b && b->kind==Kind::Block);
    float momentum=b->mass*length(b->vel);
    g.step({.grab=true});
    assert(near(g.s.bank.power(),momentum*1.15f,.01f));
    assert(g.s.bank.perfect && g.s.bank.heat<.002f && near(g.s.hitstop,.065f));
    assert(near(length(b->vel),0) && near(b->stasis,1.4f,dt+.001f));
    g.step({.fire=true});
    assert(g.s.player.fireBuffer>0 && !event(g,Cue::Fire));
    run(g,8);
    assert(event(g,Cue::Fire) && near(event(g,Cue::Fire)->value,420));
    assert(!g.s.bank.power());
    run(g,210);
    assert(b->vel.y<0 && !b->stasis);

    g.restart();
    run(g,151);
    b=g.catchTarget();
    assert(b && b->kind==Kind::Block);
    momentum=b->mass*length(b->vel);
    g.step({.grab=true});
    assert(!g.s.bank.perfect && near(g.s.bank.power(),momentum,.01f));
    assert(near(norm(g.s.bank.impulse).z,std::sin(3*pi*dt)));
    g.step({.fire=true});
    run(g,30);
    assert(event(g,Cue::Fire) && event(g,Cue::Fire)->dir.z>.999f);
}

void movement() {
    Game g;
    g.s.player.pos.z=8.99f;
    g.s.player.vel.z=10;
    run(g,8,{.move=1});
    assert(!g.s.player.grounded);
    g.step({.move=1,.jump=true});
    assert(g.s.player.vel.y>0);
    g.restart();
    g.s.player.pos={0,.25f,0};
    g.s.player.vel.y=-4;
    g.s.player.grounded=false;
    g.step({.jump=true});
    run(g,8);
    assert(g.s.player.vel.y>0 && event(g,Cue::Jump));
    g.restart();
    g.s.bank.impulse={0,0,21600};
    g.step({.vent=true});
    assert(near(event(g,Cue::Vent)->value,28));
    assert(g.s.player.vel.y>10 && !g.s.player.grounded);
    g.restart();
    g.s.bank.impulse={0,0,100000};
    g.step({.vent=true});
    assert(near(event(g,Cue::Vent)->value,42));
    g.restart();
    g.s.bank.impulse={0,0,35000};
    run(g,539,{.brake=true});
    assert(g.s.bank.heat>.99f && !event(g,Cue::Overheat));
    run(g,2,{.brake=true});
    assert(!g.s.bank.power() && event(g,Cue::Overheat) && g.s.player.vel.z<0);
    g.restart();
    g.s.player.pos={9.64f,2,15};
    g.s.player.grounded=false;
    g.s.player.vel.z=20;
    run(g,12,{.side=1,.move=1});
    assert(g.s.player.vel.y>-1);
    g.step({.side=1,.move=1,.jump=true});
    assert(g.s.player.vel.x<-6 && g.s.player.vel.y>7);
    g.restart();
    g.s.player.pos={0,-10,20};
    g.step({});
    assert(g.s.dead && event(g,Cue::Death));
    run(g,16);
    assert(!g.s.dead && length(g.s.player.pos)==0);
}

void collisions() {
    Game g;
    // Both the front and back faces of this plate lie between adjacent
    // positions of the 420 m/s slug. A point sample would miss it entirely.
    Body& plate=g.s.bodies[0];
    plate.kind=Kind::Pillar;
    plate.pos={0,3,1.17f};
    plate.half={1,3,.005f};
    g.s.bank.impulse={0,0,35000};
    g.step({.fire=true});
    assert(!plate.active && g.s.breaches==1);
    assert(event(g,Cue::Break) && event(g,Cue::Break)->value==420);

    g.restart();
    Body& target=g.s.bodies[0];
    target.pos={0,1.65f,3};
    target.mass=900;
    g.s.bank.impulse={0,0,36000};
    g.step({.fire=true,.inject=true});
    assert(event(g,Cue::Fire)->id==target.id && near(event(g,Cue::Fire)->value,40));
    assert(target.friendly && target.pos.z>3);

    // At and below 250 m/s the Sentinel's plate stops the shot. Just above
    // it the same projectile can breach the core.
    g.restart();
    target.kind=Kind::Gyro;
    target.pos={0,1.65f,3};
    g.s.bank.impulse={0,0,37.5f};
    g.step({.fire=true});
    run(g,3);
    assert(target.active && event(g,Cue::Hit) && !event(g,Cue::Kill));
    g.s.bank.impulse={0,0,37.65f};
    g.step({.fire=true});
    run(g,3);
    assert(!target.active && event(g,Cue::Kill));
}

void hierarchy() {
    State s;
    for (size_t i=0;i<s.bodies.size();++i) {
        Body& b=s.bodies[i];
        b.kind=i<primaryCount ? Kind::Block : Kind::Shard;
        b.active=i>=primaryCount || i%3!=0;
        b.pos={float(i%17)-8,float(i%11),float(i)*.2f};
        b.vel={i%2 ? 420.f : -420.f,float(i%7)*7,-120};
        b.half={.01f,.25f,.2f};
    }
    // Compare the filtered candidates to a direct scan of all 640 slots.
    // A broad-phase leaf can contain additional bodies but must never omit
    // an overlap, duplicate a slot, or change the order of the matches.
    for (float horizon:{0.f,dt}) {
        BodyIndex index(s,horizon);
        for (const Body& target:s.bodies) {
            Vec3 center=target.pos+target.vel*horizon;
            Bounds box{center-Vec3{.1f,1,2},center+Vec3{.1f,1,2}};
            auto overlaps=[&](const Body& b) {
                Vec3 end=b.pos+b.vel*horizon;
                auto axis=[](float a,float b,float r,float lo,float hi) {
                    return !(a+r<lo && b+r<lo) && !(a-r>hi && b-r>hi);
                };
                return b.active && axis(b.pos.x,end.x,b.half.x,box.lo.x,box.hi.x)
                       && axis(b.pos.y,end.y,b.half.y,box.lo.y,box.hi.y)
                       && axis(b.pos.z,end.z,b.half.z,box.lo.z,box.hi.z);
            };
            std::vector<size_t> expected,actual;
            for (size_t i=0;i<s.bodies.size();++i)
                if (overlaps(s.bodies[i])) expected.push_back(i);
            size_t candidates=0;
            index.query(box,[&](size_t i) {
                ++candidates;
                assert(s.bodies[i].active);
                if (overlaps(s.bodies[i])) actual.push_back(i);
            });
            assert(actual==expected && candidates<primaryCount);
        }
    }
}

void proxyQueries() {
    Game g;
    g.s.bodies={};
    g.s.player.pos={0,0,35};
    Body& first=g.s.bodies[primaryCount];
    Body& last=g.s.bodies.back();
    first={.kind=Kind::Shard,.pos={0,eyeHeight,36},.vel={0,0,-3},
           .half={.1f,.1f,.1f},.mass=10,.id=901,.active=true};
    last=first;
    last.id=800; // same position, lower ID, later slot
    assert(g.catchTarget()==&first);
    first.pos.z=90;
    assert(g.catchTarget()==&last);
    first.pos=last.pos;
    g.step({});
    assert(g.s.checkpoint==1 && g.catchTarget()==&first);
    g.s.bank.impulse={0,0,100};
    g.step({.fire=true,.inject=true});
    const Event* fired=event(g,Cue::Fire);
    assert(first.friendly && !last.friendly && fired && fired->id==first.id);
    last.active=false;
    assert(!g.catchTarget());
    g.retry();
    assert(last.active && !first.friendly && g.catchTarget()==&first);
    first.stasis=last.stasis=1;
    last.pos=g.s.player.eye()+Vec3{0,0,6};
    g.s.bank.impulse={0,0,35000};
    g.s.bank.heat=.9999f;
    g.step({});
    assert(event(g,Cue::Overheat) && first.stasis==0 && first.vel.z>0 && last.stasis>0);
    g.restart();
    assert(!g.catchTarget() && !first.active && !last.active);
}

void movingContacts() {
    Game g;
    auto& bodies=g.s.bodies;
    bodies={};
    Body shot{.kind=Kind::Slug,.pos={0,2,0},.vel={0,0,420},.half={.005f,.005f,.005f},
              .mass=.15f,.id=900,.active=true,.friendly=true};
    // A target crosses the slug path within one tick, with neither endpoint
    // inside the shot's swept box. Equal-time plates break in slot order.
    bodies[0]=shot;
    bodies[32]={.kind=Kind::Pillar,.pos={0,2,1},.half={.1f,.1f,.005f},.id=800,.active=true};
    bodies[48]=bodies[32];
    bodies[48].id=700;
    bodies[96]={.kind=Kind::Gyro,.pos={-1.75f,2,1.75f},.vel={420,0,0},
                .half={.01f,.01f,.01f},.id=500,.active=true};
    g.step({});
    assert(g.s.breaches==2 && !bodies[96].active && g.s.kills==1);
    assert(g.events.size()>=3 && g.events[0].id==800 && g.events[1].id==700 && g.events[2].id==500);

    // The first shot fits the tree. A charge starts before the second shot,
    // so the Ram's new motion must be included in that shot's query.
    g.restart();
    bodies={};
    bodies[0]=shot;
    bodies[32]={.kind=Kind::Ram,.pos={-.075f,5,70},.half={.005f,.005f,.005f},
                .yaw=pi/2,.state=1,.id=600,.active=true};
    bodies[64]=shot;
    bodies[64].id=901;
    bodies[64].pos={0,5,68.25f};
    g.step({});
    assert(bodies[0].active && !bodies[64].active && event(g,Cue::Hit));
    assert(event(g,Cue::Hit)->id==600);
}

void shardCounterattack() {
    // Branch off the normal route after catching the charging Ram. Only
    // player inputs are used. Strafe to shoot past the Ram, fracture the
    // pillar behind it, then turn a falling chunk back into its radiator.
    Game g;
    const State& s=g.s;
    const auto rig=std::find_if(s.bodies.begin(),s.bodies.end(),
                                [](const Body& b){ return b.kind==Kind::Ram; });
    assert(rig!=s.bodies.end());
    for (int i=0;i<800 && s.bank.source!=rig->id;++i) g.step(demo(g));
    assert(s.bank.source==rig->id && rig->stasis>0);
    g.events.clear();
    const Vec3& pos=s.player.pos;
    for (int i=0;i<100 && s.breaches<2;++i) {
        Input in{};
        in.side=pos.x<2.8f ? 1.f : 0.f;
        in.move=pos.x>2 ? 1.f : 0.f;
        in.yaw=std::atan2(.7f-pos.x,82-pos.z);
        in.fire=pos.x>2.75f && s.bank.power()>0;
        g.step(in);
    }
    assert(s.breaches==2 && rig->active);
    g.events.clear();
    for (int i=0;i<120 && !s.bank.mass;++i) {
        Input in{.move=1,.yaw=std::atan2(-pos.x,82-pos.z)};
        const Body* b=g.catchTarget();
        in.grab=b && b->kind==Kind::Shard && length(b->vel)>9 && b->pos.y>3.5f;
        g.step(in);
    }
    assert(s.bank.mass>0 && s.bank.mass<=40);
    uint32_t id=s.bank.source;
    float speed=s.bank.power()/s.bank.mass;
    float aim=std::atan2(-pos.x,rig->pos.z-pos.z);
    g.step({.yaw=aim,.fire=true,.brake=true});
    run(g,90,{.yaw=aim,.brake=true});
    const Event* shot=event(g,Cue::Fire);
    assert(shot && shot->kind==Kind::Shard && shot->id==id && near(shot->value,speed));
    assert(!rig->active && event(g,Cue::Kill) && event(g,Cue::Kill)->id==rig->id);
    std::printf("Shard %u fired at %.1f m/s destroyed the Ram-Rig\n",id,speed);
}

void surfTolerance() {
    // Allow time to react to the catch, plus some camera error and late
    // jumps after stepping off the ledge. Each route must actually land.
    for (int grab:{124,140,151,160}) for (float edge:{5.f,8.f,10.f})
        for (float pitch:{-.15f,0.f,.1f}) {
            Game g;
            bool jumped=false;
            for (int t=0;t<500 && !g.s.checkpoint && !g.s.dead;++t) {
                Input in{.yaw=.2f,.pitch=pitch};
                in.grab=t==grab;
                in.move=g.s.bank.age>.28f ? 1.f : 0.f;
                in.jump=!jumped && g.s.player.pos.z>=edge;
                jumped|=in.jump;
                g.step(in);
            }
            assert(jumped && g.s.checkpoint==1 && g.s.player.grounded);
        }
}

void playthrough() {
    Game game;
    std::vector<Input> recording;
    int shots=0, contacts=0, checkpoints=0;
    bool crossed=false, caught=false, firedShard=false, heardVault=false;
    std::vector<Event> log;
    while (!game.s.won && recording.size()<3600) {
        recording.push_back(demo(game));
        game.events.clear();
        game.step(recording.back());
        const State& s=game.s;
        assert(!s.dead);
        if (s.player.pos.z>9 && s.player.pos.z<34) {
            assert(!s.player.grounded && s.bank.power()>3000);
            crossed=true;
        }
        for (const Event& e:game.events) {
            log.push_back(e);
            if (e.cue==Cue::Checkpoint) ++checkpoints;
            if ((e.cue==Cue::Catch || e.cue==Cue::Perfect) && e.kind==Kind::Block) caught=true;
            if (e.cue==Cue::Fire && e.kind==Kind::Slug) ++shots;
            if (e.cue==Cue::Fire && e.kind==Kind::Shard) firedShard=true;
            if (e.cue==Cue::Vent) heardVault=true;
            if (e.cue==Cue::Hit && e.kind==Kind::Boss) ++contacts;
            if (e.cue==Cue::Kill && s.kills==1) {
                assert(caught && crossed && shots==1 && s.breaches==1);
                assert(e.kind==Kind::Gyro && s.flow==4 && s.flowTime>0);
            }
        }
    }
    assert(game.s.won && game.s.kills==4 && game.s.breaches>=2);
    assert(contacts==2 && checkpoints==3 && heardVault && firedShard);
    State finish=game.s;
    std::printf("Playthrough: %.3f s, %d kills, %d breaches, %zu ticks\n",
                finish.time,finish.kills,finish.breaches,recording.size());
    game.retry();
    assert(!game.s.won && game.s.checkpoint==3 && game.s.player.grounded);
    game.restart();
    assert(!game.s.checkpoint && !game.s.tick && !game.s.kills && !game.s.breaches);
    for (Input frame:recording) game.step(frame);
    assert(game.s.won && game.s.seed==finish.seed && game.events.size()==log.size());
    for (size_t i=0;i<log.size();++i) {
        const Event& a=game.events[i];
        const Event& b=log[i];
        assert(a.cue==b.cue && a.id==b.id && a.value==b.value);
        assert(length(a.pos-b.pos)==0 && length(a.dir-b.dir)==0);
    }
    for (size_t i=0;i<finish.bodies.size();++i) {
        const Body& a=game.s.bodies[i];
        const Body& b=finish.bodies[i];
        assert(a.id==b.id && a.active==b.active && a.state==b.state);
        assert(length(a.pos-b.pos)==0 && length(a.vel-b.vel)==0);
    }
    using namespace std::chrono;
    double peak=0;
    for (int i=0;i<1000;++i) {
        auto start=steady_clock::now();
        game.restart();
        peak=std::max(peak,duration<double,std::milli>(steady_clock::now()-start).count());
    }
    std::printf("Simulation snapshot: %zu bytes, peak of 1000 restarts %.4f ms\n",sizeof(State),peak);
    assert(peak<150);
}
} // namespace

int main() {
    captureTiming();
    movement();
    collisions();
    hierarchy();
    proxyQueries();
    movingContacts();
    surfTolerance();
    shardCounterattack();
    playthrough();
}
