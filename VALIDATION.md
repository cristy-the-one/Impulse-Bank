# Impulse Bank 0.3.0 • K-Range 04

The six-tier campaign follows the K-Range 04 attachment. The original four-chamber proving ground remains available through Watch Demo and the standalone benchmark. All tests below use the Windows x64 Release build. The current gameplay revision is `ea1be6b`.

## Campaign verification

All eight CTest checks passed in both the Streamline build and the SDK-free build. Each suite covered the campaign simulation, temporal data, physics, audio, controls, graphics, the original arena benchmark and a full six-tier rendering run.

The campaign test drives movement, aiming, catch, discharge and vent through the same 120 Hz simulation used in play. It repeats every tier from reset, checks the results for determinism and exercises checkpoint recovery. Separate cases check missed jumps, high vaults against the intact blast door, a mounted catch after 200 or 300 ms, the shaft lip and four invalid ways to hit the clutch. The rendered test advances through the actual menu, checks each clear, verifies the next tier and records a best time in an isolated profile.

Additional campaign tests at `2aaa676` passed on both builds. A centered hit at 250 m/s and an off-center hit at 420 m/s both deflected. A centered hit at 251 m/s destroyed the Gyro. A midair retry restored the first shaft landing and its facing direction, and the engineer completed the remaining seven decks. A separate disk check saved and reloaded all six records in a disposable Windows profile with a Unicode path.

| Tier | What the input route demonstrated | Checkpoints | Render FPS | GPU p99 | Wall p99 |
| --- | --- | ---: | ---: | ---: | ---: |
| Drop-Test Atrium | Suspended hammer crossing, blast door and one Ram-Rig | 1 | 364.4 | 5.25 ms | 5.89 ms |
| Spillway Galleries | Two 50 m launches and two returned shells | 2 | 343.4 | 4.42 ms | 4.72 ms |
| Ballistics Foundry | Two breaches, four kills, shard catches and 4× flow | 1 | 292.5 | 4.13 ms | 4.27 ms |
| Thermal Siphon | Eight counterweights, eight Strikers and a 400 m ascent | 8 | 275.9 | 4.26 ms | 4.57 ms |
| Acoustic Dampening Vault | Eight kills, four collapsing baffles and girder catches | 1 | 342.0 | 3.25 ms | 3.50 ms |
| Inertia Core | Three waves, two fall arrests, three perfect injections and rotor failure | 0 | 281.0 | 3.96 ms | 4.18 ms |

These are native 2560 × 1440 results with Streamline on an NVIDIA GeForce RTX 5080 Laptop GPU. All six tiers passed the original per-tier gates of 120 rendered FPS, 9.5 ms p99 GPU and wall intervals and 11.2 GB local memory. Peak sampled usage was 324.5 MiB. The hidden, muted, unpaced run submitted 14,026 frames including the shutdown sequence. It measures rendering capacity. Sustained visible frame rates depend on display, driver, thermals and power limits.

The controls test passed menu navigation, mouse input buffering, focus loss, keyboard stepping, retry, tier selection and valid and damaged profile data. Restart took 4.12 ms from the local R handler through completion of the new GPU frame. The graphics test activated Quality and Balanced reconstruction, Reflex and 2× and 3× generation modes. Generated frame counts require a visible window.

### Additional 4K run

The extracted Windows package completed all six tiers at 3840 × 2160 with DLSS Balanced and Reflex Boost. The game checked that DLSS ran on every gameplay frame. At **90.3 rendered FPS overall**, this configuration missed the 120 FPS budget and the diagnostic returned a failing performance status. The per-tier averages were 89.9, 90.1, 89.2, 91.6, 92.7 and 88.1 FPS in route order. GPU p99 ranged from 13.34 to 21.62 ms. Peak sampled local memory reached 769.1 MiB. The same timing gates apply to both resolutions. Use native 1440p for the tested high-refresh configuration.

To reproduce the separate 4K check, run `ImpulseBank.exe --check-campaign --4k --dlss-balanced --reflex-boost`. Save any earlier `campaign.txt` before testing another mode.

### Soundtrack and playback

The supplied **Force-Field Rally** plays through the same stereo mixer as the machinery and suit. Its nominal gain is 0.18 before the master stage, with a 12 ms fade at either end of the loop. The music clock survives room changes and restarts. The score ducks with the catch effect and recedes during rotor failure. M controls the whole mix. A missing PCM file leaves the procedural soundscape available.

For the identical route, the effects-only render measured −19.3 LUFS and the full mix measured −19.2 LUFS with a −1.4 dB true peak. Subtracting the effects render from the full render gave −31.6 LUFS, about 12 LU below the effects. The automated test checks channel balance, continuity, mute and the end fade. The extracted ZIP produced a sample-for-sample match with the movie's source mix. A human stereo headphone trial remains open.

The walkthrough contains 3,509 rendered video frames at 30 FPS and 5,614,400 stereo sample frames at 48 kHz. This gives 116.97 seconds with fast scripted reactions, including a 3.2 second shutdown. The tier clock stops at the last injection. The movie skips menus and pads each tier to a complete video frame. Its duration is independent of benchmark throughput.

## Proving ground regression checks

| Gate | Result on the development host |
| --- | --- |
| 1. Kinetic chain | Passed with input-only playback. Catch a block, cross the 25 m gap while carrying momentum, breach the central pillar and destroy the first armored Sentinel with one slug. The test checks 4× flow and a live chain timer. |
| 2. Secondary shard | Passed on a separate route. Catch the charging Ram, break the pillar behind it, intercept a flying fragment and fire that same body into the exposed Ram. The test checks identity, mass-ratio speed and kill. |
| 3. Graphics and performance | The native 1440p hidden-window budget passed. 4K rendering and visible 2× and 3× generation are functional but fell short of the throughput targets. |
| 4. Responsiveness | Checkpoint and full restart passed. Physical input-to-photon timing remains unmeasured. |
| 5. Audio readability | Automated direction, heat, envelope, impulse response, stress and reset checks passed. The human blind listening trial is pending. Run `audio_tests.exe --blind` with stereo headphones. |

The full route won in 1,782 fixed ticks (14.850 seconds of simulation), with four machines destroyed, two pillar breaches, three checkpoints and three clutch hits. This is a scripted sequence of controller inputs with immediate reactions. A human run can take longer. The suite also checks 36 combinations of approach, aim and jump timing, swept collision against a 10 mm plate, overheat, discharge caps, and deterministic replay after reset.

The current native 1440p proving ground run averaged 298.7 rendered FPS, with GPU p99 at 5.38 ms and wall p99 at 5.75 ms. The cached build started in 2.85 seconds. The driver reported 4.83 ms median and 10.89 ms p99 from simulation start to GPU completion.

## Historical 0.2 measurements for the original proving ground

These results come from Git revision `2b7e714` on an NVIDIA GeForce RTX 5080 Laptop GPU running driver 610.47. All six CTest checks then available passed with Streamline required. The additional 4K and visible Frame Generation runs reported successful feature activation and missed the performance budget. These results cover the earlier demo only.

| Mode | Render input | Render FPS | FG presentations/s | GPU p99 | Wall p99 | Peak sampled VRAM |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1440p native, Reflex On | 2560 × 1440 | 303.5 | Off | 5.41 ms | 5.80 ms | 324 MiB |
| 4K Quality, Boost | 2560 × 1440 | 83.0 | Off | 20.30 ms | 21.10 ms | 784 MiB |
| 4K Balanced, Boost | 2227 × 1253 | 92.4 | Off | 19.21 ms | 20.57 ms | 768 MiB |
| 1440p Quality, 2×, Reflex On | 1707 × 960 | 80.5 | 161.0 | 10.75 ms | 33.46 ms | 1,121 MiB |
| 1440p Balanced, 3×, Boost | 1485 × 835 | 64.6 | 193.9 | 8.68 ms | 33.57 ms | 1,130 MiB |

The benchmark plays the same 1,782 ticks with one real render per tick, unpaced and muted. Throughput divides the number of renders by elapsed wall time. GPU timestamps cover the direct queue from visibility through the HUD, including the join with asynchronous shard work. The CSV matches each readback to its submitted tick and drains both back buffers at the end. Wall intervals include CPU preparation and swap-chain submission. The driver reports generated and real presentations separately from the game's render count. Interpolation and scanout occur outside the game's GPU timestamp range.

- **Native.** The renderer reused all 13 cached pipelines, started in 2.42 seconds, submitted 1,496 asynchronous fracture updates, updated the velocity grid on all 1,782 ticks and used mesh shaders. The largest measured GPU interval was 6.01 ms. The route used a hidden window. This test measures throughput and does not establish a sustained lock on a visible monitor.
- **4K.** Both hidden runs evaluated DLSS for every gameplay frame, with one additional evaluation during warm-up. The 120 FPS goal allows 8.33 ms per frame. Reconstruction alone averaged 6.25 ms in Quality and 5.85 ms in Balanced. It exceeded 11 ms at p99 in both runs. The measured system reported a software power limit and about 55 W during portions of the tests. No system or power settings were changed.
- **Generation.** The SDK reported 3,564 and 5,346 presentations from 1,782 renders with 2× and 3× selected, respectively. A hidden window had reported only one presentation per render, so the two generation checks used visible windows. Those runs do not establish 240 Hz scanout. The test checks the achieved multiplier independently from throughput.
- **Latency.** The native run submitted 1,782 sleeps, 10,692 Reflex markers and 1,782 unjittered camera samples. From 1,764 valid driver records, the interval from simulation start to GPU completion was 4.69 ms median and 10.33 ms p99. Physical mouse input and display response require a separate measurement. The test cannot certify the 18 ms click-to-photon target.
- **Budget limits.** DXGI local memory is sampled periodically. Short-lived allocations may fall between samples. These measurements do not certify every driver version, sustained power profile or cold-cache launch.

## Implementation and remaining work

- **NVIDIA integration.** The project uses the [Streamline 2.14.16 production SDK](https://github.com/NVIDIA-RTX/Streamline/releases/tag/v2.14.16) with a pinned interposer digest and Windows signature validation. The renderer supplies jitter, depth, camera and object motion, unclipped HDR input, separate UI and HUD-free color. The graphics test switches modes through the game menu, checks active settings, history resets, camera data and markers, and returns to native. [NVIDIA Reflex 2 Frame Warp](https://developer.nvidia.com/performance-rendering-tools/reflex) requires runtime access beyond the public SDK. The available feature is Reflex Low Latency.
- **Simulation and destruction.** The custom 120 Hz kernel uses swept collision tests and slot-ordered bounding volume hierarchies. A CPU test compares 1,280 queries with brute force. Player movement resolves contacts in sequence. The game stores the tier, bank, heat, flow, timers, body IDs and fracture cursor in a 59,052-byte snapshot. GPU compute generates and verifies 512 heavy sites against a CPU reference during startup. At breach time 128 proxies per pillar enter the simulation and can bounce, enter stasis and be fired. The heavy sites form a separate mass group. The game does not rank or continuously read back a live GPU rigid-body pool.
- **Rendering.** DXR inline rays produce one diffuse bounce, dynamic emissive lighting and glossy reflections. A depth prepass rejects occluded surfaces. A separate compute queue simulates up to 10,240 persistent fine fragments across four pillars. Mesh shaders cull and compact groups of four fragments, with instanced rendering as a fallback. Six support rays approximate jittered Voronoi cells. The fine pieces have analytic floor bounces and spin. Mutual rigid-body collisions, destructible wall and armor volumes, and ReSTIR GI reservoirs remain open.
- **Atmosphere.** A pair of FP16 128 × 64 × 128 volumes stores velocity and dust density. A compute shader advects the 40 m region around the player. Movement, discharges and breaches inject velocity. Airborne particles and the sun-shaft pass sample that field. The volume update uses the direct queue, while the independent queue handles shards.
- **Startup.** DXC compiles shaders during the build. The hidden `--prewarm` command creates a device-local pipeline library before play. The renderer checks driver and descriptor compatibility, recreates missing entries during loading and tolerates a read-only directory. The cache is specific to the machine and excluded from the ZIP. The release includes the SDK's production binaries and notices for local use. Public distribution and NVIDIA release review are outside this test.
- **Sound.** XAudio2 mixes the score with modeled head-related delays and filtering, ten synthesized room responses, a 45 ms vacuum effect, heat ticks, velocity-driven wind and flow-dependent rhythm. These responses approximate the spaces and do not use measured personal HRTFs or acoustic ray tracing.
