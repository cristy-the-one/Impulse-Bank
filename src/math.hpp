#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ib {
constexpr float pi = 3.14159265359f;
struct Vec3 {
    float x{}, y{}, z{};
    constexpr Vec3 operator-() const { return {-x,-y,-z}; }
    constexpr Vec3 operator+(Vec3 b) const { return {x+b.x,y+b.y,z+b.z}; }
    constexpr Vec3 operator-(Vec3 b) const { return {x-b.x,y-b.y,z-b.z}; }
    constexpr Vec3 operator*(float f) const { return {x*f,y*f,z*f}; }
    constexpr Vec3 operator/(float f) const { return *this*(1.f/f); }
    Vec3& operator+=(Vec3 v) { return *this=*this+v; }
    Vec3& operator-=(Vec3 v) { return *this=*this-v; }
    Vec3& operator*=(float s) { return *this=*this*s; }
};
constexpr Vec3 operator*(float s, Vec3 v) { return v*s; }
constexpr float dot(Vec3 a, Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
constexpr Vec3 cross(Vec3 a, Vec3 b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline float length(Vec3 v) { return std::sqrt(dot(v,v)); }
inline Vec3 norm(Vec3 v) { return v/std::max(length(v),1e-8f); }
inline Vec3 forward(float yaw,float pitch) {
    return {std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch)};
}
}
