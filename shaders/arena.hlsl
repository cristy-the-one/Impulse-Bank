// Impulse Bank | forward HDR, inline DXR, sun visibility and analytic micro-fractures.
struct Rupture { float3 pos; float age; float3 dir; float seed; };
cbuffer Frame : register(b0) {
    float3 eye; float time;
    float3 right; float tanX;
    float3 up; float tanY;
    float3 dir; float kick;
    float3 source; float flash;
    float3 radiance; float pad;
    float4 size;
    Rupture ruptures[4];
    // Same order as temporal::Constants. Jitter is a translation in NDC.
    float3 previousEye; float previousTanX;
    float3 previousRight; float previousTanY;
    float3 previousUp; uint staticCount;
    float3 previousDir; uint temporalActive;
    float2 jitterNdc; float2 invRenderSize;
    float4 previousAges;
    float fieldStep,slab,previousSlab,clearField;
    float3 playerVelocity; float level;
    float fieldBase,previousBase;float2 padding;
};
cbuffer Draw : register(b1) { uint first; uint mode; };
struct Obj {
    float3 center; uint rgb;
    float3 x; uint mat;
    float3 y; float glow;
    float3 z; float alpha;
};
StructuredBuffer<Obj> objects : register(t0);
struct Transform { float3 center,x,y,z; };
StructuredBuffer<Transform> previousObjects : register(t9);
RaytracingAccelerationStructure scene : register(t1);
Texture2D<float> sunDepth : register(t2);
Texture2D<float4> image : register(t3);
Texture2D<float4> atlas : register(t4);
Texture2D<float4> plates[3] : register(t5);
Texture3D<float4> field : register(t10);
RWTexture3D<float4> nextField : register(u1);
SamplerState linearClamp : register(s0);

// World-space velocity (m/s) and suspended dust. The two FP16 volumes
// cover the full arena. Only the nearby 32 depth slices are live each step.
static const float3 volumeSize=float3(24,16,160);
float4 sampleField(float3 p,float start,float baseY) {
    float3 uv=(p-float3(-12,baseY,-8))/volumeSize;
    float z=uv.z*128-start;
    // Keep the entire trilinear footprint inside the last written slab.
    if(z<.5||z>31.5||any(uv.xy<0)||any(uv.xy>1))return 0;
    return field.SampleLevel(linearClamp,uv,0)*saturate(min(z-.5,31.5-z)*.5);
}
[numthreads(8,8,4)]
void advectionCS(uint3 cell:SV_DispatchThreadID) {
    cell.z+=(uint)slab;
    float3 p=float3(-12,fieldBase,-8)+(cell+.5)*volumeSize/float3(128,64,128);
    float4 advected=0;
    if(!clearField) {
        float3 v=sampleField(p,previousSlab,previousBase).xyz;
        advected=sampleField(p-v*fieldStep,previousSlab,previousBase);
    }
    float3 flow=advected.xyz*exp(-1.9*fieldStep);
    float density=advected.w*exp(-1.35*fieldStep);
    float3 wake=p-eye;
    float strength=saturate(1-dot(wake,wake)*.16);
    flow+=clamp(playerVelocity,-38,38)*(fieldStep*1.6*strength);
    float3 pulse=p-source;
    float energy=flash*saturate(1-dot(pulse,pulse)/36);
    flow+=pulse*(fieldStep*energy*32);
    density+=fieldStep*energy*4;
    [unroll]for(int i=0;i<4;i++) {
        Rupture r=ruptures[i];
        if(r.seed==0||r.age>.45)continue;
        float3 d=p-r.pos;
        float radius=length(d);
        float shell=saturate(1-abs(radius-1-16*r.age)*.65)*(1-r.age/.45);
        flow+=(d/max(.25,radius)+.26*r.dir)*shell*fieldStep*71;
        density+=shell*fieldStep*8;
    }
    flow.y+=density*fieldStep*1.6;
    nextField[cell]=float4(clamp(flow,-18,18),saturate(density));
}

float hash(float2 p) {
    float3 a=frac(p.xyx*float3(.1031,.103,.0973));
    a+=dot(a,a.yzx+33.33);
    return frac((a.x+a.y)*a.z);
}
float noise(float2 uv) {
    float2 p=floor(uv), f=frac(uv);
    f=f*f*(3-2*f);
    return lerp(lerp(hash(p),hash(p+float2(1,0)),f.x),
                lerp(hash(p+float2(0,1)),hash(p+1),f.x),f.y);
}
float3 linearColor(uint rgb) {
    float3 c=float3(rgb>>16,(rgb>>8)&255,rgb&255)/255.;
    return c*c;
}
static const float3 sun=normalize(float3(-.53,.81,.26));
static const float3 horizontal=normalize(cross(float3(0,1,0),sun)), vertical=cross(sun,horizontal);
float3 sunClip(float3 pos) {
    float3 offset=pos-float3(0,level==4?floor(eye.y*4)*.25+8:6,floor(eye.z*4)*.25+(level==4?0:15));
    return float3(dot(offset,horizontal)/39,dot(offset,vertical)/52,.5-dot(offset,sun)/165);
}
float visibility(float3 pos) {
    float3 p=sunClip(pos);
    float2 uv=p.xy*float2(.5,-.5)+.5;
    float4 taps=sunDepth.GatherRed(linearClamp,uv);
    float4 z=step(p.z-.00016,taps);
    float2 a=frac(uv*3072-.5);
    float shadow=lerp(lerp(z.w,z.z,a.x),lerp(z.x,z.y,a.x),a.y);
    return lerp(shadow,.38,saturate((max(abs(p.x),abs(p.y))-.94)*20));
}
float4 project(float3 pos) {
    float3 p=pos-eye;
    float depth=dot(p,dir);
    float2 clipXY=float2(dot(p,right)/tanX,dot(p,up)/tanY);
    return float4(clipXY+jitterNdc*depth,depth-.024,depth);
}
float3 previousXYW(float3 direction) {
    return float3(dot(direction,previousRight)/previousTanX,dot(direction,previousUp)/previousTanY,
                  dot(direction,previousDir));
}
float2 currentNdc(float2 screenPosition) {
    return (screenPosition*invRenderSize-.5)*float2(2,-2)-jitterNdc;
}
float2 motionVector(float3 previous,float2 current) {
    if(!temporalActive||previous.z<=.0001)return 0;
    // DLSS consumes UV displacement from this frame to the previous one.
    // Remove jitter before differencing and use DirectX's downward screen Y.
    float2 delta=(previous.xy/previous.z-current)*float2(.5,-.5);
    return clamp(delta,-1,1);
}
struct VOut {
    float4 clip : SV_Position;
    float3 pos : POSITION;
    float3 normal : NORMAL;
    nointerpolation float4 albedo : COLOR0;
    nointerpolation uint mat : TEXCOORD0;
    nointerpolation float glow : TEXCOORD1;
    float3 lastXYW : TEXCOORD2;
};
struct Surface {
    float4 color : SV_Target0;
    float2 motion : SV_Target1;
};
struct Vertex { float3 pos : POSITION; float3 normal : NORMAL; };
float3 worldPoint(Obj o, float3 p) { return o.center + o.x*p.x + o.y*p.y + o.z*p.z; }
VOut worldVS(Vertex v,uint i : SV_InstanceID) {
    Obj o=objects[first+i];
    VOut f;
    f.pos=worldPoint(o,v.pos);
    f.clip=project(f.pos);
    // Fit the first-person model inside the player collision radius. This
    // preserves occlusion between fingers and keeps the world's depth intact.
    if(mode==2)f.clip.z*=.90;
    float3 prior=f.pos;
    if(temporalActive && first+i>=staticCount && mode!=1) {
        Transform prev=previousObjects[first+i];
        prior=prev.center+prev.x*v.pos.x+prev.y*v.pos.y+prev.z*v.pos.z;
    }
    f.lastXYW=previousXYW(prior-previousEye);
    f.normal=normalize(o.x*v.normal.x/max(.0000001,dot(o.x,o.x))+
        o.y*v.normal.y/max(.0000001,dot(o.y,o.y))+o.z*v.normal.z/max(.0000001,dot(o.z,o.z)));
    f.albedo=float4(linearColor(o.rgb),o.alpha);
    f.mat=o.mat;
    f.glow=o.glow;
    return f;
}
float4 shadowVS(Vertex v,uint i : SV_InstanceID) : SV_Position {
    return float4(sunClip(worldPoint(objects[first+i],v.pos)),1);
}
float3 skylight(float3 ray) {
    return float3(.69,.85,1.1)*(1.55+max(ray.y,0)) + float3(6,5.2,4.1)*pow(saturate(dot(ray,sun)),24);
}
// One diffuse or specular secondary ray, evaluated against current instances.
// The bounce includes the shadow at the hit and direct light from active coils.
float3 bounce(float3 origin,float3 direction,float limit,out float distance) {
    RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
    RayDesc r={origin,.012,direction,limit};
    q.TraceRayInline(scene,RAY_FLAG_NONE,255,r);
    while(q.Proceed()) {}
    distance=limit;
    if(q.CommittedStatus()==COMMITTED_TRIANGLE_HIT) {
        distance=q.CommittedRayT();
        Obj hit=objects[q.CommittedInstanceID()];
        float3 p=origin+direction*distance;
        float3 d=source-p;
        float3 energy=hit.glow+.17+.85*visibility(p)+radiance/(1+dot(d,d));
        return linearColor(hit.rgb)*energy;
    }
    return skylight(direction)*.62;
}
float3 air(float3 color,float3 world,float3 ray,float distance,float jitter) {
    float optical=min(distance,62);
    float lit=0,dust=0;
    [unroll] for(int i=0;i<8;i++) {
        float3 pointOnRay=eye+ray*(optical*(i+jitter)*.125);
        float illumination=visibility(pointOnRay);
        lit+=illumination;
        if(i%2==0)dust+=sampleField(pointOnRay,slab,fieldBase).w*(.27+.73*illumination);
    }
    float fog=1-exp(-distance*.005-max(-world.y,0)*.058);
    float shaft=.00024*lit*optical*(1+3*pow(saturate(dot(ray,sun)),5));
    color=lerp(color,float3(.38,.47,.56),fog)+float3(1,.87,.64)*shaft;
    return lerp(color,float3(.82,.77,.66),min(.45,.012*optical*dust));
}
[earlydepthstencil]
Surface surfacePS(VOut f) {
    float3 p=f.pos;
    float3 n=normalize(f.normal);
    float3 delta=eye-p;
    float d=length(delta);
    float3 v=delta/d;
    if(dot(n,v)<0)n=-n;
    float3 base=f.albedo.rgb;
    bool concrete=f.mat<=1, floorMat=f.mat==1, metal=f.mat==3||f.mat==4, glass=f.mat==7;
    bool weapon=mode==2;
    float2 uv=abs(n.y)>.62?p.xz:(abs(n.x)>.67?p.zy:p.xy);
    float jitter=frac(52.982*frac(dot(f.clip.xy,float2(.06711056,.00583715))));
    float3 color=base*f.glow;
    if(f.mat!=6) {
        float rough=metal?.28:glass?.13:.54;
        float grain=noise(uv*91)-.5;
        float moisture=noise(uv*1.6);
        float3 flat=n;
        if(concrete) {
            float2 scale=floorMat?float2(3.2,3.2):float2(2.4,1.25);
            float2 cell=uv/scale;
            float2 edge=(.5-abs(frac(cell)-.5))*scale;
            float seam=saturate((.008-min(edge.x,edge.y))*95)*saturate(9/d);
            float2 peg=frac(cell*2)-.5;
            float socket=floorMat?0:saturate((.019-length(peg*scale*.5))*180)*saturate(14/d);
            float aggregate=noise(uv*14);
            float board=noise(uv*float2(4,58));
            float stains=noise(uv*float2(3,.19));
            float variation=.69+.19*aggregate+.14*moisture+.16*hash(floor(cell))+.12*board+.24*grain;
            variation*=.81+.22*stains;
            base*=variation*(1-.52*seam-.83*socket);
            if(floorMat) {
                rough=.17+.3*moisture;
                base*=.55+.45*moisture;
                n=normalize(n+float3(grain,0,board-.5)*.021);
            } else n=normalize(n+float3(grain,board-.5,aggregate-.5)*.15);
        } else if(metal) base*=.82+.25*noise(uv*float2(11,298))+.12*grain;
        float3 reflection=reflect(-v,n);
        float ndv=saturate(dot(n,v)), incidence=saturate(dot(n,sun));
        float vis=visibility(p+flat*.012);
        float shine=pow(saturate(dot(normalize(v+sun),n)),lerp(180,12,rough));
        float3 sky=float3(.31,.38,.48)*(.60+.40*n.y);
        float3 direct=float3(2.9,2.5,2.03)*vis;
        float3 offset=source-p;
        float3 local=radiance*(.18+.82*saturate(dot(normalize(offset),n)))/(1+dot(offset,offset));
        float3 indirect=0, glossy=0;
        if(!weapon && mode==0 && d<57) {
            float dist;
            // Diffuse bounce from the hemisphere around the geometric normal.
            float3 tangent=normalize(cross(n,abs(n.y)<.8?float3(0,1,0):float3(1,0,0)));
            float3 sampleDir=normalize(flat+tangent*.42+cross(n,tangent)*.24);
            indirect=bounce(p+flat*.016,sampleDir,13,dist);
            sky*=lerp(.38,1,saturate(dist*.59));
        }
        // The gauntlet is absent from the TLAS, so rays from its copper
        // windings can sample the surrounding hall without self-intersection.
        if((floorMat||glass||metal)&&rough<.45&&(weapon||(mode==0&&d<57))) {
            float dist;
            glossy=bounce(p+flat*.014,reflection,42,dist)*(1-smoothstep(.41,.45,rough));
        } else if(weapon||mode!=0||d>=57)glossy=skylight(reflection)*.32;
        float fresnel=pow(1-ndv,4);
        float reflectance=floorMat?(.13+.48*fresnel)*(1.21-moisture*.65):
            (glass?.6:metal?.26+.48*fresnel:0);
        color+=base*(sky+direct*incidence+indirect*.16+local)*(metal?.62:1);
        color+=direct*shine*(metal?.68:floorMat?.47:.044);
        color+=glossy*reflectance*(metal?sqrt(base):float3(1,1,1));
        if(weapon)color+=base*.2;
    }
    if(!weapon && mode==0)color=air(color,p,-v,d,jitter);
    Surface s={float4(color,f.albedo.a),motionVector(f.lastXYW,currentNdc(f.clip.xy))};
    return s;
}
struct Quad {float4 pos:SV_Position;float2 uv:TEXCOORD0;};
Quad fullVS(uint id : SV_VertexID) {
    Quad q;
    // Sky passes the equality test only at the clear depth. Post has no DSV.
    q.uv=float2((id<<1)&2,id&2);q.pos=float4(q.uv*float2(2,-2)+float2(-1,1),1,1);
    return q;
}
[earlydepthstencil]
Surface skyPS(Quad i) {
    float2 p=currentNdc(i.pos.xy);
    // Translation has no effect on a background at infinity.
    float3 ray=dir+right*p.x*tanX+up*p.y*tanY;
    Surface s={float4(skylight(normalize(ray)),1),motionVector(previousXYW(ray),p)};
    return s;
}
float3 sampleHDR(float2 uv) { return image.SampleLevel(linearClamp,uv,0).rgb; }
float4 filmPS(Quad i):SV_Target {
    float2 p=i.uv-.5;
    float2 uv=i.uv+p*.012*kick*sin(110*length(p)-time*43);
    float3 color=sampleHDR(uv);
    // Frame generation at native resolution still uses spatial antialiasing.
    if((temporalActive&1)==0) {
        float2 dx=size.zw*float2(1,0),dy=size.zw*float2(0,1);
        float3 a=sampleHDR(uv+dx),b=sampleHDR(uv-dx),c=sampleHDR(uv+dy),d=sampleHDR(uv-dy);
        float edge=length(max(max(a,b),max(c,d))-min(min(a,b),min(c,d)));
        color=lerp(color,(a+b+c+d)*.25,.25*saturate(edge));
    }
    float3 bloom=0;
    [unroll]for(int k=0;k<12;k++) {
        float2 offset=float2(cos(2.4*k),sin(2.4*k))*(1.4+k*k*.13);
        bloom+=max(0,sampleHDR(uv+size.zw*offset)-1);
    }
    color+=bloom*.024+flash*float3(.27,.42,.49);
    color=max(0,color-.015)*(1.02-.68*dot(p,p));
    float3 curve=saturate((color*(2.51*color+.03))/(color*(2.43*color+.59)+.14));
    return float4(pow(curve,.4545)+(hash(i.pos.xy)-.5)*.008,1);
}
struct UiOut {
    float4 clip:SV_Position;
    float2 uv:TEXCOORD0;
    float4 color:COLOR0;
    nointerpolation uint tex:TEXCOORD1;
};
UiOut hudVS(float2 pos:POSITION,float2 uv:TEXCOORD0,float4 color:COLOR0,uint tex:TEXCOORD1) {
    UiOut o={float4(pos,0,1),uv,color,tex};return o;
}
float4 hudPS(UiOut i):SV_Target {
    float4 c=i.color;
    if(i.tex==1)c.a*=atlas.Sample(linearClamp,i.uv).r;
    if(i.tex>=2)c*=plates[NonUniformResourceIndex(i.tex-2)].Sample(linearClamp,i.uv);
    return c;
}

// Heavy fracture sites have a separate mass stratum from fine debris. Generate
// all 512 before play so a fast shot never stalls the input thread for readback.
struct HeavySite {
    float3 offset;
    float mass, speed, lift, angle;
    uint seed;
};
RWStructuredBuffer<HeavySite> heavy : register(u0);
uint advance(uint seed) {
    seed^=seed<<13;
    seed^=seed>>17;
    return seed^(seed<<5);
}
float nextSite(inout uint seed) {
    seed=advance(seed);
    return float(seed>>8)/16777216;
}
[numthreads(64,1,1)]
void proxiesCS(uint index:SV_DispatchThreadID) {
    uint i=index%128;
    uint seed=42;
    [loop]for(uint j=0;j<index*7;j++)seed=advance(seed);
    precise float x=(float(i%4)+.15+.7*nextSite(seed))*.5-1;
    precise float y=(float(i/16)+.15+.7*nextSite(seed))*.75-3;
    precise float z=(float(i/4%4)+.15+.7*nextSite(seed))*.5-1;
    precise float mass=6+34*nextSite(seed);
    precise float speed=6+19*nextSite(seed);
    precise float lift=2+8*nextSite(seed);
    precise float angle=nextSite(seed)*2*3.14159265359;
    HeavySite h={float3(x,y,z),mass,speed,lift,angle,seed};
    heavy[index]=h;
}

// A jittered 10 x 32 x 8 site lattice for each of four breakable pillars.
// Intersect the six local support rays with the neighboring Voronoi bisectors.
// The octahedral hulls approximate cells without a variable-size vertex pool.
struct Piece {
    float3 pos; float hue;
    float4 extent0,extent1,axis;
    float3 previousPos; float previousAngle;
};
RWStructuredBuffer<Piece> outputPieces : register(u0);
StructuredBuffer<Piece> pieces : register(t8);
float3 random3(float seed) {
    float3 a=frac(seed*float3(.1031,.103,.0973));
    a+=dot(a,a.yxz+33.33);
    return frac((a.xxy+a.yzz)*a.zyx);
}
float3 site(int3 c,float seed) {
    return (c+random3(dot(c,float3(41,733,1619))+seed)*.75+.125)*float3(.2,.1875,.25)-float3(1,3,1);
}
float3 trajectory(float3 origin,float3 offset,float3 velocity,float age) {
    float plane=origin.y-2.94;
    float3 q=offset+origin;
    [unroll]for(int k=0;k<4;k++) {
        float land=(velocity.y+sqrt(max(0,velocity.y*velocity.y+42*(q.y-plane))))/21.;
        float t=min(age,land);
        q+=velocity*t; q.y-=10.5*t*t;
        age-=t; velocity.xz*=.65; velocity.y=(21*t-velocity.y)*.32;
    }
    float farLimit=level==3?90:level==5?112:level==6?58:105;
    q.xz=clamp(q.xz,float2(-9.85,level>0?-5:(origin.z<50?34:65)),float2(9.85,farLimit));
    return q;
}
[numthreads(64,1,1)]
void fractureCS(uint index:SV_DispatchThreadID) {
    uint i=index%2560;
    Rupture r=ruptures[index/2560];
    Piece f=(Piece)0;
    if(r.seed>0) {
        int3 c=int3(i%10,(i/10)%32,i/320);
        float3 v=site(c,r.seed);
        float3 posLimit=.23,negLimit=.23;
        [loop] for(int j=0;j<27;j++) {
            if(j==13)continue;
            int3 neighbor=c+int3(j%3,(j/3)%3,j/9)-1;
            float3 normal=site(neighbor,r.seed)-v;
            float bisector=dot(normal,normal)*.5;
            posLimit=min(posLimit,bisector/max(normal,.0001));
            negLimit=min(negLimit,bisector/max(-normal,.0001));
        }
        float3 rnd=random3(i+r.seed*97);
        float3 velocity=(normalize(v)+r.dir*.2)*(5+rnd.x*18);
        velocity.y=abs(velocity.y)*.4+2+8*rnd.y;
        f.pos=trajectory(r.pos,v,velocity,r.age);
        f.hue=.17+.36*rnd.z;
        f.extent0=float4(posLimit*.8,0);
        f.extent1=float4(negLimit*.8,0);
        f.axis=float4(normalize(rnd-.5),min(r.age,3.8)*rnd.z*17);
        if(temporalActive) {
            float lastAge=previousAges[index/2560];
            f.previousPos=trajectory(r.pos,v,velocity,lastAge);
            f.previousAngle=min(lastAge,3.8)*rnd.z*17;
        }
    }
    outputPieces[index]=f;
}
float3 rotate(float3 p,float4 axis) {
    float s=sin(axis.w),c=cos(axis.w);
    return p*c+cross(axis.xyz,p)*s+axis.xyz*dot(axis.xyz,p)*(1-c);
}
VOut debrisVertex(Piece piece,uint vid) {
    VOut f=(VOut)0;
    if(piece.hue==0){f.clip=float4(2,2,2,1);return f;}
    uint face=vid/3;
    float3 support=lerp(-piece.extent1.xyz,piece.extent0.xyz,float3(face&1,(face>>1)&1,face>>2));
    float3 a=float3(support.x,0,0),b=float3(0,support.y,0),c=float3(0,0,support.z);
    float3 vertex=vid%3==0?a:vid%3==1?b:c;
    f.pos=piece.pos+rotate(vertex,piece.axis);
    if(temporalActive) {
        float3 prev=piece.previousPos+rotate(vertex,float4(piece.axis.xyz,piece.previousAngle));
        f.lastXYW=previousXYW(prev-previousEye);
    }
    f.normal=rotate(normalize(cross(b-a,c-a)),piece.axis);
    f.clip=project(f.pos);
    f.albedo=float4(piece.hue*float3(1,.95,.9),1);
    return f;
}
VOut debrisVS(uint vid:SV_VertexID,uint id:SV_InstanceID) {
    return debrisVertex(pieces[id],vid);
}

bool shardVisible(Piece piece) {
    // Rotation preserves a sphere through the longest of the six support rays.
    // Enlarge each clip plane by its normal length, including camera jitter.
    float3 extent=max(piece.extent0.xyz,piece.extent1.xyz);
    float radius=max(extent.x,max(extent.y,extent.z));
    float4 clip=project(piece.pos);
    float2 scale=1/float2(tanX,tanY), slope=1+abs(jitterNdc);
    float2 margin=radius*sqrt(scale*scale+slope*slope);
    return piece.hue>0 && clip.z>=-radius && all(abs(clip.xy)<=clip.w+margin);
}
// One meshlet holds four octahedra. Compact in shard order so coplanar
// triangles retire in the same order as the instanced path on all wave sizes.
groupshared uint visibleShard[4];
[outputtopology("triangle")]
[numthreads(32,1,1)]
void debrisMS(uint group:SV_GroupID,uint lane:SV_GroupIndex,
              out vertices VOut verts[96],out indices uint3 tris[32]) {
    uint base=group*4;
    if(lane<4)
        visibleShard[lane]=ruptures[base/2560].seed>0 && shardVisible(pieces[base+lane]);
    GroupMemoryBarrierWithGroupSync();
    uint count=visibleShard[0]+visibleShard[1]+visibleShard[2]+visibleShard[3];
    SetMeshOutputCounts(count*24,count*8);
    uint shard=lane/8,face=lane%8;
    if(!visibleShard[shard])return;
    uint slot=0;
    [unroll]for(uint i=0;i<3;i++)if(i<shard)slot+=visibleShard[i];
    uint tri=slot*8+face,firstVertex=tri*3;
    Piece piece=pieces[base+shard];
    tris[tri]=firstVertex+uint3(0,1,2);
    [unroll]for(uint j=0;j<3;j++)
        verts[firstVertex+j]=debrisVertex(piece,face*3+j);
}
Quad dustVS(uint vid:SV_VertexID,uint id:SV_InstanceID) {
    float3 r=random3(id+1);
    float3 p=r*float3(20,14,34);
    p.x-=10;
    p.y+=sin(time*.33+r.z*160)*.5;
    p.z+=round((eye.z-p.z)/34)*34;
    p.x+=sin(time*.52+r.y*80);
    if(level==4)p.y+=round((eye.y-p.y)/14)*14;
    p+=sampleField(p,slab,fieldBase).xyz*.23;
    float2 off=float2(vid==1||vid==2||vid==4?1:-1,vid==2||vid>=4?1:-1);
    Quad q;
    q.pos=project(p+(right*off.x+up*off.y)*(.002+r.x*.012));
    q.uv=off;return q;
}
float4 dustPS(Quad i):SV_Target { return float4(1.7,1.52,1.15,.38*saturate(1-dot(i.uv,i.uv))); }
