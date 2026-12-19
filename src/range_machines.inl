// Campaign machinery. All articulated pieces use the owning body's transform
// and simulation clock so pauses, retries and DLSS motion histories agree.
void dropTower(Model world, Model fx, const Body& b, int level, float time) {
    auto base=world.offset({b.home.x,0,b.home.z});
    bool bridge=level==1 && std::abs(b.home.z-12)<.5f;
    if(!bridge) {
        float r=std::max(b.half.x,b.half.z)+.48f;
        base.disc({0,.017f,0},Y,r,.032f,graphite);
        base.disc({0,.038f,0},Y,r-.19f,.032f,zinc);
        base.ring({0,.044f,0},Y,r-.09f,orange);
        for(int i=0;i<12;i++)
            base.turn({},i*tau/12).box({0,.066f,r-.31f},{.104f,.03f,.25f},black);
    }
    if(level!=1&&level!=3)return;
    auto crown=base.offset({0,18,0});
    crown.box({0,-.35f,0},{3.92f,.73f,3.54f},midnight);
    crown.box({0,-.91f,0},{3.55f,.42f,3.22f},gunmetal);
    crown.disc({0,-1.69f,0},Y,1.08f,1.54f,graphite);
    crown.disc({0,-2.36f,0},Y,1.19f,.21f,orange);
    crown.disc({0,-2.55f,0},Y,.85f,.52f,zinc);
    for(float side : {-1.f,1.f}) {
        crown.box({1.59f*side,-.55f,0},{.46f,1.3f,3.66f},yellow);
        crown.box({1.59f*side,-1.19f,0},{.17f,.11f,3.43f},lamp);
    }
    // The release yoke stays above the free-falling casting.
    float hang=std::min(b.home.y+b.half.y+.38f,14.95f);
    base.pipe({0,15.2f,0},{0,hang,0},.49f,copper);
    base.disc({0,hang,0},Y,1.15f,.31f,gunmetal);
    base.disc({0,hang-.2f,0},Y,1.13f,.071f,
        light(b.timer<.54f?0xff4717:0xffb93c,2+.79f*std::sin(time*14)));
    if(bridge) {
        for(float side : {-1.f,1.f})
            fx.bar({side*b.half.x,0,b.home.z-b.half.z},{side*b.half.x,0,b.home.z+b.half.z},.031f,
                light(0xffbf55,2,.56f));
    }
}

// Flat upper deck, four suspension cables and banded steel ballast. The
// lower clevis remains horizontal as the paired links swing through the arc.
void surgeWeight(Model world, const Body& b) {
    auto m=world.offset(b.pos);
    float x=b.half.x,y=b.half.y,z=b.half.z;
    m.box({}, {2*x,1.59f*y,2*z},graphite);
    m.box({0,.85f*y,0},{2*x,.27f*y,2*z},gunmetal);
    m.box({0,-.88f*y,0},{2*x,.24f*y,2*z},midnight);
    for(int i=0;i<5;i++)
        m.box({0,y-.007f,(i-2)*.338f*z},{1.71f*x,.022f,.271f*z},zinc);
    for(float side : {-1.f,1.f}) {
        m.box({0,.98f*y,side*.95f*z},{2*x,.055f,.104f*z},yellow);
        m.box({side*.94f*x,.98f*y,0},{.115f*x,.055f,2*z},yellow);
        for(int i=0;i<7;++i) {
            float h=y*(i-3)*.209f;
            m.box({0,h,side*z},{1.94f*x,.158f*y,.18f},i==3?orange:zinc);
        }
        m.disc({side*x,0,0},X,.74f*y,.24f,gunmetal);
        m.disc({side*(x+.13f),0,0},X,.56f*y,.18f,copper);
        m.disc({side*(x+.23f),0,0},X,.34f*y,.12f,black);
        for(float d : {-1.f,1.f}) {
            Vec3 end=b.pos+Vec3{side*x,.28f*y,d*.72f*z};
            Vec3 pivot{side*x,23,b.home.z+d*.72f*z};
            Vec3 up=norm(pivot-end);
            world.pipe(end,pivot,.105f,zinc);
            world.pipe(end,end+up*2.35f,.18f,graphite);
            world.pipe(pivot,pivot-up*3.1f,.26f,midnight);
            world.pipe(end+up*1.86f,end+up*2.21f,.197f,yellow);
            world.disc(end,X,.37f,.54f,orange);
            world.disc(end+X*(side*.27f),X,.226f,.065f,gunmetal);
            m.box({d*.53f*x,0,side*(z+.075f)},{.248f,1.74f*y,.18f},graphite);
            m.box({d*.53f*x,0,side*(z+.17f)},{.086f,1.45f*y,.024f},yellow);
        }
        auto end=m.turn({0,0,side*(z+.14f)},side<0?0:pi);
        end.box({},{.92f*x,.74f*y,.08f},midnight);
        number(end.offset({0,0,-.049f}),15,.53f*y,ivory);
    }
}

void mortarHopper(Model m,Model fx,const Body& b,float time,const View& view) {
    float windup=b.state==1?clamp01(1-b.timer):0;
    Finish hot=light(0xff481a,b.state==1?6+3*std::sin(time*26):1.6f);
    // Opposed, folded hydraulic legs compress before each shot.
    float recoil=.14f*windup+.021f*std::sin(time*4);
    for(float s : {-1.f,1.f}) for(float z : {-1.f,1.f}) {
        Vec3 hip{s*.52f,-.21f-recoil,z*.34f},knee{s*1.18f,.18f-1.6f*recoil,z*.82f};
        Vec3 ankle{s*1.39f,-b.half.y+.14f,z*1.17f};
        m.box(ankle,{.48f,.28f,.61f},black);
        m.bar(ankle,knee,.215f,graphite);
        m.bar(hip,knee,.34f,gunmetal);
        m.pipe(hip,ankle,.092f,bright);
        m.pipe(hip,(hip+ankle)*.5f,.14f,copper);
        m.disc(knee,X,.25f,.48f,yellow);
        m.disc(knee+X*(s*.244f),X,.147f,.069f,graphite);
        m.box(knee+Y*.23f,{.23f,.077f,.14f},hot);
    }
    auto cradle=m.offset({0,-recoil,0});
    cradle.disc({0,-.29f,0},Y,.94f,.64f,graphite);
    cradle.disc({0,-.42f,0},Y,.977f,.145f,orange);
    cradle.disc({0,-.076f,0},Y,.94f,.12f,gunmetal);
    cradle.box({0,-.08f,.801f},{.84f,.47f,.36f},midnight);
    cradle.disc({0,-.08f,1.01f},Z,.158f,.12f,hot);
    for(float s : {-1.f,1.f}) {
        auto wing=cradle.offset({s*.69f,.12f,-.14f});
        wing.box({},{.34f,.76f,1.29f},cobalt);
        wing.disc({0,.29f,0},X,.48f,.41f,graphite);
        wing.disc({s*.219f,.29f,0},X,.37f,.069f,yellow);
        wing.disc({s*.26f,.29f,0},X,.19f,.082f,zinc);
        wing.box({0,.08f,.665f},{.23f,.17f,.04f},hot);
        for(int i=0;i<3;i++) {
            Vec3 shell{s*(.72f-.21f*i),0,-.94f};
            wing.disc(shell,Y,.132f,.77f,gunmetal);
            wing.disc(shell+Y*.38f,Y,.134f,.062f,orange);
            wing.ball(shell+Y*.41f,{.238f,.19f,.238f},graphite);
        }
    }
    Vec3 axis=forward(0,.39f+.28f*windup);
    Model gun{m.batch,cradle.at({0,.38f,-.34f}),m.x,m.axis(cross(axis,X)),m.axis(axis)};
    gun.disc({},Z,.47f,1.38f,gunmetal);
    gun.disc({0,0,.81f},Z,.379f,.99f,black);
    for(int i=0;i<6;++i)gun.disc({0,0,.42f+i*.12f},Z,.398f,.073f,copper);
    gun.disc({0,0,1.33f},Z,.457f,.43f,cobalt);
    gun.disc({0,0,1.52f},Z,.478f,.142f,orange);
    gun.disc({0,0,1.602f},Z,.34f,.042f,black);
    gun.ring({0,0,1.64f},Z,.282f,hot);
    if(b.state==1) {
        Vec3 diff=view.eye-b.pos;
        float range=std::hypot(diff.x,diff.z);
        Vec3 v=forward(b.yaw,0);
        Vec3 impact={b.pos.x+range*v.x,view.eye.y-eyeHeight+.063f,b.pos.z+range*v.z};
        filament(fx,impact,Y,.67f+b.timer,.044f,light(0xff4316,2,.8f),36,time,tau,true);
        fx.ring(b.pos,v,1.64f+b.timer*.35f,light(0xff571a,2,.51f));
    }
}

void brakeCarriage(Model world,Model fx,const Body& b,float time) {
    auto m=world.offset(b.pos);
    float x=b.half.x,y=b.half.y,z=b.half.z;
    Finish charge=b.vel.y>0?light(0xffcf54,3.2f):light(0xff430f,2.1f);
    m.box({},b.half*1.89f,black);
    for(int i=-2;i<=2;++i) {
        float h=y*i*.31f;
        m.box({0,h,0},{1.96f*x,.24f*y,1.97f*z},i==0?orange:gunmetal);
    }
    for(float s : {-1.f,1.f}) {
        m.box({0,s*.89f*y,0},{2*x,.22f*y,2*z},graphite);
        for(float q : {-1.f,1.f}) {
            auto side=m.turn({q*.73f*x,0,s*z},s<0?0:pi);
            side.box({},{.28f*x,1.94f*y,.19f},orange);
            side.box({0,0,-.103f},{.14f*x,1.34f*y,.043f},charge);
            for(float h : {-1.f,1.f})side.disc({0,h*.79f*y,-.121f},Z,.085f,.06f,graphite);
        }
        auto press=m.offset({s*x,0,0});
        for(int i=-3;i<=3;++i)press.disc({0,.215f*y*i,0},Y,.266f,.14f*y,copper);
        press.box({s*.217f,0,0},{.17f,1.71f*y,.49f},gunmetal);
        press.box({s*.31f,0,0},{.04f,1.39f*y,.119f},charge);
        // A severed wire rope is still clamped into each upper socket.
        // Its individual strands trail the car as it rebounds on the brakes.
        auto socket=m.offset({s*x*.53f,y,0});
        socket.box({0,.07f,0},{.58f,.24f,.43f},gunmetal);
        socket.disc({0,.22f,0},Y,.17f,.19f,copper);
        Vec3 end{s*.05f,.52f,0};
        socket.pipe({0,.27f,0},end,.084f,graphite);
        for(int i=0;i<5;i++) {
            Vec3 lean=radial(tau*i/5+time*.28f);
            Vec3 bend=end+lean*.14f+Y*(.17f+i*.049f);
            Vec3 tip=bend+lean*(.14f+std::sin(time*7+i)*.04f)-Y*(b.vel.y*.012f);
            socket.pipe(end,bend,.024f,zinc);
            socket.pipe(bend,tip,.019f,bright);
        }
        if(std::abs(b.vel.y)>6)for(int i=0;i<11;++i) {
            float f=std::fmod(5.2f*time+i*.38197f,1.f);
            Vec3 a=press.at({s*(.33f+.52f*f),-b.vel.y*.16f*f,.45f*std::sin(i*4.85f)*f});
            fx.bar(a,a+Y*.123f,.019f,light(0xffb541,5,1-f));
        }
        auto mark=m.turn({0,0,s*(z+.04f)},s<0?0:pi);
        for(int i=-1;i<=1;++i)for(float q : {-1.f,1.f}) {
            float sign=b.vel.y>=0?1.f:-1.f;
            mark.bar({q*.36f*x,i*.42f*y,0},{0,(i*.42f+sign*.22f)*y,0},.087f,charge);
        }
    }
    auto pad=fx.offset(b.home+Y*.12f);
    pad.ring({},Y,1.86f,light(0xffbe47,2,.68f));
    pad.ring({},Y,2.02f,light(0xffe6a1,3,.28f));
    auto channel=world.offset(b.home);
    channel.box({0,.021f,0},{8.24f,.037f,3.09f},black);
    for(int k=-13;k<=13;++k)
        channel.box({k*.3f,.043f,0},{.123f,.017f,2.98f},graphite);
    for(float side : {-1.f,1.f}) {
        channel.box({side*4.08f,.055f,0},{.21f,.097f,3.45f},yellow);
        channel.box({0,.047f,side*1.52f},{8.14f,.056f,.094f},orange);
    }
}

void strikerMount(Model world,const Body& b,int level) {
    auto axis=world.offset(b.home+Y*8);
    if(level==4) {
        float s=b.home.z<12?-1.f:1.f;
        // Suspend the heads from the wall behind the landing. The open
        // central shaft remains clear of transverse beams during ascent.
        axis.box({0,0,s*7},{4.24f,3.8f,.55f},graphite);
        for(float side : {-1.f,1.f}) {
            float x=side*1.12f;
            axis.box({x,0,s*3.35f},{.48f,.59f,7.3f},yellow);
            axis.bar({x,1.52f,s*7},{x,.1f,s*1.21f},.33f,graphite);
            axis.pipe({x,-.33f,s*7},{x,-.33f,s*.79f},.09f,copper);
        }
    } else {
        float s=b.home.x>0?1.f:-1.f;
        axis.box({4*s,0,0},{8.9f,.61f,1.79f},midnight);
        axis.bar({8*s,3.4f,0},{0,.4f,0},.42f,graphite);
        for(float side : {-1.f,1.f})
            axis.box({4*s,.2f,side*.9f},{8.9f,.069f,.081f},yellow);
    }
    axis.box({0,.29f,0},{2.5f,.69f,1.56f},gunmetal);
    axis.disc({},Z,.48f,1.91f,graphite);
    for(float side : {-1.f,1.f})axis.disc({0,0,side*.98f},Z,.34f,.099f,yellow);
}

void striker(Model world,Model fx,const Body& b,float time) {
    Vec3 pivot=b.home+Y*8,up=norm(pivot-b.pos);
    Model m{world.batch,b.pos,norm(cross(up,Z)),up,Z};
    auto hot=light(b.state==1?0xffb02c:0xff3d13,b.state==1?6+3*std::sin(time*25):2);
    for(float s : {-1.f,1.f}) {
        m.pipe({0,0,s*.48f},{0,8,s*.48f},.093f,zinc);
        m.pipe({0,1,s*.48f},{0,4.2f,s*.48f},.161f,copper);
        m.pipe({0,6.9f,s*.48f},{0,8,s*.48f},.193f,graphite);
        m.box({0,5.25f,s*.48f},{.21f,.84f,.251f},orange);
    }
    m.disc({},Z,1.09f,1.25f,black);
    for(float s : {-1.f,1.f}) {
        m.disc({0,0,s*.61f},Z,.924f,.27f,gunmetal);
        m.disc({0,0,s*.74f},Z,.78f,.21f,copper);
        m.disc({0,0,s*.849f},Z,.54f,.076f,graphite);
        m.ring({0,0,s*.91f},Z,.416f,hot);
        m.disc({0,0,s*.92f},Z,.19f,.097f,hot);
        for(int i=-2;i<=2;++i) {
            auto plate=m.roll({},s*pi/2+i*.472f);
            plate.box({0,1,0},{.472f,.48f,1.49f},i%2?graphite:yellow);
            plate.box({0,1.29f,0},{.34f,.15f,1.27f},zinc);
            plate.box({0,1.34f,0},{.15f,.086f,1.38f},hot);
        }
    }
    if(b.state==1||b.state==2) {
        for(int i=-8;i<=8;++i)
            fx.box(b.home+Vec3{float(i),-1.53f,0},{.62f,.056f,.43f},light(0xff4116,3,.69f));
    }
}

void craneGirder(Model world,Model fx,const Body& b,float time) {
    auto m=world.offset(b.pos);
    float h=b.half.y,d=b.half.z,w=b.half.x;
    m.box({}, {2*w,1.93f*h,.35f*d},graphite);
    for(float side : {-1.f,1.f}) {
        m.box({0,side*h*.88f,0},{2*w,.24f*h,2*d},yellow);
        m.box({side*(w-.087f),0,0},{.17f,1.96f*h,2*d},graphite);
        m.box({side*(w-.26f),0,0},{.27f,2.053f*h,2.12f*d},orange);
        for(int i=-4;i<=4;i++) {
            float x=i*w*.20f;
            m.box({x,0,side*d*.5f},{.093f,1.78f*h,.84f*d},zinc);
            m.disc({x,0,side*.95f*d},Z,.05f,.046f,gunmetal);
        }
    }
    if(b.friendly || b.state==1 || b.stasis>0)return;
    const Finish signal=light(0xff3d13,3,.54f+.34f*std::sin(time*28));
    auto pad=fx.offset({b.pos.x,.09f,b.pos.z});
    for(float s : {-1.f,1.f}) {
        pad.box({0,0,s*d},{2*w,.036f,.1f},signal);
        pad.box({s*w,0,0},{.1f,.036f,2*d},signal);
        pad.bar({s*w,0,d},{-s*w,0,-d},.041f,signal);
    }
    // The shear leaves two dangling cables on the gantry. The glowing floor
    // projection stays on until impact, even after the cables have snapped.
    auto gantry=world.offset({0,24.21f,b.home.z});
    gantry.box({},{18.31f,.42f,1.13f},midnight);
    for(float s : {-1.f,1.f}) {
        gantry.box({s*9,.29f,0},{.89f,.82f,1.4f},yellow);
        float x=b.home.x+s*.67f*w;
        gantry.disc({x,-.21f,0},Z,.45f,.97f,graphite);
        gantry.disc({x,-.21f,-.5f},Z,.29f,.069f,orange);
        float released=clamp01((b.home.y-b.pos.y)*.25f);
        Vec3 end{x+s*released*std::sin(time*7),b.home.y+h+released*1.71f,b.pos.z};
        world.pipe({x,24.02f,b.home.z},end,.041f,gunmetal);
        world.box(end,{.21f,.31f,.82f},gunmetal);
        world.box(end+Y*.17f,{.14f,.061f,.88f},red);
    }
}

void resonator(Model m, float time, float pulse) {
    float stress=clamp01(1-pulse/.67f);
    m.box({}, {1.86f,6,1.65f},cast);
    for(int k=0;k<8;++k) {
        float height=.742f*k-2.59f;
        auto slab=m.roll({.067f*stress*std::sin(time*68+k),height,0},stress*std::sin(k*21.f)*.043f);
        slab.box({},{2,.68f,1.81f},concrete);
        for(float s : {-1.f,1.f}) {
            slab.box({0,-.339f,.93f*s},{1.91f,.048f,.094f},
                light(0xff630c,stress*3+.07f));
            slab.box({0,.116f,.956f*s},{1.84f,.175f,.091f},cast);
            slab.box({s*.9f,0,s*.931f},{.082f,.68f,.13f},k%4==0?orange:graphite);
        }
    }
    for(float h : {-2.94f,2.94f})m.box({0,h,0},{2.09f,.12f,2.09f},midnight);
    for(float s : {-1.f,1.f}) {
        Vec3 prev={.18f,-2.97f,1.019f*s};
        for(int j=1;j<=16;++j) {
            Vec3 p{.4f*std::sin(j*3.8f),j*.37f-2.97f,prev.z};
            m.bar(prev,p,.043f+.036f*stress,stress>.71f?red:graphite);
            prev=p;
        }
    }
}

void gateLock(Model m,const Body& b,float t,float age) {
    float w=b.half.x,h=b.half.y,d=b.half.z;
    float open=clamp01(age/.62f);
    float travel=w*open*(2-open);
    for(float s : {-1.f,1.f}) {
        auto door=m.offset({s*travel,0,0});
        auto wing=door.offset({s*w*.5f,0,0});
        wing.box({},{w,2*h,2*d},graphite);
        for(int i=0;i<8;i++) {
            float y=h*(i*.25f-.875f);
            wing.box({0,y,-d},{w-.24f,h*.24f,.11f},gunmetal);
            wing.box({.26f*s*w,y,-d-.084f},{.57f,h*.25f,.18f},yellow);
        }
        door.box({s*.25f,0,-d-.09f},{.31f,2*h,.18f},black);
        door.box({s*.25f,0,-d-.21f},{.071f,2*h,.069f},open>0?lamp:red);
        door.box({.2f*w*s,1.65f-h,-d-.26f},{w*.39f,.48f,.28f},orange);
        for(int i=0;i<5;i++)
            door.box({s*(w*.14f+.42f*i),1.65f-h,-d-.42f},{.12f,.4f,.052f},black);
    }
    auto lock=m.offset({0,1.65f-h+open*4.8f,-d-.35f-open*4.3f}).turn({},open*7);
    lock.disc({},Z,1.25f,.34f,graphite);
    lock.disc({0,0,-.18f},Z,1.03f,.11f,copper);
    lock.disc({0,0,-.25f},Z,.73f,.11f,black);
    lock.disc({0,0,-.34f},Z,.47f,.11f,light(0xff6419,3+std::sin(t*12)));
    lock.ring({0,0,-.32f},Z,.83f,lamp);
    for(int i=0;i<8;i++)
        lock.roll({},i*tau/8).disc({0,1.1f,-.19f},Z,.086f,.064f,zinc);
}

// Ribbed concrete face under alternating hydrostatic and rotor loads. Adjacent
// panels flex together while damaged joints lag the primary oscillation.
void damFace(Model world,const State& s) {
    float fade=s.finale>0?std::exp(-s.finale*2.7f):1.f;
    float phase=s.spin*2;
    for(int i=-7;i<=7;++i) {
        float depth=58+.053f*i*i-.51f*fade*std::sin(phase+i*.42f);
        auto bay=world.offset({i*4.f,12,depth});
        bay.box({},{3.99f,40,1.45f},cast);
        bay.box({1.77f,0,-.77f},{.36f,40,.44f},concrete);
        for(int j=-4;j<=4;++j)
            bay.box({-.13f,j*4.4f,-.79f},{3.43f,4.27f,.24f},concrete);
        bay.box({0,9,-.92f},{3.98f,1.11f,.12f},cobalt);
        bay.box({0,8.21f,-.93f},{3.99f,.17f,.12f},orange);
        bay.box({0,18.86f,-.97f},{4,1.02f,.82f},graphite);
        if(std::abs(i)>4)continue;
        Vec3 last{0,18,-1.f};
        for(int k=1;k<=32;++k) {
            float x=.9f*std::sin(k*2.419f+i*8.46f)+.47f*std::cos(k*.594f);
            Vec3 end{x,18-k*.927f,-1.04f};
            float width=.11f+.045f*fade*std::sin(k*.32f+phase);
            bay.bar(last,end,width,graphite);
            if(k%3==0)bay.bar(end,end+Vec3{x*.53f,.52f,-.03f},width*.63f,graphite);
            last=end;
        }
    }
}

void rotorFailure(Model shell,Model fx, Vec3 core,float time,float angle) {
    // All rotor sectors inherit angular momentum. Opposed axial forces peel
    // the teeth apart before gravity settles the fragments onto the deck.
    auto hub=shell.offset({0,-3,0});
    hub.disc({0,0,1.31f},Z,3.54f,2.37f,graphite);
    hub.disc({},Z,2.77f,.42f,black);
    hub.disc({0,0,-.71f},Z,.76f,1.25f,gunmetal);
    hub.ring({0,0,-1.37f},Z,.64f,copper);
    for(int k=0;k<24;k++) {
        float a=angle+k*tau/24;
        float age=std::max(0.f,time-.006f*(k%7));
        Vec3 d=dial(a),v=dial(a+pi/2)*(6.2f+.57f*(k%4))+d*(1.f+(k%5)*.81f);
        v.y+=3.8f;
        v.z=-2.9f-(k%6)*1.1f;
        Vec3 initial=d*2.79f-Z*2.62f;
        float fall=(v.y+std::sqrt(v.y*v.y+42*(core.y+initial.y-.61f)))/21;
        float t=std::min(age,fall),spin=t*(2.5f+.31f*(k%6));
        Vec3 p=initial+v*t-Y*(10.5f*t*t);
        p.x=std::clamp(p.x,-9.41f,9.41f);
        auto sector=hub.roll(p,a+spin).turn({},spin*.86f);
        sector.box({},{.66f,1.22f,.58f},graphite);
        sector.box({0,.71f,0},{.52f,.56f,.58f},yellow);
        sector.box({0,0,-.31f},{.49f,.93f,.52f},copper);
        sector.disc({0,.31f,-.61f},Z,.146f,.117f,zinc);
        if(age<.43f)fx.bar(hub.at(p),hub.at(p-v*.051f),.053f,light(0xffc45b,6,1-age/.43f));
    }
    if(time<1.6f) {
        float fade=1-time/1.6f;
        Vec3 c=core-Z*3.61f;
        filament(fx,c,Z,2+time*29,.49f*fade,light(0xffe6a1,8,.95f*fade),96);
        filament(fx,c,Z,2+time*21,.19f*fade,light(0xffbc41,7,.82f*fade),96,angle,tau,true);
        filament(fx,c,Y,2+time*38,.32f*fade,light(0xfff2cd,8,.89f*fade),112);
        float r=.66f+time*46;
        fx.ball(c,{r,r,r},light(0xffe4a6,6,.24f*fade*fade));
        if(time<.64f) {
            float diameter=1+time*18;
            fx.ball(c,{diameter,diameter,diameter},light(0xfff9e3,11,.81f*(1-time/.64f)));
        }
    }
}
