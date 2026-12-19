#pragma once
#include "game.hpp"
#include <vector>

namespace ib {
enum class Mesh : uint32_t { Box, Cylinder, Ring, Sphere, Chip, Count };
// Cylinder and ring run along local Y, all shapes occupy -0.5..0.5.
// Ring tube diameter is 0.035 local units. Chip is an irregular convex shard.
enum class Mat : uint32_t { Concrete, Floor, Paint, Steel, Copper, Rubber, Light, Glass };
struct Instance {
    Vec3 center;
    uint32_t rgb; // 0xRRGGBB sRGB
    Vec3 x; // full size along oriented local X axis, in meters
    Mat mat;
    Vec3 y; // full Y
    float glow; // emissive intensity linear, 0 for opaque, ~2 lit, ~8-16 white-hot
    Vec3 z; // full Z
    float alpha; // use 1 for opaque
};
struct Batch {
    // A body's primitives stay adjacent within each mesh group. Record the
    // range starts so removing one body cannot shift another's motion history.
    struct BodyStart {
        uint32_t slot, id;
        uint32_t first[(int)Mesh::Count];
    };
    std::vector<Instance> groups[(int)Mesh::Count];
    std::vector<BodyStart> bodies;
    void startBody(uint32_t slot, uint32_t id) {
        BodyStart entry{slot,id,{}};
        for(int i=0;i<(int)Mesh::Count;++i)entry.first[i]=uint32_t(groups[i].size());
        bodies.push_back(entry);
    }
    void add(Mesh mesh, Vec3 center, Vec3 x, Vec3 y, Vec3 z, uint32_t rgb,
             Mat mat=Mat::Paint, float glow=0, float alpha=1) {
        groups[(int)mesh].push_back({center,rgb,x,mat,y,glow,z,alpha});
    }
    void clear() { for(auto& g:groups) g.clear(); bodies.clear(); }
};
struct View {
    Vec3 eye, right, up, dir;
    float fov; // vertical radians
    float aspect;
};
struct Fx {
    Event event;
    float age; // seconds, up to 2.4 s
};
void buildArena(Batch& world);
void buildRange(Batch& world,int level);
void buildFrame(Batch& dynamic, Batch& transparent, Batch& gauntlet, const Game& game,
                const View& view, const std::vector<Fx>& effects);
}
