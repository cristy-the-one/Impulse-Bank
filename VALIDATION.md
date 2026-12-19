# Vertical slice validation

This build targets section 6.3 of the supplied Impulse Bank v1.0 specification. It uses the custom C++20 and DirectX 12 route, with a first-person camera to keep the capacitor, sightline and catch cues together. The scope is a single replayable arena. The post-MVP campaign, split bank, co-op, editor and online leaderboards are outside this build.

## Acceptance checks

| Gate | Result on the development host |
| --- | --- |
| 1. Kinetic chain | Passed with input-only playback. Catch a block, cross the 25 m gap while carrying momentum, breach the central pillar and destroy the first armored Sentinel with one slug. The test checks 4× flow and a live chain timer. |
| 2. Secondary shard | Passed on a separate route. Catch the charging Ram, break the pillar behind it, intercept a flying fragment and fire that same body into the exposed Ram. The test checks identity, mass-ratio speed and kill. |
| 3. Graphics and performance | The native 1440p hidden-window budget passed. 4K rendering and visible 2× and 3× generation are functional but fell short of the throughput targets. |
| 4. Responsiveness | Checkpoint and whole-arena restart passed. The restart test measured 4.35 ms from the local R handler through completion of the new GPU frame. Physical input-to-photon timing remains unmeasured. |
| 5. Audio readability | Automated direction, heat, envelope, impulse response, stress and reset checks passed. The human blind listening trial is pending. Run `audio_tests.exe --blind` with stereo headphones. |

The full route won in 1,782 fixed ticks (14.850 seconds of simulation), with four machines destroyed, two pillar breaches, three checkpoints and three clutch hits. This is a scripted sequence of controller inputs with immediate reactions. A human run can take longer. The suite also checks 36 combinations of approach, aim and jump timing, swept collision against a 10 mm plate, overheat, discharge caps, and deterministic replay after reset.

## Release measurements

These results come from Git revision `2b7e714` on an NVIDIA GeForce RTX 5080 Laptop GPU running driver 610.47. All six CTest checks passed with Streamline required. The performance test in that suite covers native 1440p. The additional 4K and visible Frame Generation runs reported successful feature activation and missed the performance budget.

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
- **Simulation and destruction.** The custom 120 Hz kernel uses swept collision tests and slot-ordered bounding volume hierarchies. A CPU test compares 1,280 queries with brute force. Player movement resolves contacts in sequence. The game stores one primary vector, heat, flow, timers, body IDs and the fracture cursor in a 53,908-byte snapshot. GPU compute generates and verifies 512 heavy sites against a CPU reference during startup. At breach time 128 proxies per pillar enter the simulation and can bounce, enter stasis and be fired. The heavy sites form a separate mass group. The game does not rank or continuously read back a live GPU rigid-body pool.
- **Rendering.** DXR inline rays produce one diffuse bounce, dynamic emissive lighting and glossy reflections. A depth prepass rejects occluded surfaces. A separate compute queue simulates up to 10,240 persistent fine fragments across four pillars. Mesh shaders cull and compact groups of four fragments, with instanced rendering as a fallback. Six support rays approximate jittered Voronoi cells. The fine pieces have analytic floor bounces and spin. Mutual rigid-body collisions, destructible wall and armor volumes, and ReSTIR GI reservoirs remain open.
- **Atmosphere.** A pair of FP16 128 × 64 × 128 volumes stores velocity and dust density. A compute shader advects the 40 m region around the player. Movement, discharges and breaches inject velocity. Airborne particles and the sun-shaft pass sample that field. The volume update uses the direct queue, while the independent queue handles shards.
- **Startup.** DXC compiles shaders during the build. The hidden `--prewarm` command creates a device-local pipeline library before play. The renderer checks driver and descriptor compatibility, recreates missing entries during loading and tolerates a read-only directory. The cache is specific to the machine and excluded from the ZIP. The release includes the SDK's production binaries and notices for local use. Public distribution and NVIDIA release review are outside this test.
- **Sound.** XAudio2 plays a procedural stereo mix with modeled head-related delays and filtering, four synthesized room responses, a 45 ms vacuum effect, heat ticks, velocity-driven wind and flow-dependent rhythm. These responses approximate the spaces and do not use measured personal HRTFs or acoustic ray tracing.
