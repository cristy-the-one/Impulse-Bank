# IMPULSE BANK
## Standalone Game Design & Technical Requirements Specification

**Genre:** Physics-Driven Kinetic Action-Platformer  
**Target Platform:** High-End PC (Reference Hardware: NVIDIA GeForce RTX 5080, Blackwell / SM120, 16 GB VRAM)  
**Visual Identity:** Sunlit Brutalist-Industrial Precision (Grounded, Architectural, Non-Cute, Non-Grimdark)  
**Document Status:** Standalone v1.0 — Ready for Vertical Slice Kickoff  

---

## 1. Executive Thesis: Why This Game Exists

### 1.1 What Is Broken in Modern Action-Platformers
Most modern action-platformers treat physics as surface decoration:
- **Scripted knockback and arbitrary cooldowns:** Attacks apply canned impulse curves independent of mass or velocity, and abilities are gated by abstract mana bars that carry no physical consequence.
- **Disconnected combat and traversal:** Jumping, dashing, and attacking live in separate rule systems rather than emerging from one unified physical law.
- **Passive, cosmetic destruction:** Crumbling walls and flying debris vanish after two seconds and never feed back into gameplay.

### 1.2 The Core Innovation: Conserved Momentum as Physical Currency
**Impulse Bank** collapses combat, traversal, and environmental destruction into a single Newtonian invariant:

> **p = m · v**  *(Linear Momentum = Mass × Velocity)*

Equipped with a forearm-mounted **Impulse Capacitor**, the player steals linear momentum from moving objects—falling concrete blocks, swinging steel pendulums, charging industrial automatons, or incoming mortar shells—freezing them dead in midair and banking their vector momentum. That stored impulse can then be injected into any other mass:
- Inject a **2,500 kg boulder's** downward fall into a **0.15 kg tungsten slug** to fire it like a hypersonic railgun round.
- Absorb a **boss's charging tackle** and vent it into the floor beneath your boots to catapult across a 40-meter test shaft.
- Catch a **shattered concrete shard** mid-flight and redirect it to shear the support cable of an overhead crane.

### 1.3 Why It Becomes Spectacularly Fun and Addictive
1. **Risk-Reward Physical Weight (Vector Drag):** Stored momentum is *not* weightless. Holding high impulse generates continuous **Vector Drag** that physically pulls the player along the stored vector until discharged or vented. Greed kills—or lets a master player *Vector-Surf* across bottomless gaps by intentionally riding a stolen horizontal charge.
2. **Infinite Skill Expression via Mass-Ratio Alchemy:** Players do not memorize button combos; they read mass, velocity, and geometry in real time. Every hazard in the arena is simultaneously a lethal threat and free high-grade ammunition.
3. **Instant Mastery Loop:** Deterministic physics, razor-sharp 120+ FPS responsiveness, and **< 150 ms zero-load restarts** turn every combat chamber and traversal gauntlet into an addictive "one more run" speedrun sandbox.

---

## 2. Core Gameplay Loop & Mechanics Specification

### 2.1 The Six-Beat Kinetic Loop
Every encounter and platforming sequence runs on a continuous six-beat rhythm:

1. **READ:** Identify incoming mass and velocity vectors (audio cues, silhouette, dust trails, telegraph rings).
2. **CATCH:** Trigger the Impulse Capacitor within the arrest window to freeze the object dead in midair (`v → 0`) and extract `p = m · v`.
3. **BANK:** Hold the charge while managing **Vector Drag** and thermal buildup—using the pull to aid movement or bracing against it.
4. **REDIRECT / AMPLIFY:** Slew the stored vector toward a new target and choose the recipient mass (`m_target`) to control output velocity (`v_out = p_stored / m_target`).
5. **DISCHARGE:** Inject the impulse into a tungsten slug, an enemy, a fractured shard, a structural beam, or the floor beneath your feet.
6. **CHAIN:** Catch the resulting secondary debris, ricochets, or staggered enemies within the 2.8-second Harmonic Flow window to escalate speed, efficiency, and score.

![Kinetic Catch Arena Concept Art](./art/01-kinetic-catch-arena.png)
*Figure 1 — In-game action concept: arresting a massive falling concrete block dead in midair inside a sunlit brutalist proving ground. Gold-white containment rings telegraph stored vector magnitude and direction without HUD clutter.*

### 2.2 The Impulse Capacitor: Mechanical Rules & Equations

| Parameter / System | Specification | Gameplay Purpose |
| :--- | :--- | :--- |
| **Standard Catch Window** | `140 ms` active window (`220 ms` cooldown on whiff) | Forgiving enough for fluid combat; tight enough to prevent button-mashing. |
| **Perfect Catch Window** | First `45 ms` of impact contact | Zero thermal penalty, `+15%` over-bank efficiency, instantaneous vector slew, and crisp 65 ms hitstop. |
| **Mass-Ratio Formula** | `v_out = min(v_max, p_stored / m_target)` | Core alchemy: small target mass = hypersonic piercing slug; large target mass = heavy architectural battering ram. |
| **Velocity Ceiling (`v_max`)** | `420 m/s` (Mach ~1.22) for slugs; `42 m/s` for player launch | Guarantees deterministic continuous collision detection (CCD) and readable sightlines while feeling blistering fast. |
| **Capacitor Slots** | 1 Primary Bank (vertical slice); 2nd Split-Bank unlocked mid-campaign | Keeps early mental load razor-sharp; unlocks compound vector algebra later. |
| **Vector Slew Rate** | `540°/s` standard; instant snap on Perfect Catch | Gives massive stored impulses tangible gyroscopic inertia when re-aiming. |
| **Emergency Thermal Vent** | Automatic radial dump at `100%` heat (`4.5 s` at max load) | Prevents indefinite hoarding; blasts player backward along `-p` if mismanaged. |

#### Worked Mass-Ratio Examples
| Source Arrested | Source Mass & Speed | Banked Impulse (`p`) | Target Recipient | Resulting Output |
| :--- | :--- | :--- | :--- | :--- |
| Falling concrete block | `2,500 kg` @ `14 m/s` | `35,000 N·s` | `0.15 kg` tungsten slug | Clamped `420 m/s` hypersonic railgun shot (pierces armor + shatters rear concrete pillar) |
| Charging Ram-Rig enemy | `1,200 kg` @ `18 m/s` | `21,600 N·s` | Player floor-vent (`85 kg` + dampener) | Controlled `28 m/s` diagonal vault across 35 m chasm |
| Swinging steel pendulum | `4,000 kg` @ `9 m/s` | `36,000 N·s` | `900 kg` armored blast door | `40 m/s` launch—rips door off hinges and crushes enemies behind it |
| Incoming mortar shell | `35 kg` @ `45 m/s` | `1,575 N·s` | `12 kg` broken concrete shard | `131 m/s` improvised high-velocity shrapnel round |

### 2.3 Vector Drag & Vector-Surfing
Whenever banked impulse exceeds the neutral threshold (`p > 3,000 N·s`), the capacitor leaks a growing directional pull force directly into the player's kinematic controller:

> **F_drag(t) = k₀ · (1 + α · t²) · p_stored**

- **Hazard:** Holding a massive downward boulder impulse makes your jumps heavy and threatens to slam you through fragile grates. Holding a horizontal charge near a ledge pulls you toward the drop.
- **Mastery Technique (Vector-Surfing):** Jump off a platform while holding a horizontal boss charge; instead of fighting the drag, feather your air-brake and let the capacitor *tow* you across an otherwise uncrossable canyon, then dump the impulse downward at the far ledge to stick the landing.

### 2.4 Harmonic Flow & Kinetic Chain Reactions
- **Flow Window:** `2.8 seconds` between consecutive kinetic events (Catch, High-Velocity Discharge, Environmental Breach, or Enemy Shatter).
- **Flow Tiers (`1.0×` → `2.0×` → `3.0×` → `4.0×`):**
  - Widens micro-shard catch magnetism radius (`1.2 m` → `2.4 m`) so players can pluck flying concrete debris out of midair.
  - Reduces capacitor thermal accumulation rate by up to `35%`.
  - Dynamically unlocks higher rhythmic layers in the adaptive industrial-acoustic score.
- **Secondary Debris Harvesting:** Because fractured concrete and steel shards retain real mass, blasting a pillar creates an instant cloud of catchable, launchable kinetic ammunition.

### 2.5 Traversal & Platforming Synergies
- **Floor-Vent Super-Jump:** Discharge banked impulse into the ground at an oblique angle for high-speed vaults and wall-runs.
- **Midair Fall Arrest:** Catch any nearby falling weight—or vent an upward-banked vector—to cancel lethal terminal fall velocity on a dime.
- **Pendulum Harvesting:** Ride industrial counterweight pendulums, catching their peak swing impulse at the bottom of the arc to sling yourself into upper skylights.
- **Shrapnel-Stepping:** Freeze a massive falling slab in midair for `1.4 seconds` (residual stasis field after Catch) to use it as a temporary stepping stone before it resumes gravity.

### 2.6 Enemy & Boss Design (Kinetic Counterplay First)
No enemy is a passive health bar. Every adversary is an engineered kinetic machine with readable mass, velocity, and structural weak points:
1. **Ram-Rig (Heavy Linear Charger):** Telegraphs a hydraulic lock-in, then charges at `18 m/s`. *Counterplay:* Catch its tackle head-on to freeze it in place, bank `21,600 N·s`, and fire a tungsten slug straight through its exposed rear radiator.
2. **Mortar Hopper (Ballistic Lobber):** Fires high-mass steel shells on clean parabolic arcs. *Counterplay:* Free ammunition factory—catch shells mid-descent and redirect them into armored targets or use them for vertical launches.
3. **Pendulum Striker (Sweeping Area Denial):** Swings a chained tungsten counterweight. *Counterplay:* Catch the counterweight at apex to yank the striker off balance and expose its tether joint.
4. **Gyro-Sentinel (Armored Turret-Mech):** Deflects low-velocity debris with sloped armor; requires a hypersonic mass-ratio shot (`> 250 m/s`) to punch cleanly through its core.
5. **Boss — The Flywheel Colossus:** A towering 18-meter industrial test-automaton powered by a 40-ton internal flywheel. Players must survive its arena-shattering shockwaves, harvest momentum from collapsing structural columns, and repeatedly bleed/counter-inject impulse into its exposed flywheel clutch until it over-spins and shears apart.

![Hypersonic Pebble Discharge Concept Art](./art/02-railgun-pebble-discharge.png)
*Figure 2 — High-speed combat discharge: banked momentum injected into a tiny tungsten slug rips a refractive cyan-white shockwave tunnel through a concrete column and heavy industrial test-automaton, casting live emissive reflections onto the wet concrete floor.*

### 2.7 Crisp Game-Feel Tuning Parameters
| Feel Parameter | Target Value | Design Rationale |
| :--- | :--- | :--- |
| **Hitstop (Light / Heavy / Hypersonic)** | `30 ms` / `65 ms` / `110 ms` | Sells massive Newtonian energy transfer without breaking player rhythm. |
| **Input Buffer (Catch / Jump / Discharge)** | `120 ms` | Eliminates dropped inputs during hitstop or landing frames. |
| **Coyote Time** | `100 ms` | Preserves fair, aggressive edge-vaulting at high horizontal speeds. |
| **Camera Impulse Spring** | Critically damped (`ζ = 0.92`), directional FOV kick (`+6°` to `+14°`) | Communicates acceleration and hypersonic recoil without nausea. |
| **Instant Restart Latency** | **`< 150 ms`** (in-memory state snapshot rollback) | Zero loading screens; restarts reset physics, fractures, and enemy positions instantaneously for speedrun addiction. |

---

## 3. Look, Visual Direction & Atmosphere

### 3.1 Aesthetic Guardrails
- **Strictly NOT cute:** No chibi proportions, no toy-like shaders, no whimsical mascots, no pastel cozy palettes.
- **Strictly NOT generic grimdark:** No pitch-black corridors, no edgy gothic horror grime, no desaturated brown-grey mud, no neon-cyberpunk cliché overload.

### 3.2 Sunlit Brutalist-Industrial Precision
The world of **Impulse Bank** is a monumental, sunlit network of kinetic proving grounds—inspired by Swiss hydroelectric dams, aerospace structural test halls, and massive brutalist concrete laboratories.

- **Architecture & Scale:** Towering board-formed concrete vaults, cantilevered test bays, giant suspended steel pendulums, oxidized-copper electromagnetic induction coils, and wide roof louvers that slice crisp, bright natural daylight across the arena.
- **Material Palette:**
  - *Primary Structural:* Raw matte concrete, travertine aggregate, damp sealed test-floor concrete (for crisp ray-traced reflections).
  - *Mechanical Hardware:* Brushed tungsten, oxidized copper windings, riveted safety-yellow industrial steel, dark anodized aluminum.
  - *Functional Color Coding:* **Safety Orange (`#E85D04`)** marks interactive climbable catwalks, hazard edges, and player suit accents; **Industrial Cobalt (`#1D4E89`)** marks elevation scales, structural trusses, and kinetic conduit rails.
- **Kinetic Energy Palette (High-Readability at 120+ FPS):**
  - *Arrested / Banked Momentum:* Crisp **Gold-White (`#FFD166` → `#FFF8E7`)** geometric containment rings and fine plasma arcs.
  - *Hypersonic Discharge:* Blinding **Cyan-White (`#38BDF8` → `#FFFFFF`)** refractive Mach cones and ionized air-displacement tunnels.
  - *Thermal Over-Stress Warning:* Shifting amber-to-crimson copper glow directly on the player's gauntlet coils.

![Proving Ground Megastructure Vista Concept Art](./art/03-proving-ground-vista.png)
*Figure 3 — Architectural atmosphere: colossal sunlit brutalist proving grounds with suspended steel pendulums, oxidized-copper induction coils, cobalt structural trusses, and natural daylight cutting through mist.*

### 3.3 Diegetic Readability Over HUD Clutter
At 120+ FPS, players must read physics directly in world space:
- **Gauntlet Coil Telemetry:** The capacitor's exposed copper coils glow and vibrate proportional to stored thermal load; a crisp diegetic arc around the forearm shows vector direction.
- **Target Vector Rings:** Any high-mass object moving fast enough to be caught projects a subtle directional wake and faint geometric ring at its leading edge.
- **Minimal Screen HUD:** Only a thin, high-contrast bottom-corner impulse vector compass (`N·s` readout + thermal bar) and an optional speedrun timer toggle.

---

## 4. RTX 5080 (Blackwell / SM120, 16 GB VRAM) Technical Requirements

This specification is engineered to genuinely showcase and justify an **NVIDIA GeForce RTX 5080 (16 GB GDDR7, Blackwell / SM120)**—including both desktop and RTX 5080 Laptop 16 GB configurations—without wasteful brute-force overhead.

### 4.1 Performance & Latency Targets
| Target Mode | Resolution | Frame Rate Target | Latency & Pipeline |
| :--- | :--- | :--- | :--- |
| **Competitive Native** | `2560 × 1440` native | **Locked 120–144 FPS** (`≤ 8.33 ms` frame time) | **NVIDIA Reflex 2** + Frame Warp (`≤ 18 ms` click-to-photon) |
| **4K Precision** | `3840 × 2160` (DLSS 4 Quality / Balanced) | **Locked 120 FPS** | DLSS 4 Transformer SR + Reflex 2 |
| **Ultra-High Refresh** | `1440p` / `4K` (DLSS 4 + Optional MFG 2×/3×) | **240+ FPS** (for 240 Hz displays) | Opt-in only; competitive default remains native/SR + Reflex 2 |

#### 8.33 ms (120 FPS) GPU Frame Budget Breakdown (1440p Native / DLSS Quality)
| Pass | Budget (ms) | Notes |
| :--- | :---: | :--- |
| Async Compute: GPU Voronoi Fracture + Shard Physics + 3D Velocity Grid | `1.10 ms` | Overlapped concurrently with Shadow & Visibility passes |
| Mesh Shader Geometry + Visibility / G-Buffer | `1.65 ms` | Meshlets cull thousands of fractured concrete shards on GPU |
| Hardware RTGI (ReSTIR GI, 1-spp + temporal/spatial reuse) | `1.90 ms` | Captures skylight bounce + sudden plasma discharge bounce |
| Hardware RT Glossy Reflections (wet concrete, brushed steel, copper) | `1.25 ms` | Roughness-adaptive ray budget (`r < 0.45`) |
| Volumetric Skylight Shafts + Advected Dust / Shockwave Rings | `0.85 ms` | Sparse 3D froxel grid (`128×64×128`) driven by physics velocity field |
| Direct Lighting, Emissive Arcs, Post-Process, DLSS / AA & UI | `1.15 ms` | Includes refractive Mach-cone distortion & crisp tone mapping |
| **Headroom / Sync Margin** | **`0.43 ms`** | **Total: `8.33 ms` (Zero dropped frames during peak destruction)** |

### 4.2 GPU-Accelerated Physics & Gameplay-Active Voronoi Destruction
- **Hybrid Two-Tier Simulation:**
  - *Tier 1 (Deterministic CPU Core, 120 Hz fixed step):* Player kinematic controller, enemies, primary structural bodies, pendulums, and the Impulse Capacitor ledger. Guarantees rock-solid deterministic gameplay and `< 150 ms` state-snapshot restarts.
  - *Tier 2 (GPU Compute Physics):* Real-time **Voronoi micro-fracture** of concrete pillars, walls, and armor plates into **10,000+ persistent rigid shards**.
- **Gameplay-Active Shards (Not Confetti):** Up to **512 top-mass shards** (`0.5 kg – 40 kg`) synchronize lightweight proxy transforms back to the Tier 1 query acceleration structure (BVH), allowing the player to catch, freeze, and fire flying concrete chunks as improvised railgun shrapnel.
- **Deterministic High-Speed CCD:** Projectiles exceeding `60 m/s` execute continuous swept-ray / capsule intersection against both Tier 1 geometry and fracture volumes, guaranteeing zero tunneling through thin walls or fast-moving enemies.

### 4.3 Hardware Ray Tracing & Emissive Lighting
- **RTGI with Dynamic Emissive Bounce:** Brutalist concrete architecture relies on clean indirect bounce light. Hardware RTGI ensures that natural daylight shafts from roof louvers—and sudden cyan-white hypersonic discharge trails or gold-white frozen boulders—physically illuminate surrounding concrete alcoves in real time with zero baked lightmap limitations on destructible walls.
- **Ray-Traced Glossy Reflections:** Damp sealed concrete floors, brushed tungsten gauntlets, and oxidized copper coils reflect live shockwaves, flying shards, and skylight silhouettes accurately off-screen.

### 4.4 Disciplined 16 GB VRAM Budget
To run smoothly on both 16 GB desktop and laptop RTX 5080 GPUs with generous OS/driver headroom, peak VRAM usage is strictly capped at **≤ 11.2 GB**:

| Resource Pool | Peak Allocation | Discipline / Strategy |
| :--- | :---: | :--- |
| Geometry, Meshlets & Fracture Buffers | `1.8 GB` | Shared Voronoi template pools + GPU ring-buffered shard instances |
| Textures (BC7/BC6H Streaming Pool) | `3.6 GB` | High-res concrete/metal detail maps + virtual texture streaming |
| RT Acceleration Structures (BLAS/TLAS) | `1.4 GB` | Compacted BLAS for static architecture; fast-refit dynamic TLAS for shards |
| Render Targets, G-Buffer, ReSTIR Reservoirs | `2.1 GB` | FP16 / R11G11B10F packed targets; transient aliased heaps |
| Volumetric Froxels & Velocity Advection Grids | `0.6 GB` | Half-res temporal froxels + sparse velocity-field bricks |
| Audio Convolution, DLSS 4 / Reflex Scratch & Misc | `1.3 GB` | Fixed pre-allocated scratch arenas |
| **Total Peak VRAM** | **`10.8 GB`** | **`5.2 GB` safety headroom inside 16 GB VRAM** |

### 4.5 Zero-Stutter Pipeline Mandate
- **No runtime shader compilation hitching:** All DirectX 12 / Vulkan 1.4 Pipeline State Objects (PSOs) and RT shader binding tables are pre-baked offline and pre-warmed on startup with a progress bar (`< 12 seconds` cold boot on NVMe).
- **Mandatory Frame-Time Telemetry Gate:** Automated benchmark flythrough with simultaneous pillar fracture + hypersonic discharge must hold **99th-percentile frame time ≤ 9.5 ms** on an RTX 5080.

---

## 5. Soundscape & Sound Effects: Immersion-First Audio Design

In **Impulse Bank**, audio is not decorative ambiance—it is a **high-bandwidth physical sensor** that lets the player feel mass, vector direction, and structural stress faster than visual gauges can communicate.

### 5.1 Audible Kinetic Load (Diegetic Stereo Vector Pull)
When momentum is banked inside the Impulse Capacitor, a continuous parametric synthesizer generates an **Audible Kinetic Load**:
- **Sub-Bass Fundamental (`38–95 Hz`):** Scales cleanly with `log(p_stored)`. A 500 N·s catch hums like a taut transformer; a 35,000 N·s boulder catch rumbles with heavy, controlled chest-level pressure.
- **3D HRTF / Binaural Vector Pull:** The harmonic overtone layer (oxidized copper coil buzz + gyroscopic whine) pans and shifts in 3D space toward the **exact world-space direction of the stored vector**. When Vector Drag starts pulling you left toward a ledge, you *hear* the gravitational weight leaning left in your headphones before your eyes check the compass.
- **Thermal Grit Escalation:** As thermal stress climbs from 65% to 100%, crisp metallic ticking (expanding tungsten fins) and high-frequency harmonic saturation warn of impending emergency vent.

### 5.2 Catch / Arrest Foley (The "Newtonian Snap")
Freezing a multi-ton object dead in midair must feel physically impossible and intoxicatingly crisp:
1. **45 ms Vacuum Drop:** Instant, surgical ducking (`-14 dB` high-pass sweep) of surrounding room reverb the frame the catch connects—creating a brief acoustic pocket of absolute stillness.
2. **Electromechanical Lock:** Layered tungsten relay clack + heavy copper busbar thump.
3. **Resonant Containment Ring:** Clean, metallic harmonic sustain that holds while the object remains suspended in stasis.

### 5.3 Mass-Ratio Discharge Synthesis
Discharge audio is synthesized dynamically from the ratio `R = p / m_target`:
- **Low `R` (Heavy Architectural Throw / Floor-Vent):** Deep sub-seismic heave (`25–60 Hz`), air-piston whoosh, and low concrete groan.
- **Medium `R` (Shrapnel / Enemy Launch):** Punchy pneumatic thwack + resonant metallic clang.
- **High `R` (Hypersonic Tungsten Slug, `v > 250 m/s`):** Razor-dry supersonic whip-crack, zero-attack transient spike, refractive air-compression boom, and a lingering high-Q tungsten bell ring that echoes down the concrete hall.

### 5.4 Architectural Acoustics & Environmental Feedback
- **Real-Time Ray-Traced / Multi-Zone Convolution Reverb:** Every test hall's acoustic tail reflects its actual concrete volume and skylight openness—tight, slap-back echoes in narrow turbine corridors opening into cavernous, 2.4-second sunlit reflections in main pendulum vaults.
- **Persistent Debris Tails:** Hundreds of fractured concrete shards generate distance-attenuated, physically triggered clatter and gravel-roll audio beds that settle naturally over 3–5 seconds after a pillar shatters.
- **Velocity-Linked Wind Rush:** Player speed drives a subtle binaural air-shear filter during Vector-Surfing and floor-vent vaults, amplifying the sensation of raw velocity.

### 5.5 Adaptive Industrial-Acoustic Score
- **Instrumentation:** Prepared percussion (damped bass drums, struck steel I-beams, tensioned piano wire), bowed bronze/sheet-metal drones, and tight, dry analog sub-bass pulses. *Explicitly avoids generic EDM/dubstep drops or cluttered orchestral bombast.*
- **Harmonic Flow Locking:**
  - *Exploration / Read:* Minimalist atmospheric steel resonance and sparse pulse.
  - *Flow 1×–2×:* Crisp industrial polyrhythms lock into active combat tempo.
  - *Flow 3×–4×:* Percussion density tightens and harmonic tension rises cleanly; Perfect Catches trigger subtle pitched metallic accents quantized to the beat, turning skilled play into an involuntary musical performance.

---

## 6. System Architecture, Tech Stack & Getting Started

### 6.1 Recommended Engine & Stack Options
A team or solo systems engineer can execute this specification cleanly on either of two proven paths:

| Option | Stack | Strengths | Tradeoffs |
| :--- | :--- | :--- | :--- |
| **Path A (Fastest to Vertical Slice)** | **Unreal Engine 5.5+ (C++)** + Hardware Lumen RT + Custom HLSL Compute Shaders (Voronoi/Froxels) + NVIDIA Streamline (DLSS 4 / Reflex 2) + Wwise | Fastest path to photorealistic sunlit brutalist visuals, built-in mesh shaders (Nanite), and production audio/tooling. | Requires strict C++ discipline to bypass Blueprint overhead, disable heavy default post-FX, and maintain deterministic Tier 1 physics + `< 150 ms` snapshot resets. |
| **Path B (Maximum Engineering Control)** | **Custom C++20 / Rust Engine** + Vulkan 1.4 / DX12 + **Jolt Physics** (Tier 1) + Custom GPU Compute Shaders + ReSTIR GI + FMOD/Wwise | Total control over the 8.33 ms frame budget, zero engine bloat, trivial deterministic state snapshots, native mesh-shader fracture pipeline. | Higher upfront investment in asset pipeline, editor tooling, and RT denoiser integration (use NVIDIA NRD + Streamline SDK). |

**Recommendation:** Use **Path A (UE 5.5+ C++ with stripped-down rendering preset + custom Tier 1 deterministic physics wrapper)** if targeting a playable Vertical Slice in **12 weeks**; choose **Path B (Rust/C++ + Jolt + Vulkan 1.4 + NRD)** if building a long-term proprietary physics showcase studio.

### 6.2 Core Data Model (Minimal Deterministic Kernel)
```cpp
struct ImpulsePacket {
    Vec3  vector_ns;        // Conserved world-space linear momentum (N·s)
    float thermal_load;     // 0.0 -> 1.0 (triggers emergency vent at 1.0)
    float age_seconds;      // Drives quadratic Vector Drag curve
    bool  is_perfect_catch; // Grants instant slew + 15% over-bank efficiency
};

struct KineticBody {
    uint32_t body_id;
    float    mass_kg;
    Vec3     velocity_ms;
    float    stasis_timer_s;    // Remaining midair freeze time post-Catch
    uint8_t  material_class;    // Concrete, Tungsten, Steel, Copper, Organic
    bool     is_fracturable;    // Links to GPU Voronoi shard pool
};

struct ArenaSnapshot {
    // Fixed-size POD buffer (< 4 MB) enabling < 150 ms zero-load restarts
    PlayerState   player;
    uint32_t      body_count;
    KineticBody   bodies[512];
    EnemyState    enemies[32];
    uint32_t      fracture_seed;
};
```

### 6.3 Vertical Slice (MVP) Build Plan & Acceptance Criteria (12 Weeks)

#### Milestone 1 (Weeks 1–4): Kinetic Core & Feel Greybox
- Deterministic 120 Hz Tier 1 physics + player controller (coyote time, input buffer, floor-vent jumps).
- Working Impulse Capacitor: Catch/Freeze, Mass-Ratio Amplification (`v_out = p / m`), Vector Drag, Vector-Surfing, and `< 150 ms` snapshot restart.
- Greybox proving ground room with falling concrete blocks, tungsten slugs, and a moving pendulum.

#### Milestone 2 (Weeks 5–8): GPU Destruction, Combat & Audio Sensor
- GPU Voronoi fracture of concrete pillars with top-512 gameplay-active shards synced back for midair catching.
- Two complete enemy archetypes (**Ram-Rig** + **Gyro-Sentinel**) with telegraphed kinetic counterplay.
- Full parametric audio layer: Audible Kinetic Load (3D HRTF vector pull), 45 ms vacuum-drop Catch foley, mass-ratio discharge DSP, and concrete convolution reverb.

#### Milestone 3 (Weeks 9–12): RTX 5080 Sunlit Brutalist Polish & Vertical Slice Lock
- One complete, multi-level sunlit brutalist **Proving Ground Arena** (entry traversal shaft → pendulum courtyard → multi-pillar combat hall → mini-boss encounter).
- Full Hardware RTGI + RT Glossy Reflections + Volumetric Skylight/Dust Advection + DLSS 4 / Reflex 2 integration.
- Offline PSO pre-warming and automated performance/latency verification.

#### Vertical Slice Pass/Fail Acceptance Gates
1. **Core Loop Verification:** Player can arrest a falling boulder, bank its momentum, Vector-Surf across a 25 m chasm, and fire a single tungsten slug to shatter a concrete pillar and pierce an armored Gyro-Sentinel in one unbroken chain.
2. **Shard Gameplay Verification:** At least one concrete shard generated from a shattered pillar can be caught midair and discharged as a lethal secondary projectile.
3. **RTX 5080 Performance Gate:** Locked **≥ 120 FPS** (99th-percentile frame time ≤ 9.5 ms) at 1440p native with Hardware RTGI + RT Reflections + live pillar destruction, peak VRAM ≤ 11.2 GB, zero shader-compilation stutters.
4. **Responsiveness Gate:** Click-to-photon latency **≤ 18 ms** (Reflex 2 enabled); arena restart time **< 150 ms**.
5. **Audio Readability Gate:** Blind playtest confirms players can identify banked vector direction and impending thermal over-stress from audio cues alone with the HUD disabled.

---

## 7. Post-MVP Expansion Roadmap

Once the linear-momentum core is proven, **Impulse Bank** scales naturally into a deep franchise platform without bloating its core controls:

1. **Pillar 1 — Angular & Rotational Torque Banking (`L = I · ω`):**
   Arrest spinning turbines, industrial flywheels, or saw-blades to bank *angular momentum*. Inject it into projectiles for curved Magnus-effect shots, into enemies to send them spinning out of formation, or into jammed gearboxes to power open hidden vaults.
2. **Pillar 2 — Vector-Splitting Prisms & Conductive Surfaces:**
   Introduce deployable **Tungsten Split-Prisms** that divide one massive `35,000 N·s` impulse into a fan of 5 lethal sub-vectors, plus **Copper Busbar Walls** that reflect kinetic discharges cleanly with zero energy loss for trick-shot bank angles.
3. **Pillar 3 — Two-Player Kinetic-Relay Co-op:**
   Players pass a single impulse packet back and forth across colossal vertical test shafts—each Perfect Catch compounding `+15%` efficiency—ping-ponging momentum past single-capacitor limits to crack megastructure boss armor.
4. **Pillar 4 — Procedural Proving Ground Gauntlet & Ghost Leaderboards:**
   Endless seeded kinetic combat/traversal arenas with deterministic replay ghosts that render top players' luminous vector paths directly in 3D space so players can study and beat world-record lines.
5. **Pillar 5 — Physics Level Editor & Shareable Blueprints:**
   Lightweight in-game modular concrete-and-pendulum editor exporting compact JSON/binary blueprints (`< 100 KB`), enabling community-built kinetic puzzles, trick-shot ranges, and speedrun trials.

---

*Package Contents: `IMPULSE_BANK_REQUIREMENTS.md`, `IMPULSE_BANK_REQUIREMENTS.pdf`, and concept art plates `art/01-kinetic-catch-arena.png`, `art/02-railgun-pebble-discharge.png`, `art/03-proving-ground-vista.png`.*
