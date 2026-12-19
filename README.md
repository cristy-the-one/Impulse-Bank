# Impulse Bank

**K-Range 04 • The Alpine Kinetic Directorate** is a six-tier, first-person action-platformer for Windows. The dam's flywheels are still accelerating. Take the Mark-IV capacitor from the drop-test atrium to the inertia core and break the resonance loop. Painted load diagrams, damaged machinery and the sounds of the dam tell the story.

## Play

Extract the entire Windows build and open **ImpulseBank.exe**. Keep the adjacent DLLs, licenses, **art**, **audio** and **shaders** folders together. The game uses a DirectX 12 GPU with DXR 1.1 and Shader Model 6.5, a current graphics driver, keyboard and mouse. The tested host uses Windows and an NVIDIA GeForce RTX 5080 Laptop GPU.

The game opens borderless at the desktop resolution. Launch with `--windowed` for a 1280 × 720 window. Choose **Start Campaign** with the mouse or W / S and Enter. **Tier Select** opens all six locations from the start. Highlight a tier and press **D** to watch its route, or Enter to play it. **Watch Demo** runs the original four-chamber proving ground. The **Field Manual** is available while paused.

The game saves your current tier and personal bests in `%LOCALAPPDATA%\Impulse Bank\campaign-v1.txt`. A checkpoint lasts for the current attempt. After closing the game, Continue starts at the beginning of the saved tier. Previews and automated tests leave your records alone.

### First run

1. Walk to the striped edge of the **Drop-Test Atrium**. Right-click on the gold catch prompt. Jump forward onto the suspended hammer, then jump again to the far side. Aim at the blast door and left-click. Catch the Ram-Rig's charge and fire into its exposed radiator.
2. In the **Spillway Galleries**, jump onto each swinging weight and catch it near the bottom of the arc. Face straight across the 50 m gap and press Q. Release Shift until you land. Aim at each Hopper and return its own shell while it is suspended.
3. Let a Ram break a column in the **Ballistics Foundry**. Catch the flying concrete to keep the chain alive. A Gyro-Sentinel needs a hit above 250 m/s through its central weak point. Use a charged tungsten shot if a heavy shard bounces off.
4. Catch a rising lift in the **Thermal Siphon**. Look steeply up toward the opposite deck and hold W. Vent with Q when the Striker is within 16 vertical metres. Release movement to settle onto the catwalk. Turn around for the next lift. Eight landings cover 400 m.
5. In the **Acoustic Dampening Vault**, the bass pulse warns of falling steel. Step aside or catch a girder to power your next shot. Keep moving and clear both groups of machines.
6. In the **Inertia Core**, press Q from the floor just before a shockwave arrives. Right-click a flying mass as it enters reach, aim at the exposed copper clutch and press E + left mouse. After each launch, right-click on the way down to arrest your fall. Three perfect injections shut the wheel down.

### Controls

| Input | Action |
| --- | --- |
| W A S D, mouse | Move and aim. The bank slews toward the view. |
| Right mouse | Open a 140 ms catch window or arrest a fast fall. Perfect timing covers the first 45 ms inside reach, widened to 140 ms in the core. |
| Left mouse | Fire a 0.15 kg tungsten slug, a suspended shard or a captured spillway shell. |
| E + left mouse | Transfer the bank into a nearby block, Ram, shell or fragment under the reticle. |
| Space | Jump. Hold toward a wall at speed to wall-run and jump to kick off. |
| Q | Vent into a forward vault. Look higher to trade distance for height. |
| Shift | Brake and hold the bank's world direction while turning. |
| R / Backspace | Restart the tier / retry the current checkpoint. |
| Esc | Pause, back out of menus or exit the demo. |
| H / F1 / T | Toggle HUD, guidance or timer. |
| F2 | Open Graphics from the title, pause screen or gameplay. Use Up / Down to select a row, Left / Right to change its value and Esc to go back. |
| F3 / F4 | Show telemetry or switch between a 144 FPS cap and uncapped output. |
| Minus / plus | Adjust sensitivity in 10% increments. |
| M | Mute or unmute music and game effects together. |

The wrist coils and lower-left gauge warn of heat buildup. Listen for rising metallic ticks above 65%. A full bank at maximum load overheats in about 4.5 seconds at base flow. At 100% the capacitor vents automatically and throws you opposite the stored vector. Chain catches, fast discharges, breaches and kills within 2.8 seconds to slow heating and extend shard reach.

The clock follows simulation time. Retrying restores the saved checkpoint time. Use R for a fresh run. The supplied track **Force-Field Rally** plays quietly beneath the effects, dips during catches and fades with the final shutdown.

## Graphics and latency

The competitive default is native output with NVIDIA Reflex Low Latency on when supported. Frame Generation starts off. Settings apply to this session. Use the same command-line switches as the benchmarks to choose startup modes.

- **NVIDIA DLSS Super Resolution** offers Quality and Balanced with transformer preset K. The game asks the SDK for the input size and reconstructs the HDR scene before tone mapping. Menus, reticle and text are drawn at output resolution. The first selection warms up the model in the menu.
- **NVIDIA Reflex Low Latency** offers Off, On and On + Boost. Boost can increase power consumption. F3 displays render performance and driver timing where available. The latency figure covers simulation start through GPU completion. It excludes the mouse and display.
- **DLSS Frame Generation** offers 2× and, on supported hardware, 3×. It enables Reflex, runs only during play or the demo, and uses a separate HUD layer. Generated frames do not advance the 120 Hz simulation. Changing between enabled and disabled recreates the swap chain and can cause a brief pause.
- **Reflex 2 Frame Warp** requires additional NVIDIA components. The [public Streamline release](https://github.com/NVIDIA-RTX/Streamline/releases/tag/v2.14.16) used here lacks that runtime. [NVIDIA's Reflex page](https://developer.nvidia.com/performance-rendering-tools/reflex) tracks availability for general integration. This build implements Reflex Low Latency and sends camera data. Frame Warp is unavailable.

The menu shows which features the adapter and driver report as available. An SDK-free build or an unavailable Streamline runtime falls back to native rendering. For 4K gameplay, use a 3840 × 2160 desktop and launch borderless. The automated test option `--4k` creates a 4K render target independently of the desktop.

## Rebuild from source

The source includes the campaign plan in `impulse-bank-spec/K-RANGE-04.md`, the ZIP's Markdown requirements and all three original plates. The title uses the catch image, the pause screen and manual use the vista, and victory uses the discharge image. Geometry, physical bodies, visual effects and positional audio run live.

Tested with MinGW-w64 GCC 16.1, Ninja, CMake 4.3 and the x64 Windows SDK 10.0.26100.0 DXC. The CMake project requires C++20 and CMake 3.24 or newer. DXC can be on PATH or in the Windows Kits directory. Put FFmpeg on PATH to decode `Force-Field Rally.mp3` into 48 kHz stereo PCM during the build. The packaged game runs without FFmpeg. The MinGW build statically links the compiler runtime.

For an NVIDIA-enabled build, run the following in PowerShell. The fetch script downloads the pinned Windows SDK, verifies its SHA-256 digest and unpacks it under `build/sdk`. Pass `-Archive <path>` to the script to use a local SDK ZIP. NVIDIA binaries stay outside Git. The install step copies the selected production DLLs and notices to the local package.

```powershell
.\scripts\Get-Streamline.ps1
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DIB_STREAMLINE=ON -DIB_GPU_TESTS=ON -DIB_REQUIRE_STREAMLINE_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix dist/ImpulseBank
```

For a native build, skip the download and configure a fresh directory with `-DIB_STREAMLINE=OFF` and `-DIB_REQUIRE_STREAMLINE_TESTS=OFF`. The default `AUTO` detects an existing SDK. `IB_STREAMLINE_ROOT` selects a different extracted SDK directory. Set `IB_STREAMLINE_MFG=OFF` to omit the generation runtime. Use fresh build and install directories when changing the set of packaged DLLs.

With `IB_GPU_TESTS=OFF`, CTest runs the campaign, temporal, physics and offline audio suites. The DX12 tests run hidden and muted. `IB_REQUIRE_STREAMLINE_TESTS=ON` makes the graphics check fail if DLSS or Reflex is unavailable.

For a complete 1600 × 900 gameplay movie, run `python scripts/record_campaign.py build K-Range-04.mp4` from the source directory with a fresh output filename. The recorder samples the live renderer at 30 FPS and mixes the same input sequence offline, including music, at 48 kHz.

## Verification tools

Run these commands in the directory containing the built game. The diagnostics write beside the executable and require a writable directory. Each benchmark replaces the previous report and CSV.

```powershell
.\audio_tests.exe
.\audio_tests.exe --blind
.\ImpulseBank.exe --prewarm | Out-Null
.\ImpulseBank.exe --check-controls | Out-Null
.\ImpulseBank.exe --check-graphics --require-streamline | Out-Null
.\ImpulseBank.exe --check-campaign | Out-Null
.\ImpulseBank.exe --capture-campaign --dlss-quality | Out-Null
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
- **Campaign** uses the actual menu and gameplay simulation to clear every tier. The timed check writes per-tier performance, kills, breaches and checkpoints to `campaign.txt`. The capture variant saves the title, selector, six moments per tier and every completion screen. Omit `--dlss-quality` to capture in native mode.
- **Benchmark** runs one rendered frame per tick, unpaced, including combat and destruction. The default resolution is 2560 × 1440. Check `benchmark.txt` for separate mode and performance results. `frames.csv` records GPU and wall intervals plus visibility, shading, reconstruction and postprocessing costs for each tick. A nonzero exit indicates a failed check. The gates include 120 rendered FPS, 9.5 ms p99 wall and GPU times, 11.2 GB sampled local memory and 12 seconds to startup. Use `--reflex-off` to compare with low latency disabled.
- **Frame Generation testing** uses `--visible` so NVIDIA can present interpolated frames. The muted window closes at the end of the run. Esc cancels it. These tests also require at least 95% of the requested multiplier and 240 presentations per second. A hidden window can report a healthy SDK status while producing no extra presentations.
- **Capture** writes BMPs of the menus and selected gameplay ticks plus `capture.txt`. Frame readback affects timing. Use the benchmark for measurements.

See [VALIDATION.md](VALIDATION.md) for results, implementation decisions and open requirements.
