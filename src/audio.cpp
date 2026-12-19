#include "audio.hpp"
#include "game.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <xaudio2.h>

namespace ib::sound {
constexpr int hz = 48000;
constexpr float tau = 2 * pi;
constexpr int samples(float seconds) { return int(seconds * hz + .5f); }
constexpr float unit(float x) { return std::clamp(x, 0.f, 1.f); }
float approach(float& x, float target, float rate) {
    x += rate * (target - x);
    if (std::abs(x)<1e-12f) x=0; // keep long releases out of denormal range
    return x;
}

struct Random {
    uint32_t seed{28543237};
    float noise() {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return int32_t(seed) * (1.f / 2147483648.f);
    }
};

struct Stereo {
    float l{}, r{};
    Stereo operator*(float x) const { return {l*x, r*x}; }
    Stereo operator+(Stereo b) const { return {l+b.l,r+b.r}; }
};

// Listener-space position, attenuation and the small subset of simulation data
// the audio callback needs. The callback never touches the game or allocates.
struct Source {
    float level{}, pan{};
};
struct Frame {
    bool playing{}, muted{true}, reset{};
    int flow{}, zone{};
    float power{}, heat{}, speed{}, walk{}, windPan{}, wave{};
    Vec3 pull{};
    Source incoming{}, stasis{};
    struct Trigger { Cue cue; Kind kind; float value; Source at; };
    std::array<Trigger,32> triggers{};
    int count{};

    void read(const State& s, const std::vector<Event>& events, bool active, bool mute) {
        *this = {};
        playing = active;
        muted = mute;
        const auto& p = s.player;
        auto right = Vec3{std::cos(p.yaw), 0, -std::sin(p.yaw)};
        auto source = [&](Vec3 pos) {
            const auto v = pos - p.eye();
            const float distance = length(v);
            return Source{unit((48-distance)/24) / (1 + .11f*distance), dot(right,norm(v))};
        };
        zone = p.pos.z < 34 ? 0 : p.pos.z < 65 ? 1 : p.pos.z < 105 ? 2 : 3;
        if (playing && !s.dead && !s.won) {
            flow = s.flowTime > 0 ? s.flow : 0;
            power = s.bank.power();
            heat = s.bank.heat;
            auto d = norm(s.bank.impulse);
            pull = {dot(d, right), dot(d, cross(p.aim(), right)), dot(d, p.aim())};
            speed = length(p.vel);
            windPan = dot(right, norm(p.vel));
            walk = p.grounded ? std::hypot(p.vel.x, p.vel.z) : 0;
            for (const Body& b : s.bodies) {
                if (!b.active || b.friendly) continue;
                if (b.stasis > 0) {
                    Source at = source(b.pos);
                    if (at.level > stasis.level) stasis = at;
                    continue;
                }
                if (b.kind==Kind::Wave && zone==3) {
                    float range = std::hypot(p.pos.x-b.pos.x,p.pos.z-b.pos.z);
                    wave = unit(1-std::abs(range-b.half.x)/7);
                }
                if (b.kind != Kind::Block && b.kind != Kind::Pendulum &&
                    b.kind != Kind::Shell && b.kind != Kind::Ram) continue;
                Source at = source(b.pos);
                at.level *= unit(length(b.vel) / 10) * unit(2 - length(b.pos - p.eye()) / 8);
                if (at.level > incoming.level) incoming = at;
            }
        }
        // Reserve room for combat cues even when hundreds of fragments hit
        // in one frame. Keep the loudest eight contacts for granular playback.
        for (auto& e : events) {
            if (e.cue == Cue::Clatter) continue;
            triggers[count++] = {e.cue,e.kind,e.value,source(e.pos)};
            if (count == int(triggers.size())) return;
        }
        const int start = count, end = std::min(int(triggers.size()), start + 8);
        for (auto& e : events) {
            if (e.cue != Cue::Clatter) continue;
            Source at = source(e.pos);
            at.level *= unit(e.value / 14);
            if (count < end) triggers[count++] = {e.cue,e.kind,e.value,at};
            else {
                auto softest = std::min_element(triggers.begin()+start, triggers.begin()+end,
                    [](auto& a, auto& b){ return a.at.level < b.at.level; });
                if (softest->at.level < at.level) *softest = {e.cue,e.kind,e.value,at};
            }
        }
    }
};

// Parametric head-related transfer function for the bank. Woodworth interaural
// delay for an 8.75 cm head radius, far-ear low pass, then a short pinna
// reflection giving an elevation-dependent spectral notch on both ears.
struct Head {
    float history[64]{}, delay{}, side{}, height{}, front{}, left{}, right{};
    int cursor{};
    float read(float offset) const {
        int n = int(offset);
        return std::lerp(history[(cursor-n)&63], history[(cursor-n-1)&63], offset-n);
    }
    Stereo filter(float x, Vec3 dir, float targetDelay) {
        approach(delay, targetDelay, .004f);
        approach(side, dir.x, .004f);
        approach(height, dir.y, .004f);
        approach(front, dir.z, .004f);
        cursor = (cursor+1)&63;
        history[cursor] = x;
        auto ear = [&](float sign, float& shadow) {
            const float opposite = unit(-sign*side);
            const float lag = std::max(0.f,-sign*delay);
            float s = read(lag) + .36f * read(lag + 3.8f - 1.6f*height);
            float brightness = (.63f + .27f*front + .15f*height) * (1 - .84f*opposite);
            return approach(shadow,s,brightness) * (.78f + .24f*sign*side + .1f*front);
        };
        return {ear(-1,left), ear(1,right)};
    }
};

// Sparse stereo impulse responses. Early image sources at the walls, roof
// and endplates precede a seeded velvet-noise tail. All-pass diffusion before
// convolution increases echo density without thousands of taps per sample.
struct Concrete {
    struct Tap { int delay; Stereo gain; };
    struct Room {
        std::array<Tap,128> taps{};
        Room(float width, float height, float depth, float rt60, float wet) {
            auto tap = [&](int i, float t, float l, float r) {
                taps[i] = {samples(t), Stereo{l,r}*wet};
            };
            tap(0,width/343, .24f,.08f);
            tap(1,width/343+.0032f, .07f,.23f);
            tap(2,2*height/343, .14f,.13f);
            tap(3,depth/343, -.11f,.17f);
            Random rng;
            for (int i=4; i<int(taps.size()); ++i) {
                float fraction = (i-3.5f+.45f*rng.noise()) / (taps.size()-4);
                float t = .042f + fraction * (rt60-.042f);
                float gain = .17f * std::exp(-6.908f*t/rt60);
                Stereo reflection{rng.noise(),rng.noise()};
                tap(i,t,reflection.l*gain,reflection.r*gain);
            }
        }
    };
    // Effective widths span the inner decks or the outer concrete ribs.
    const Room rooms[4] = {{20,15.5f,39,.88f,.58f},{37,25,31,2.4f,.79f},
                           {20,12.5f,40,1.58f,.68f},{37,22,37,2.18f,.76f}};
    std::array<float,131072> line{};
    int pos{}, zone{}, previous{};
    float blend{1}, low{}, high{};
    struct Diffuser {
        float line[1024]{};
        int pos{};
        float tick(float x,int n) {
            float y = line[pos] - .68f*x;
            line[pos] = x + .68f*y;
            if (++pos == n) pos = 0;
            return y;
        }
    } d[4];
    Stereo convolve(int index) const {
        Stereo sum;
        for (const auto& tap : rooms[index].taps)
            sum = sum + tap.gain * line[(pos-tap.delay)&131071];
        return sum;
    }
    Stereo tick(float send,int room) {
        if (room != zone) { previous = zone; zone = room; blend = 0; }
        float x = approach(low,send,.51f);
        x -= approach(high,x,.007f);
        float diffuse = d[0].tick(x,181);
        diffuse = d[1].tick(diffuse,313);
        diffuse = d[2].tick(diffuse,571);
        diffuse = d[3].tick(diffuse,953);
        pos = (pos+1)&131071;
        line[pos] = .42f*x + .85f*diffuse;
        auto y = convolve(zone);
        if (blend >= 1) return y;
        blend += 1.f / samples(.2f);
        return y*blend + convolve(previous)*(1-blend);
    }
    void clear(int room) {
        line.fill(0);
        low=high=0;
        pos=0;
        zone=previous=room;
        blend=1;
        for (auto& a : d) a = {};
    }
};

// Each mallet strike, crack or impact is a few damped vibrational modes
// plus a short band-limited noise transient. Frequencies are set per event.
struct Mode {
    int wait{}, remaining{};
    Stereo gain;
    float re{}, im{}, cosine{}, sine{}, noiseLP{}, cutoff{};
    float tick(Random& rng) {
        if (wait > 0) { --wait; return 0; }
        --remaining;
        if (cutoff > 0) {
            re *= cosine;
            return re * approach(noiseLP, rng.noise(), cutoff);
        }
        const float r = re*cosine - im*sine;
        im = re*sine + im*cosine;
        re = r;
        return im;
    }
};

struct Strikes {
    std::array<Mode,96> modes{};
    int count{};
    void start(float freq, float gain, float tail, float pan, float delay, float cutoff) {
        if (gain < .00001f) return;
        int index = count;
        if (count < int(modes.size())) ++count;
        else {
            auto level = [](const Mode& m){ return std::abs(m.re) + std::abs(m.im); };
            index = int(std::min_element(modes.begin(),modes.end(),
                [&](auto& a, auto& b){ return level(a) < level(b); }) - modes.begin());
            if (level(modes[index]) > gain) return;
        }
        const int n = std::max(1,samples(tail));
        float damp = std::exp(-6.f/n);
        float a = tau*freq/hz;
        modes[index] = {samples(delay),n,{std::sqrt(unit(.5f-.46f*pan)),std::sqrt(unit(.5f+.46f*pan))},
                        gain,0,damp*std::cos(a),damp*std::sin(a),0,cutoff};
    }
    void ring(float freq,float gain,float tail,float pan=0,float delay=0) {
        start(freq,gain,tail,pan,delay,0);
    }
    void hiss(float gain,float cutoff,float tail,float pan=0,float delay=0) {
        start(0,gain,tail,pan,delay,cutoff);
    }
    void thump(float f, float gain, float pan=0, float delay=0) {
        ring(f,gain,.62f,pan,delay);
        ring(1.86f*f,.6f*gain,.18f,pan,delay);
        ring(4.4f*f,.45f*gain,.065f,pan,delay);
        hiss(gain,.32f,.11f,pan,delay);
    }
    void metal(float f, float gain, float tail, float pan=0, float delay=0) {
        ring(f,gain,tail,pan,delay);
        ring(1.516f*f,gain*.54f,tail*.48f,pan,delay);
        ring(2.824f*f,gain*.38f,tail*.26f,pan,delay);
        hiss(gain,.83f,.027f,pan,delay);
    }
    Stereo tick(Random& rng) {
        Stereo x;
        for (int i=0; i<count;) {
            auto& m = modes[i];
            x = x + m.gain*m.tick(rng);
            if (m.remaining == 0) m = modes[--count];
            else ++i;
        }
        return x;
    }
};

struct Oscillator {
    float phase{};
    float tick(float f) {
        phase += tau*f/hz;
        if (phase >= tau) phase -= tau;
        return std::sin(phase);
    }
};

struct Engine {
    Random rng;
    Head head;
    Strikes voices;
    Oscillator coil, gyro, steel, bronze, turbine, shock, lock;
    int drop{}, beat{}, untilBeat{}, gritTick{}, gritCount{}, foot{}, step{}, gravel{}, rollTick{};
    float gravelLevel{}, gravelPan{}, amp{}, frequency{38}, heat{}, master{};
    float rush{}, airL{}, airR{}, incoming{}, pass{}, tension{}, windPan{}, sourcePan{};
    float wave{}, hold{}, holdPan{};
    Stereo sweep;
    bool accent{};

    void trigger(const Frame::Trigger& e) {
        auto& v = voices;
        const float g = e.at.level, p = e.at.pan;
        switch (e.cue) {
        case Cue::Perfect:
            accent = true;
            [[fallthrough]];
        case Cue::Catch:
            drop = samples(.045f);
            v.hiss(.46f,.95f,.023f,p);
            v.metal(1435,.19f,.14f,p,.006f);
            v.thump(62,.49f,p,.018f);
            v.metal(732,.078f,2.4f,p,.036f);
            v.ring(735,.028f,3.8f,-p,.036f);
            break;
        case Cue::Overheat:
            v.metal(178,.25f,.76f);
            v.hiss(.81f,.82f,.86f);
            [[fallthrough]];
        case Cue::Vent:
        case Cue::Fire: {
            const float speed = e.cue == Cue::Fire ? e.value : std::min(e.value,42.f);
            if (speed > 250) {
                v.hiss(1.05f,1,.022f);
                v.hiss(.57f,.72f,.24f,.2f,.007f);
                v.hiss(.52f,.8f,.17f,-.2f,.012f);
                v.thump(44,.69f,0,.026f);
                v.metal(1030+.6f*speed,.074f,2.7f,.13f,.043f);
                v.ring(336,.16f,.34f,-.11f,.058f);
            } else if (speed >= 60) {
                v.hiss(.75f,.56f,.22f);
                v.thump(96,.36f);
                v.metal(440+speed,.24f,.73f,.16f,.011f);
            } else {
                v.thump(32+.41f*speed,.61f);
                v.metal(83,.24f,1.3f,-.21f,.01f);
                v.hiss(.62f,.22f,.52f,.14f,.014f);
            }
            break;
        }
        case Cue::Break:
        case Cue::Kill:
            v.thump(52,.78f*g,p);
            v.hiss(.81f*g,.36f,1.1f,p);
            if (e.cue==Cue::Kill) v.metal(223,.62f*g,1.7f,p);
            else {
                gravel = samples(4.3f);
                gravelLevel = g;
                gravelPan = p;
                rollTick = 0;
            }
            break;
        case Cue::Hit:
            if (e.kind == Kind::Block) {
                v.thump(53,.52f*g,p);
                v.hiss(.32f*g,.18f,.39f,p);
            } else v.metal(328+e.value,.29f*g,.45f,p);
            break;
        case Cue::Clatter: {
            float t = .015f*(1+rng.noise());
            v.ring(980+580*rng.noise(),.13f*g,.092f,p,t);
            v.hiss(.22f*g,.76f,.076f,p,t);
            break;
        }
        case Cue::Charge: {
            float f = e.kind == Kind::Ram ? 117 : e.kind == Kind::Gyro ? 330 : 73;
            v.hiss(.44f*g,.48f,.78f,p);
            for (int i=0; i<3; ++i)
                v.metal(f*(1+.25f*i),g*(.28f+.14f*i),.52f,p,e.value*i*.38f);
            break;
        }
        case Cue::Shoot:
            v.thump(e.kind == Kind::Wave ? 34 : 92,.86f*g,p);
            v.hiss(.62f*g,.44f,.67f,p,.01f);
            break;
        case Cue::Jump:
            v.hiss(.28f,.28f,.32f);
            v.ring(153,.088f,.32f);
            break;
        case Cue::Land:
            v.thump(81,.16f+.15f*unit(e.value/22));
            foot = samples(.18f);
            break;
        case Cue::Whiff:
            v.hiss(.18f,.76f,.068f,.28f);
            v.ring(480,.047f,.23f);
            break;
        case Cue::Death:
            v.thump(35,.53f);
            v.metal(146,.17f,1.12f);
            v.metal(98,.22f,1.2f,0,.19f);
            break;
        case Cue::Win:
            v.metal(587.33f,.14f,3.9f,-.28f,.42f);
            v.metal(880,.12f,4.7f,.33f,.73f);
            [[fallthrough]];
        case Cue::Checkpoint:
            v.metal(220,.15f,1.5f,-.13f);
            v.metal(330,.16f,1.7f,.15f,.18f);
            break;
        }
    }

    void rhythm(int flow) {
        // Sixteenths at 108 bpm. Prepared wire against a three-beat steel cycle.
        if (--untilBeat > 0) return;
        untilBeat = samples(60.f/(4*108));
        if (accent) { voices.metal(1174,.08f,1.34f,.23f); accent = false; }
        const int n = beat % 16;
        if (beat%32==0 || (flow && (n==6 || n==12)))
            voices.thump(55,flow ? .102f : .048f);
        if (flow && beat%6==2) voices.metal(165,.05f,.56f,-.44f);
        if (flow>=2 && (n==3 || n==11)) voices.metal(439,.032f,.42f,.42f);
        if (flow>=3 && n%2==0) voices.hiss(.053f,.81f,.071f,n%4 ? .33f : -.33f);
        if (flow>=4 && beat%3==0) voices.ring(n%5 ? 220 : 293.66f,.05f,.35f);
        beat = (beat+1)%96;
    }

    void details(const Frame& f) {
        rhythm(f.flow);
        if (f.walk > 1 && --foot <= 0) {
            float p = (step++ % 2) ? .17f : -.17f;
            foot = samples(std::clamp(2.f/f.walk,.195f,.48f));
            voices.hiss(.113f,.38f,.085f,p);
            voices.ring(102+13*rng.noise(),.096f,.19f,p);
            voices.ring(305,.024f,.13f,p,.027f);
        }
        if (gravel > 0 && --gravel > 0 && --rollTick <= 0) {
            float a = gravel / float(samples(4.3f));
            float pan = std::clamp(gravelPan+.32f*rng.noise(),-1.f,1.f);
            float gain = a * a * gravelLevel;
            voices.ring(725+517*rng.noise(),.064f*gain,.087f,pan);
            voices.hiss(.12f*gain,.63f,.093f,pan);
            rollTick = samples(.006f+(.052f-.045f*a)*(1+rng.noise()));
        }
        if (f.power <= 0 || f.heat < .65f) gritTick = 0;
        else if (--gritTick<=0) {
            float stress = unit((f.heat-.65f)/.35f);
            voices.metal(1810+390*stress,.089f+.11f*stress,.118f,f.pull.x);
            gritTick = samples(.29f-.235f*stress);
            ++gritCount;
        }
    }

    Stereo load(const Frame& f, float targetHz, float targetDelay) {
        approach(amp, f.power>0 ? 1.f : 0.f, .003f);
        if (amp < .00001f) return {};
        approach(heat,unit((f.heat-.65f)/.35f),.002f);
        float base = coil.tick(approach(frequency,targetHz,.005f));
        float whine = gyro.tick(440+frequency*3.2f+head.height*163+head.front*67);
        float copper = .12f*base + .085f*std::sin(3*coil.phase) + .038f*whine;
        copper += .032f*std::sin(8*coil.phase+.8f*whine);
        // As the coil heats, add sidebands and the sizzle of saturated windings.
        copper += heat*(.042f*std::sin(27*coil.phase+2*whine)+.025f*rng.noise());
        return head.filter(copper*amp,f.pull,targetDelay);
    }

    Stereo atmosphere(const Frame& f) {
        float a = steel.tick(109.8f);
        float b = bronze.tick(110.3f);
        float c = turbine.tick(164.8f+.17f*b);
        approach(tension,f.flow*.25f,.00014f);
        Stereo x{.013f*a+.008f*b,.014f*b+.007f*a};
        x = x + Stereo{c,c}*(.007f+.022f*tension);
        approach(rush,unit((f.speed-4)/31),.00084f);
        approach(incoming,f.incoming.level,.002f);
        approach(windPan,f.windPan,.003f);
        approach(sourcePan,f.incoming.pan,.003f);
        float gust = (.006f+.174f*rush);
        x.l += gust*(1-.38f*windPan)*approach(airL,rng.noise(),.041f+.19f*rush);
        x.r += gust*(1+.38f*windPan)*approach(airR,rng.noise(),.041f+.19f*rush);
        float swoop = incoming*(.45f*approach(pass,rng.noise(),.082f+.18f*incoming)
                               + .056f*std::sin(2*turbine.phase+.4f*a));
        approach(wave,f.wave,.001f);
        float waveTone = shock.tick(52+64*wave);
        float surge = wave*(.11f*waveTone+.042f*std::sin(2*shock.phase));
        approach(hold,f.stasis.level,.00055f);
        approach(holdPan,f.stasis.pan,.002f);
        float resonance = .024f*hold*lock.tick(732+.75f*a);
        return x + Stereo{1-.77f*sourcePan,1+.77f*sourcePan}*swoop + Stereo{surge,surge}
                 + Stereo{1-.67f*holdPan,1+.67f*holdPan}*resonance;
    }
};

struct Mixer {
    Engine engine;
    Concrete room;
    Frame frame;
    float targetHz{}, targetDelay{};

    void submit(const Frame& f) {
        if (f.reset) {
            engine = {};
            room.clear(f.zone);
        }
        frame = f;
        targetHz = 38 + 57 * unit(std::log(std::max(500.f,f.power)/500) / std::log(70.f));
        float az = std::asin(std::clamp(f.pull.x,-1.f,1.f));
        targetDelay = (.0875f*hz/343.f)*(az+f.pull.x);
        for (int i=0; i<f.count; ++i) engine.trigger(f.triggers[i]);
    }

    void render(Stereo* output, int frames) {
        auto& e = engine;
        for (int i=0; i<frames; ++i) {
            e.details(frame);
            Stereo bed = e.atmosphere(frame);
            Stereo fx = e.voices.tick(e.rng);
            Stereo load = e.load(frame,targetHz,targetDelay);
            Stereo wet = room.tick(.5f*(fx.l+fx.r)+.19f*(bed.l+bed.r)+.1f*(load.l+load.r),frame.zone);
            // Let the relay clack and thump punch through a 45 ms vacuum.
            if (e.drop > 0) {
                float sweep = e.drop / float(samples(.045f));
                float alpha = .002f+.24f*sweep*sweep;
                approach(e.sweep.l,wet.l,alpha);
                approach(e.sweep.r,wet.r,alpha);
                wet = wet + e.sweep*(-sweep);
                float duck = std::min(1.f,sweep*4);
                bed = bed*(1-.92f*duck);
                wet = wet*(1-.800474f*duck); // -14 dB
                --e.drop;
            }
            approach(e.master,frame.muted ? 0.f : frame.playing ? .88f : .45f,.003f);
            auto limit = [](float x) { return x/std::sqrt(1+x*x); };
            Stereo mix = (bed+fx+wet+load)*e.master;
            output[i] = {limit(mix.l),limit(mix.r)};
        }
    }
};
}

namespace ib {
struct Audio::Output final : IXAudio2VoiceCallback {
    // One writer on the render thread, one reader on XAudio's mixing thread.
    // Keep game events between device callbacks even at high refresh rates.
    std::array<sound::Frame,64> queue;
    std::atomic<unsigned> head{}, tail{};
    bool restart{};
    sound::Mixer mixer;

    static constexpr int block = 480; // one 10 ms XAudio2 processing quantum
    std::array<sound::Stereo,block> pcm[4]{};
    unsigned next{};
    bool coInit{};
    IXAudio2* device{};
    IXAudio2MasteringVoice* bus{};
    IXAudio2SourceVoice* voice{};

    Output() {
        coInit = SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
        if (FAILED(XAudio2Create(&device,0,XAUDIO2_DEFAULT_PROCESSOR))) return;
        if (FAILED(device->CreateMasteringVoice(&bus,2,sound::hz,0,nullptr,nullptr,AudioCategory_GameEffects))) return;
        WAVEFORMATEX fmt{WAVE_FORMAT_IEEE_FLOAT,2,sound::hz,sound::hz*8,8,32,0};
        if (FAILED(device->CreateSourceVoice(&voice,&fmt,XAUDIO2_VOICE_NOPITCH,1,this,nullptr,nullptr))) return;
        if (FAILED(voice->Start(0,0))) {
            voice->DestroyVoice();
            voice = nullptr;
        }
    }
    ~Output() {
        if (voice) voice->DestroyVoice();
        if (bus) bus->DestroyVoice();
        if (device) device->Release();
        if (coInit) CoUninitialize();
    }
    void push(const Game& game, bool playing, bool muted) {
        if (!voice) return;
        auto w = head.load(std::memory_order_relaxed);
        if (w-tail.load(std::memory_order_acquire) == queue.size()) return;
        auto& frame = queue[w%queue.size()];
        frame.read(game.s,game.events,playing,muted);
        frame.reset = restart;
        restart = false;
        head.store(w+1,std::memory_order_release);
    }
    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32 bytes) override {
        if (bytes == 0) return;
        auto r = tail.load(std::memory_order_relaxed);
        auto w = head.load(std::memory_order_acquire);
        while (r != w) mixer.submit(queue[r++%queue.size()]);
        tail.store(r,std::memory_order_release);
        // Generate only what this pass needs so input changes have no extra
        // buffer of latency. XAudio retains a buffer until it is consumed.
        while (bytes > 0) {
            auto& out = pcm[next++%4];
            mixer.render(out.data(),block);
            XAUDIO2_BUFFER buffer{};
            buffer.AudioBytes = sizeof(out);
            buffer.pAudioData = reinterpret_cast<const BYTE*>(out.data());
            if (FAILED(voice->SubmitSourceBuffer(&buffer,nullptr))) return;
            bytes -= std::min(bytes,buffer.AudioBytes);
        }
    }
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnStreamEnd() override {}
    void STDMETHODCALLTYPE OnBufferStart(void*) override {}
    void STDMETHODCALLTYPE OnBufferEnd(void*) override {}
    void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
    void STDMETHODCALLTYPE OnVoiceError(void*,HRESULT) override {}
};

Audio::Audio() : output(std::make_unique<Output>()) {}
Audio::~Audio() = default;
bool Audio::available() const { return output->voice != nullptr; }
void Audio::reset() { output->restart = true; }
void Audio::update(const Game& game, bool playing, bool muted) {
    output->push(game,playing,muted);
}
}

#ifdef IB_AUDIO_TEST
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string>
#include <string_view>

// Human listening check using the production output path. Never play sound
// in CTest. First show the instructions and wait for an explicit start.
static int listeningTest() {
    using namespace ib;
    constexpr char keys[] = "lrudfb";
    constexpr const char* names[] = {"left","right","up","down","front","behind"};
    constexpr Vec3 directions[] = {{-1,0,0},{1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    std::cout << "Impulse Bank  /  Headphone check\n\n"
                 "Use stereo headphones at a comfortable volume. Each sample has\n"
                 "one direction and one thermal state. Listen for the vector pull,\n"
                 "the pitch and brightness of the coil, and fast ticking when hot.\n\n"
                 "L left    R right   U up     D down    F front    B behind\n"
                 "C cool    H hot\n\n"
                 "Enter both letters together, for example LH for left and hot.\n"
                 "Press Enter to hear a sample again or type Q to quit.\n"
                 "Press Enter to hear six labeled examples, then 12 blind trials. ";
    std::string answer;
    if (!std::getline(std::cin,answer) || !answer.empty()) return 0;
    Audio audio;
    if (!audio.available()) {
        std::cerr << "No working stereo playback device found.\n";
        return 2;
    }
    Game game;
    game.s = {};
    auto play = [&](int dir, bool hot) {
        game.s.bank.impulse = directions[dir]*35000;
        game.s.bank.heat = hot ? .91f : .45f;
        audio.reset();
        audio.update(game,true,false);
        Sleep(1400);
        audio.update(game,true,true);
        Sleep(120);
    };
    for (int i=0; i<6; ++i) {
        bool hot = i%2;
        std::cout << "\n  " << names[i] << (hot ? " + hot" : " + cool") << std::flush;
        play(i,hot);
    }
    std::cout << "\n\nPress Enter to begin the blind trials. ";
    if (!std::getline(std::cin,answer) || !answer.empty()) return 0;
    std::array<int,12> trials{};
    for (int i=0; i<12; ++i) trials[i]=i;
    std::shuffle(trials.begin(),trials.end(),std::mt19937{GetTickCount()});
    int directionScore=0, heatScore=0, both=0;
    for (int i=0; i<12; ++i) {
        int dir = trials[i]%6;
        bool hot = trials[i]>=6;
        std::cout << "\n  Trial " << i+1 << "/12  " << std::flush;
        play(dir,hot);
        for (;;) {
            std::cout << "L/R/U/D/F/B + C/H   " << std::flush;
            if (!std::getline(std::cin,answer)) return 0;
            for (char& c : answer) c = char(std::tolower(static_cast<unsigned char>(c)));
            if (answer=="q") return 0;
            if (answer.empty()) play(dir,hot);
            if (answer.size()==2 && std::string_view(keys).find(answer[0])!=std::string_view::npos
                && (answer[1]=='c' || answer[1]=='h')) break;
        }
        bool directionOK = answer[0]==keys[dir];
        bool heatOK = answer[1]==(hot ? 'h' : 'c');
        directionScore += directionOK;
        heatScore += heatOK;
        both += directionOK && heatOK;
    }
    std::cout << "\nCorrect out of 12\n  Direction  " << directionScore
              << "\n  Heat       " << heatScore << "\n  Both       " << both << "\n";
    return 0;
}

int main(int argc, char** argv) {
    if (argc==2 && std::string_view(argv[1])=="--blind") return listeningTest();
    if (argc>1) {
        std::cerr << "Run audio_tests [--blind]\n";
        return 2;
    }
    // Offline signal checks do not open an audio device.
    using namespace ib;
    using namespace ib::sound;
    auto check = [](bool ok,const char* label) {
        if (!ok) { std::fprintf(stderr,"Audio check failed | %s\n",label); std::exit(1); }
    };
    auto m = std::make_unique<Mixer>();
    auto s = std::make_unique<State>();
    Frame f;
    std::array<Stereo,480> pcm;
    auto lateEnergy = [&](int zone) {
        m->room.clear(zone);
        float level{};
        for (int i=0; i<2*hz; ++i) {
            Stereo wet = m->room.tick(i==0 ? 1.f : 0.f,zone);
            if (i>hz) level += wet.l*wet.l+wet.r*wet.r;
        }
        return level;
    };
    float shaft = lateEnergy(0), courtyard = lateEnergy(1);
    check(courtyard>1e-6f && courtyard>100*shaft,"concrete room tails differ after one second");
    m->room.clear(0);
    auto energy = [&](int blocks) {
        Stereo energy;
        for (int i=0; i<blocks; ++i) {
            m->render(pcm.data(),int(pcm.size()));
            for (auto v : pcm) {
                check(std::abs(v.l)<1 && std::abs(v.r)<1,"finite, limited output");
                energy.l += v.l*v.l;
                energy.r += v.r*v.r;
            }
        }
        return energy;
    };
    s->bank.impulse = {35000,0,0};
    f.read(*s,{},true,false);
    m->submit(f);
    check(std::abs(m->targetHz-95)<.01f && m->targetDelay>31,"heavy load and interaural delay");
    auto right = energy(40);
    check(right.r > 2.5f*right.l,"right vector energy");
    s->player.yaw = pi;
    f.read(*s,{},true,false);
    m->submit(f);
    auto left = energy(40);
    check(left.l > 2.5f*left.r,"listener-relative left vector energy");
    check(m->engine.gritCount==0,"cool bank");
    s->bank.impulse = {0,500,0};
    s->bank.heat = .66f;
    f.read(*s,{},true,false);
    m->submit(f);
    check(m->targetHz==38 && f.pull.y>.99f,"light load and elevation");
    energy(100);
    int warm = m->engine.gritCount;
    f.heat = .99f;
    m->submit(f);
    energy(100);
    check(warm>0 && m->engine.gritCount>3*warm,"thermal ticking accelerates");
    s->player.pos.z = 46;
    f.read(*s,{{Cue::Perfect}},true,false);
    m->submit(f);
    check(m->engine.drop==2160 && f.zone==1,"45 ms duck in pendulum vault");
    energy(5);
    check(m->engine.drop==0,"duck release");
    energy(9);
    check(!m->engine.accent,"quantized accent by next sixteenth");
    Stereo shots[3];
    int i=0;
    for (float speed : {28.f,131.f,420.f}) {
        f.read(*s,{{Cue::Fire,{},{},speed}},true,false);
        f.reset=true;
        m->submit(f);
        energy(2);
        shots[i++]=energy(23);
    }
    check(shots[0].l>shots[1].l && shots[2].l>shots[1].l,"distinct discharge envelopes");
    std::vector<Event> storm(512,{Cue::Clatter,{2,0,44},{},12});
    storm.push_back({Cue::Break,{0,0,49}});
    storm.push_back({Cue::Kill,{0,0,51}});
    f.read(*s,storm,true,false);
    check(f.count==10 && f.triggers[0].cue==Cue::Break,"prioritize kinetic events during fracture");
    auto t = std::chrono::steady_clock::now();
    for (int n=0; n<100; ++n) {
        m->submit(f);
        energy(1);
    }
    auto ms = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
    f.read(*s,{},false,true);
    f.reset=true;
    m->submit(f);
    check(energy(1).l==0 && m->engine.gravel==0,"silent hard reset");
    std::printf("Audio OK | left %.1f dB, right %.1f dB | 1 s fracture stress mix %.2f ms\n",
        10*std::log10(left.l/left.r),10*std::log10(right.r/right.l),ms);
}
#endif
