#pragma once
#include "scene.hpp"

namespace ib {
struct Vertex { Vec3 pos, normal; };
struct Shape { unsigned offset, count; };
struct Geometry {
    std::vector<Vertex> vertices;
    Shape shapes[(int)Mesh::Count]{};
    void quad(Vec3 a,Vec3 b,Vec3 c,Vec3 d,Vec3 n,Vec3 o,Vec3 p,Vec3 q) {
        for(auto v : {Vertex{a,n}, Vertex{b,o}, Vertex{c,p}, Vertex{a,n}, Vertex{c,p}, Vertex{d,q}})
            vertices.push_back(v);
    }
    void end(Mesh m) {
        unsigned begin = (int)m ? shapes[(int)m-1].offset + shapes[(int)m-1].count : 0;
        shapes[(int)m]={begin,(unsigned)vertices.size()-begin};
    }
    Geometry() {
        for(Vec3 n : {Vec3{1,0,0},Vec3{0,1,0},Vec3{0,0,1}}) for(float side : {-1.f,1.f}) {
            Vec3 normal=n*side,a=normal*.5f,u={a.y,a.z,a.x},v=cross(normal,u);
            quad(a-u-v,a+u-v,a+u+v,a-u+v,normal,normal,normal,normal);
        }
        end(Mesh::Box);
        auto circle=[](float angle)->Vec3 { return {cosf(angle),0,sinf(angle)}; };
        Vec3 up{0,1,0},h=up*.5f;
        for(int i=0;i<24;i++) {
            Vec3 u=circle(i*pi/12),v=circle((i+1)*pi/12),a=u*.5f,b=v*.5f;
            quad(a-h,a+h,b+h,b-h,u,u,v,v);
            for(float side:{1.f,-1.f}) {
                Vec3 n=up*side;
                vertices.insert(vertices.end(),{{h*side,n},{h*side+a,n},{h*side+b,n}});
            }
        }
        end(Mesh::Cylinder);
        for(int m=0;m<3;m++) {
            int steps=m==0?48:m==1?16:6, rows=m==0?6:m==1?10:4;
            for(int i=0;i<steps;i++) for(int j=0;j<rows;j++) {
                Vec3 v[4],n[4];
                for(int k=0;k<4;k++) {
                    int s=(i+(k==1||k==2))%steps,t=j+(k>=2);
                    Vec3 r=circle(s*pi*2/steps);
                    float a=m==0?t*pi*2/rows:t*pi/rows-pi/2;
                    n[k]=r*cosf(a)+up*sinf(a);
                    v[k]=m==0?r*.4825f+n[k]*.0175f:n[k]*.5f;
                    if(m==2) v[k]*=.75f+.25f*cosf((s*7+t*23)*.81f)*cosf(a);
                }
                if(m==2) {
                    Vec3 face=norm(cross(v[1]-v[3],v[2]-v[0]));
                    if(dot(face,v[1])<0) face=-face;
                    for(auto& q:n)q=face;
                }
                quad(v[0],v[1],v[2],v[3],n[0],n[1],n[2],n[3]);
            }
            end((Mesh)((int)Mesh::Ring+m));
        }
    }
};
}
