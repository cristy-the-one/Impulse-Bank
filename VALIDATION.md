# Vertical slice validation

This build targets section 6.3 of the supplied Impulse Bank v1.0 specification. It uses the custom C++20 and DirectX 12 route, with a first-person camera to keep the capacitor, sightline and catch cues together. The scope is a single replayable arena. The post-MVP campaign, split bank, co-op, editor and online leaderboards are outside this build.

## Acceptance checks

| Gate | Result on the development host |
| --- | --- |
| 1. Kinetic chain | Passed with input-only playback. Catch a block, cross the 25 m gap while carrying momentum, breach the central pillar and destroy the first armored Sentinel with one slug. The test checks 4× flow and a live chain timer. |
| 2. Secondary shard | Passed on a separate route. Catch the charging Ram, break the pillar behind it, intercept a flying fragment and fire that same body into the exposed Ram. The test checks identity, mass-ratio speed and kill. |
| 3. Graphics and performance | The native 1440p hidden-window render budget passed. The full requested rendering stack and a sustained visible-display lock remain unverified. |
| 4. Responsiveness | Checkpoint and whole-arena restart passed. The restart test measured 4.98 ms from the local R handler through completion of the new GPU frame. Physical input-to-photon timing remains unmeasured. |
| 5. Audio readability | Automated direction, heat, envelope, impulse response, stress and reset checks passed. The human blind listening trial is pending. Run `audio_tests.exe --blind` with stereo headphones. |

The full route won in 1,782 fixed ticks (14.850 seconds of simulation), with four machines destroyed, two pillar breaches, three checkpoints and three clutch hits. This is a scripted sequence of controller inputs with immediate reactions. A human run can take longer. The suite also checks 36 combinations of approach, aim and jump timing, swept collision against a 10 mm plate, overheat, discharge caps, and deterministic replay after reset.

## Recorded run

Measured on an NVIDIA GeForce RTX 5080 Laptop GPU with driver 610.47. The local CMake Release build at Git revision `60b7470` ran all four CTest targets serially. The game used a hidden DXGI swap chain, one frame per simulation tick, no presentation rate limit and muted output.

| Measurement | Observed |
| --- | ---: |
| Native resolution | 2560 × 1440 |
| Startup to client ready | 1.03 s |
| Mean render throughput | 253.8 frames/s |
| GPU frame time, 99th percentile | 4.98 ms |
| Wall interval, 99th percentile | 5.04 ms |
| Largest sampled GPU frame | 5.33 ms |
| Peak sampled process-local video memory | 267.4 MiB |
| Snapshot size | 53,908 bytes |
| Longest CPU reset in 1,000 iterations | 0.051 ms |

GPU timestamps bracket command-list work. Wall intervals include CPU preparation and swap-chain submission. The first two intervals are omitted while the timestamp buffers fill. DXGI local video memory is sampled every 30 submissions. Results vary with power limits, clock rates and driver state. This run cannot certify physical input latency, cold-cache startup, every transient allocation or the absence of all future driver stalls.

## Implementation boundaries

- **Simulation.** The 120 Hz kernel uses custom kinematics and swept tests in place of Jolt. It stores one primary vector, heat, flow, timers, body IDs and the fracture cursor in rewindable state. The compact array is scanned directly. There is no separate gameplay BVH.
- **Destruction.** Compute shaders pre-generate 512 heavy sites at startup. Readback is checked against the CPU reference in benchmark mode. At breach time 128 proxies per pillar enter the CPU simulation, where they can bounce, enter stasis and be fired. This avoids mid-frame GPU readback. A separate GPU pass evaluates up to 10,240 persistent fine fragments across all four pillars. Six support rays approximate jittered Voronoi cells. The fine pieces have analytic floor bounces and spin, without mutual rigid-body collisions. The heavy sites form a separate mass stratum. The engine does not rank a live GPU rigid-body pool by mass.
- **Rendering.** GPU instancing, hardware DXR inline rays for a diffuse bounce and glossy reflections, dynamic emissive light, shadow-map integration along view rays, airborne dust and HDR postprocessing are active. Shaders compile with DXC during the build. Pipeline objects are created before play. This is a single-bounce renderer without ReSTIR reservoirs, mesh shaders, asynchronous compute queues, a 3D fluid grid or offline driver-specific PSO caches.
- **NVIDIA features.** The supplied package contains requirements and concept art. No Streamline SDK was found in the local development tools. This build renders natively. DLSS 4, Multi Frame Generation, Reflex 2 and Frame Warp are absent. A 4K upscaled mode and the 18 ms click-to-photon gate have no test result.
- **Sound.** XAudio2 plays a procedural stereo mix with modeled head-related delays and filtering, four synthesized room responses, a 45 ms vacuum effect, heat ticks, velocity-driven wind and flow-dependent rhythm. These responses approximate the spaces and do not use measured personal HRTFs or acoustic ray tracing.
