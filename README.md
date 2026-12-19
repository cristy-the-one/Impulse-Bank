# Impulse Bank

A first-person Windows action-platformer set in one continuous industrial proving ground. Catch a falling mass, steer its momentum across a gap, and fire through a concrete pillar into a machine. Each of the four chambers has a different way to use the same capacitor.

## Play

Extract the entire Windows build and open **ImpulseBank.exe**. Keep the adjacent DLLs, licenses, **art** and **shaders** folders together. The game uses a DirectX 12 GPU with DXR 1.1 and Shader Model 6.5, a current graphics driver, keyboard and mouse. The tested host uses Windows and an NVIDIA GeForce RTX 5080 Laptop GPU.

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
| F2 | Open Graphics from the title, pause screen or gameplay. Use Up / Down to select a row, Left / Right to change its value and Esc to go back. |
| F3 / F4 | Show telemetry or switch between a 144 FPS cap and uncapped output. |
| Minus / plus | Adjust sensitivity in 10% increments. |
| M | Mute or unmute game audio. |

The wrist coils and lower-left gauge warn of heat buildup. Listen for rising metallic ticks above 65%. A full bank at maximum load overheats in about 4.5 seconds at base flow. At 100% the capacitor vents automatically and throws you opposite the stored vector. Chain catches, fast discharges, breaches and kills within 2.8 seconds to slow heating and extend shard reach.

The clock follows simulation time. Retrying restores the saved checkpoint time. Use R for a fresh run.

## Graphics and latency

The competitive default is native output with NVIDIA Reflex Low Latency on when supported. Frame Generation starts off. Settings apply to this session. Use the same command-line switches as the benchmarks to choose startup modes.

- **NVIDIA DLSS Super Resolution** offers Quality and Balanced with transformer preset K. The game asks the SDK for the input size and reconstructs the HDR scene before tone mapping. Menus, reticle and text are drawn at output resolution. The first selection warms up the model in the menu.
- **NVIDIA Reflex Low Latency** offers Off, On and On + Boost. Boost can increase power consumption. F3 displays render performance and driver timing where available. The latency figure covers simulation start through GPU completion. It excludes the mouse and display.
- **DLSS Frame Generation** offers 2× and, on supported hardware, 3×. It enables Reflex, runs only during play or the demo, and uses a separate HUD layer. Generated frames do not advance the 120 Hz simulation. Changing between enabled and disabled recreates the swap chain and can cause a brief pause.
- **Reflex 2 Frame Warp** requires additional NVIDIA components. The [public Streamline release](https://github.com/NVIDIA-RTX/Streamline/releases/tag/v2.14.16) used here lacks that runtime. [NVIDIA's Reflex page](https://developer.nvidia.com/performance-rendering-tools/reflex) tracks availability for general integration. This build implements Reflex Low Latency and sends camera data. Frame Warp is unavailable.

The menu shows which features the adapter and driver report as available. An SDK-free build or an unavailable Streamline runtime falls back to native rendering. For 4K gameplay, use a 3840 × 2160 desktop and launch borderless. The automated test option `--4k` creates a 4K render target independently of the desktop.

## Rebuild from source

The repository includes the original PDF, the ZIP's Markdown requirements and all three original plates. The title uses the catch image, the pause screen and manual use the vista, and victory uses the discharge image. Procedural geometry, physical bodies, visual effects and audio run live.

Tested with MinGW-w64 GCC 16.1, Ninja, CMake 4.3 and the x64 Windows SDK 10.0.26100.0 DXC. The CMake project requires C++20 and CMake 3.24 or newer. DXC can be on PATH or in the Windows Kits directory. The MinGW build statically links the compiler runtime.

For an NVIDIA-enabled build, run the following in PowerShell. The fetch script downloads the pinned Windows SDK, verifies its SHA-256 digest and unpacks it under `build/sdk`. Pass `-Archive <path>` to the script to use a local SDK ZIP. NVIDIA binaries stay outside Git. The install step copies the selected production DLLs and notices to the local package.

```powershell
.\scripts\Get-Streamline.ps1
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DIB_STREAMLINE=ON -DIB_GPU_TESTS=ON -DIB_REQUIRE_STREAMLINE_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix dist/ImpulseBank
```

For a native build, skip the download and configure a fresh directory with `-DIB_STREAMLINE=OFF` and `-DIB_REQUIRE_STREAMLINE_TESTS=OFF`. The default `AUTO` detects an existing SDK. `IB_STREAMLINE_ROOT` selects a different extracted SDK directory. Set `IB_STREAMLINE_MFG=OFF` to omit the generation runtime. Use fresh build and install directories when changing the set of packaged DLLs.

With `IB_GPU_TESTS=OFF`, CTest runs the temporal, physics and offline audio suites. The DX12 tests run hidden and muted. `IB_REQUIRE_STREAMLINE_TESTS=ON` makes the graphics check fail if DLSS or Reflex is unavailable.

## Verification tools

Run these commands in the directory containing the built game. The diagnostics write beside the executable and require a writable directory. Each benchmark replaces the previous report and CSV.

```powershell
.\audio_tests.exe
.\audio_tests.exe --blind
.\ImpulseBank.exe --prewarm | Out-Null
.\ImpulseBank.exe --check-controls | Out-Null
.\ImpulseBank.exe --check-graphics --require-streamline | Out-Null
.\ImpulseBank.exe --benchmark | Out-Null
.\ImpulseBank.exe --benchmark --4k --dlss-quality --reflex-boost | Out-Null
.\ImpulseBank.exe --benchmark --4k --dlss-balanced --reflex-boost | Out-Null
.\ImpulseBank.exe --benchmark --visible --dlss-quality --fg-2x | Out-Null
.\ImpulseBank.exe --benchmark --visible --dlss-balanced --fg-3x --reflex-boost | Out-Null
.\ImpulseBank.exe --capture --dlss-quality | Out-Null
```

- **Audio** checks the offline mixer. The optional blind check waits for Enter before playback, presents six headphone references and scores 12 concealed trials.
- **Prewarm** prepares the local driver-specific `pipeline-cache.bin` without playing. Run twice and compare hits, misses and saves in `prewarm.txt`. The game also checks and rebuilds this cache at startup. Keep the cache local to the machine.
- **Controls** exercises a private window's menu, mouse catch, focus recovery, keyboard surf, checkpoint and restart handlers. It records input-handler-to-GPU-fence time in `controls.txt`.
- **Graphics** drives the menu through resolutions, Reflex modes and available frame multipliers, then back to native. It verifies reconstruction, history resets, camera and marker counts, and generation status in `graphics.txt`. Omit `--require-streamline` for fallback testing.
- **Benchmark** runs one rendered frame per tick, unpaced, including combat and destruction. The default resolution is 2560 × 1440. Check `benchmark.txt` for separate mode and performance results. `frames.csv` records GPU and wall intervals plus visibility, shading, reconstruction and postprocessing costs for each tick. A nonzero exit indicates a failed check. The gates include 120 rendered FPS, 9.5 ms p99 wall and GPU times, 11.2 GB sampled local memory and 12 seconds to startup. Use `--reflex-off` to compare with low latency disabled.
- **Frame Generation testing** uses `--visible` so NVIDIA can present interpolated frames. The muted window closes at the end of the run. Esc cancels it. These tests also require at least 95% of the requested multiplier and 240 presentations per second. A hidden window can report a healthy SDK status while producing no extra presentations.
- **Capture** writes BMPs of the menus and selected gameplay ticks plus `capture.txt`. Frame readback affects timing. Use the benchmark for measurements.

See [VALIDATION.md](VALIDATION.md) for results, implementation decisions and open requirements.
