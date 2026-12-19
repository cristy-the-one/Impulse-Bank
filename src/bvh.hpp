#pragma once
#include "game.hpp"
#include <limits>

namespace ib {
struct Bounds {
    static constexpr float limit=std::numeric_limits<float>::max();
    Vec3 lo{limit,limit,limit}, hi{-limit,-limit,-limit};

    void include(const Bounds& b) {
        lo={std::min(lo.x,b.lo.x),std::min(lo.y,b.lo.y),std::min(lo.z,b.lo.z)};
        hi={std::max(hi.x,b.hi.x),std::max(hi.y,b.hi.y),std::max(hi.z,b.hi.z)};
    }

    bool overlaps(const Bounds& b) const {
        return lo.x<=b.hi.x && hi.x>=b.lo.x && lo.y<=b.hi.y && hi.y>=b.lo.y &&
               lo.z<=b.hi.z && hi.z>=b.lo.z;
    }

    static Bounds swept(Vec3 pos, Vec3 half, Vec3 delta={}) {
        Vec3 end=pos+delta;
        return {{std::min(pos.x,end.x)-half.x,std::min(pos.y,end.y)-half.y,std::min(pos.z,end.z)-half.z},
                {std::max(pos.x,end.x)+half.x,std::max(pos.y,end.y)+half.y,std::max(pos.z,end.z)+half.z}};
    }
};

// Each 128-slot pool is a complete binary BVH. Fragments from one pillar
// occupy adjacent slots. A bottom-up refit needs no sorting or allocation,
// and visiting left before right preserves contact ties in original slot order.
template<size_t Count>
class BodyBvh {
    static constexpr size_t leafSize=8, leaves=primaryCount/leafSize;
    static_assert(Count%primaryCount==0 && Count<=primaryCount+fragmentCount);
    static_assert(leaves*leafSize==primaryCount && (leaves&(leaves-1))==0);
    using Tree=std::array<Bounds,2*leaves>;
    std::array<Tree,Count/primaryCount> pools;
    const State& state;

    template<class Visit>
    void visit(const Tree& tree, size_t base, size_t node, const Bounds& box, Visit& hit) const {
        if (!tree[node].overlaps(box)) return;
        if (node<leaves) {
            visit(tree,base,node*2,box,hit);
            visit(tree,base,node*2+1,box,hit);
            return;
        }
        size_t first=base+(node-leaves)*leafSize;
        for (size_t i=first;i<first+leafSize;++i)
            if (state.bodies[i].active) hit(i);
    }

public:
    explicit BodyBvh(const State& s,float horizon=0):state(s) {
        for (size_t pool=0;pool<pools.size();++pool) {
            auto& tree=pools[pool];
            for (size_t i=0;i<primaryCount;++i) {
                const Body& b=s.bodies[pool*primaryCount+i];
                if (b.active) tree[leaves+i/leafSize].include(Bounds::swept(b.pos,b.half,b.vel*horizon));
            }
            for (size_t i=leaves-1;i>0;--i) {
                tree[i]=tree[2*i];
                tree[i].include(tree[2*i+1]);
            }
        }
    }

    template<class Visit>
    void query(Bounds box, Visit hit) const {
        // Cover rounding differences between world-space endpoints and the
        // relative-space slab test. Only the narrow phase decides contact.
        constexpr Vec3 pad{.0001f,.0001f,.0001f};
        box.lo-=pad;
        box.hi+=pad;
        for (size_t i=0;i<pools.size();++i) visit(pools[i],i*primaryCount,1,box,hit);
    }
};
using BodyIndex=BodyBvh<primaryCount+fragmentCount>;
} // namespace ib
