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
        for(int i=0;i<1000&&!g.s.dead;i++)g.step({.move=level==6?0.f:1.f});
        assert(g.s.dead);
        for(int i=0;i<16;i++)g.step({});
        assert(!g.s.dead&&g.s.tick<10&&g.s.level==level);
    }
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
