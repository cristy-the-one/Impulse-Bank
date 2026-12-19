#include "campaign_demo.hpp"
#include <cassert>
#include <cstdio>

using namespace ib;
using enum Kind;
using enum Cue;

struct Run {
    int kills{},breaks{},peakFlow{},hammers{},pendulums{},shells{},shards{},lifts{},girders{};
    int pulses{},waves{},arrests{},injects{},checkpoints{},vents{},ticks{};
    bool operator==(const Run&) const = default;
};

Run play(Game& game) {
    Run run;
    auto& s=game.s;
    for(int tick=0;!s.won&&tick<15000;++tick) {
        game.events.clear();
        auto in=walkthrough(game);
        game.step(in);
        assert(!s.dead);
        assert(std::isfinite(s.player.pos.y));
        assert(s.bank.heat<=1&&s.flow<=4);
        run.peakFlow=std::max(run.peakFlow,s.flow);
        for(auto& e:game.events) {
            if(e.cue==Catch||e.cue==Perfect) {
                run.hammers+=e.kind==Block;
                run.pendulums+=e.kind==Pendulum;
                run.shells+=e.kind==Shell;
                run.shards+=e.kind==Shard;
                run.lifts+=e.kind==Lift;
                run.girders+=e.kind==Girder;
            }
            if(e.cue==Kill) {
                ++run.kills;
                if(e.kind==Gyro)assert(e.value>250);
            }
            run.checkpoints+=e.cue==Checkpoint;
            run.pulses+=e.cue==Pulse;
            run.waves+=e.cue==Shoot&&e.kind==Wave;
            run.vents+=e.cue==Vent;
            run.breaks+=e.cue==Break;
            run.arrests+=e.cue==Arrest;
            run.injects+=e.cue==Inject;
        }
    }
    run.ticks=s.tick;
    assert(s.won&&s.kills==run.kills&&s.breaches==run.breaks);
    switch(s.level) {
        case 1:assert(s.stepped&&run.hammers&&run.kills==1&&s.checkpoint==1);break;
        case 2:assert(run.pendulums>=2&&run.shells>=2&&run.kills==2&&s.crossings==2);break;
        case 3:assert(run.kills==4&&s.breaches>=2&&run.shards&&run.peakFlow==4);break;
        case 4:assert(run.kills==8&&run.lifts==8&&run.vents>=8&&run.checkpoints==8&&s.player.pos.y==400);break;
        case 5:assert(run.kills==8&&run.pulses>=4&&run.girders&&run.breaks==4);break;
        case 6:assert(run.waves==3&&run.injects==3&&run.arrests==2&&run.shards==3&&s.finale>=3.2f);break;
        default:assert(false);
    }
    return run;
}

int main() {
    Game g;
    for(int level=1;level<=6;level++) {
        g.load(level);
        auto run=play(g);
        std::printf("Tier %d   %d ticks, %d machines, %d breaches, %d checkpoints, peak flow %d\n",
            level,run.ticks,run.kills,run.breaks,run.checkpoints,run.peakFlow);
        g.retry();
        assert(g.s.level==level&&g.s.checkpoint==run.checkpoints&&!g.s.dead&&!g.s.won);
        g.restart();
        assert(!g.s.tick&&!g.s.breaches&&!g.s.finale&&!g.s.checkpoint&&g.events.empty());
        auto rerun=play(g);
        assert(run==rerun);
    }
    // A missed crossing and a missed floor-vent both cost the attempt.
    for(int level:{1,2,6}) {
        g.load(level);
        for(int i=0;i<1000&&!g.s.dead;i++)g.step({.move=level==6?0.f:1.f,.jump=level==1&&i==70});
        assert(g.s.dead);
        for(int i=0;i<16;i++)g.step({});
        assert(!g.s.dead&&g.s.tick<10&&g.s.level==level);
    }
    // Even a high vault must stop at the intact bulkhead.
    g.load(1);
    g.s.stepped=true;
    g.s.player.pos={0,10,28};
    g.s.player.vel={0,2,31};
    g.s.player.grounded=false;
    for(int i=0;i<36;++i)g.step({.move=1});
    assert(g.s.player.pos.z<30);

    // Ride the tread facing the next pier, react to the catch cue, then
    // coast through a full 50 m crossing without midair corrections.
    for(int response:{24,36}) {
        g.load(2);
        for(int i=0;i<184;++i)g.step({});
        auto& p=g.s.player;
        for(auto& b:g.s.bodies)if(b.kind==Pendulum&&b.home.z==9)
            p.pos=b.pos+Vec3{0,b.half.y,1};
        for(int i=0;i<response;++i)g.step({});
        assert(p.grounded&&p.pos.y>2&&g.catchTarget()&&g.catchTarget()->kind==Pendulum);
        g.step({.grab=true});
        for(int i=0;i<response;++i)g.step({});
        g.step({.vent=true});
        for(int i=0;i<240&&!g.s.dead&&!g.s.checkpoint;++i)g.step({});
        assert(!g.s.dead&&g.s.checkpoint==1&&p.grounded);
    }

    // Foundry armor reflects a centered shot at the speed threshold and
    // an off-center shot even at maximum speed. A fast central hit kills.
    for(float speed:{250.f,251.f,420.f}) {
        g.load(3);
        auto& slug=g.s.bodies[primaryCount-1];
        slug={.kind=Slug,.pos={speed==420?1.2f:0.f,1.6f,43.5f},.vel={0,0,speed},
              .half={.035f,.035f,.035f},.mass=.15f,.id=900,.active=true,.friendly=true};
        g.step({});
        bool reflected=false;
        for(auto& e:g.events)if(e.cue==Deflect&&e.kind==Gyro)reflected=true;
        if(speed==251)assert(!reflected&&!slug.active&&g.s.kills==1);
        else assert(reflected&&g.s.kills==0&&slug.active&&slug.vel.z<0&&length(slug.vel)<speed);
    }

    // Approach the receiving deck from below, then check a descent
    // across its surface. The brake rail must release above the lip.
    g.load(4);
    auto& rider=g.s.player;
    rider.grounded=false;
    rider.pos={0,46,16.2f};rider.vel={0,20,10};
    g.step({});
    assert(rider.pos.z<=16.2f);
    rider.pos={0,50.02f,19};rider.vel={0,-4,0};
    g.step({});
    assert(rider.grounded&&rider.pos.y==50&&rider.pos.z>=18);

    // Retrying halfway up the first return leg restores both the lift
    // direction and the cleared Striker, leaving the full ascent playable.
    g.load(4);
    for(int i=0;i<1400&&rider.pos.y<75;++i)g.step(walkthrough(g));
    assert(g.s.checkpoint==1&&rider.pos.y>=75);
    g.retry();
    assert(rider.grounded&&rider.pos.y==50&&rider.aim().z<-.99f);
    assert(!g.s.bank.power()&&g.s.kills==1);
    for(int i=0;i<8000&&!g.s.won&&!g.s.dead;++i)g.step(walkthrough(g));
    assert(g.s.won&&g.s.checkpoint==8);

    // The flywheel can only be damaged while exposed, with a perfect
    // bank and a direct, correctly aimed counter-injection.
    for(int scenario=0;scenario<5;scenario++) {
        g.load(6);
        for(auto& b:g.s.bodies)if(b.kind==Boss){b.state=scenario==0?1:2;b.timer=5;}
        g.s.bank.impulse={0,0,12000};
        g.s.bank.perfect=scenario!=1;
        Input action{.yaw=scenario==2?1.f:0.f,.pitch=.11f,.fire=true,.inject=scenario!=3};
        g.step(action);
        action.fire=false;
        for(int j=0;j<20;j++)g.step(action);
        assert(g.s.crossings==(scenario==4?1:0));
    }
    puts("Campaign routes, objectives, rollback, failure recovery and clutch interlocks passed.");
}
