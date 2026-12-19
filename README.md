# Impulse Bank

A first-person Windows action-platformer set in one continuous industrial proving ground. Catch a falling mass, steer its momentum across a gap, and fire through a concrete pillar into a machine. Each of the four chambers has a different way to use the same capacitor.

## Play

Open **ImpulseBank.exe** in the unpacked Windows build. Keep the adjacent **art** and **shaders** directories with it. The game uses a DirectX 12 GPU with DXR 1.1 and Shader Model 6.5, a current graphics driver, keyboard and mouse. The tested host uses Windows and an NVIDIA GeForce RTX 5080 Laptop GPU.

The game opens borderless at the desktop resolution. Launch with `--windowed` for a 1280 × 720 window. Use the mouse or W / S and Enter in menus. **Watch Demo** runs the entire route through the same simulation as a live run. **Field Manual** is also available while paused.

### First run

1. **Shaft.** Start facing forward. Stand still until the center block drops into reach. Right-click when the gold prompt appears. Hold W and jump just before the striped edge. Look level while the stored vector pulls you across the 25 m gap. Left-click at the center pillar on landing to punch through it and the Sentinel. The crane drops replacement blocks if you miss.
2. **Courtyard.** Right-click a flying fragment to catch it and left-click to fire it while it is suspended. Approach the swinging counterweight with an empty bank. Catch near the bottom of its swing, face the raised deck and press Q to vault.
3. **Combat hall.** Catch the charging Ram-Rig, then fire into its exposed radiator. Use a side block or a mortar shell for the second Gyro-Sentinel. Shoot through the central pillar. Destroy both enemies to open the gate.
4. **Flywheel.** Stay near the twin drop pads beyond the gate. Catch a falling block, brake with Shift and jump the expanding shockwave. Shoot the bright central clutch when it opens. Three penetrating hits end the run.

### Controls

| Input | Action |
| --- | --- |
| W A S D, mouse | Move and aim. The bank slews toward the view. |
| Right mouse | Open a 140 ms catch window. The first 45 ms inside reach give a perfect catch. |
| Left mouse | Fire a 0.15 kg tungsten slug or the caught shard while it is frozen. |
| E + left mouse | Transfer the bank into a nearby block, Ram, shell or fragment under the reticle. |
| Space | Jump. Hold toward a wall at speed to wall-run and jump to kick off. |
| Q | Vent into a forward vault. Look higher to trade distance for height. |
| Shift | Brake and hold the bank's world direction while turning. |
| R / Backspace | Restart the arena / retry the current checkpoint. |
| Esc | Pause, back out of menus or exit the demo. |
| H / F1 / T | Toggle HUD, guidance or timer. |
| F3 / F4 | Show telemetry or switch between a 144 FPS cap and uncapped output. |
| Minus / plus | Adjust sensitivity in 10% increments. |
| M | Mute or unmute game audio. |

The wrist coils and lower-left gauge warn of heat buildup. Listen for rising metallic ticks above 65%. A full bank at maximum load overheats in about 4.5 seconds at base flow. At 100% the capacitor vents automatically and throws you opposite the stored vector. Chain catches, fast discharges, breaches and kills within 2.8 seconds to slow heating and extend shard reach.

The clock follows simulation time. Retrying restores the saved checkpoint time. Use R for a fresh run.

## Rebuild from source

The repository includes the original PDF, the ZIP's Markdown requirements and all three original plates. The title uses the catch image, the pause screen and manual use the vista, and victory uses the discharge image. Procedural geometry, physical bodies, visual effects and audio run live.

Tested with MinGW-w64 GCC 16.1, Ninja, CMake 4.3 and the x64 Windows SDK 10.0.26100.0 DXC. The CMake project requires C++20 and CMake 3.24 or newer. DXC can be on PATH or in the Windows Kits directory. The MinGW build statically links the compiler runtime.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DIB_GPU_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix dist/ImpulseBank
```

Omit `-DIB_GPU_TESTS=ON` to run only the simulation and offline audio tests. The DirectX tests require the target GPU and run with a hidden window and muted output.

## Verification tools

Run these commands in the directory containing the built game. The last three commands write reports or captures beside the executable and require a writable directory.

```powershell
.\audio_tests.exe
.\audio_tests.exe --blind
.\ImpulseBank.exe --check-controls | Out-Null
.\ImpulseBank.exe --benchmark | Out-Null
.\ImpulseBank.exe --capture | Out-Null
```

- **Audio** checks the offline mixer. The optional blind check waits for Enter before playback, presents six headphone references and scores 12 concealed trials.
- **Controls** exercises a private window's menu, mouse catch, focus recovery, keyboard surf, checkpoint and restart handlers. It records input-handler-to-GPU-fence time in `controls.txt`.
- **Benchmark** runs one native 2560 × 1440 frame per tick, unpaced, including actual combat and destruction. It writes `benchmark.txt` and `frames.csv`. A nonzero exit indicates an error or missed budget. The checks cover 120 FPS throughput, 9.5 ms p99 CPU wall intervals and GPU times, sampled local memory below 11.2 GB, and startup below 12 seconds.
- **Capture** writes BMPs of the menus and selected gameplay ticks plus `capture.txt`. Frame readback affects timing. Use the benchmark for measurements.

See [VALIDATION.md](VALIDATION.md) for results, implementation decisions and open requirements.
