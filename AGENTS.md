# Working on Food Run

Food Run is a C++20 lane runner built with CMake, SDL2 and OpenGL 3.3. The executable is
`foodrun`. Library aliases, build options and CTest names use the historical `subway` prefix.
See [README.md](README.md) for setup and [docs/architecture.md](docs/architecture.md) for the frame flow and API contracts.

## Where to work

- Start at `src/app/main.cpp` and `src/app/Game.cpp` for startup, SDL events, timing and transitions.
  `Renderer.cpp` owns the window and graphics resources. `Hud.cpp` builds the HUD from run state.
  `Menu.cpp` handles layout, picking and settings.
  `MenuModels.cpp` creates menu geometry.
- Change rules in `src/game/Simulation.cpp`, `Collision.cpp` or `DayNightCycle.cpp`. Tuning constants live in
  `include/game/GameConfig.h`. Keep gameplay and settings usable in the CPU-only build.
- `src/game/WorldScene.cpp` assembles a frame. Buildings, scenery, leaves, entities and player animation
  have separate source files. Register game assets in `src/game/GameAssets.cpp`.
- Keep reusable code under `src/engine/`. Graphics consumes scene commands. The platform layer owns SDL.
  The standalone `examples/renderer_example.cpp` exercises the engine independently of the game.
- Public headers mirror `src/` under `include/`. Keep private headers alongside their implementation.
  Register new sources in the matching target in `CMakeLists.txt` or `tests/CMakeLists.txt`.
  Follow `.clang-format` for C++ changes. Keep changes to vendored files in `external/` deliberate.

## Contracts to preserve

- Advance the simulation with `FixedStep`. Use an explicit seed for repeatable tests. Game over follows
  `GameState::gameOverReason`. The final pickup and death animation can finish while world time stays fixed.
  While paused, retain the simulation, fixed-step remainder and camera progress for the graphics preview.
- `WorldScene::build` consumes borrowed spans and reuses its scene on the next build. Append overlays and render
  before rebuilding. Keep referenced assets and poses alive and stable through every pass.
- Construct GPU resources with a current context. Destroy them before the window. Retain the GL state guarantees
  documented in [rendering contracts](docs/architecture.md#rendering-contracts).
- Edit shader sources in `shaders/` and their bindings in `src/engine/graphics/Programs.h`. CMake embeds them on
  build. Check both Normal and PSX paths when changing shared shading, projection or material code.
  Use `Scene::foregroundObjects` for 3D lettering and sprites at full drawable resolution. Use `OverlaySpace::Window`
  for orthographic UI. Use `retroRasterFor` for game views and profiles that need the drawable aspect in Retro mode.

## Verification

Run commands from the repository root. CMake presets use Ninja. For CPU changes, run the four headless suites.

```sh
cmake --preset headless
cmake --build --preset headless --parallel 2
ctest --preset headless
```

For app, world or rendering changes, build the full suite. Use a desktop OpenGL display or the Linux CI setup below.

```sh
cmake --preset dev
cmake --build --preset dev --parallel 2
ctest --preset dev
```

On Linux without a display, use Mesa and Xvfb for the test command. SDL's offscreen driver can give different
resize and pixel readback results.

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_VIDEODRIVER=x11 xvfb-run -a -s '-screen 0 1280x1024x24' \
  ctest --preset dev
```

Use `-L graphics` for the display-dependent suites or `-R subway_application` for menu and input checks.
CPU tests live in `tests/`, display tests in `tests/graphics/`, and test-only data in `tests/fixtures/`.
Add regression coverage near the behavior being changed. When changing reflection scheduling or capture cost,
build `reflection_profile` with the examples and compare Normal and PSX on the same display and graphics driver.
[Profiling procedure](docs/rendering.md#profiling-reflections).

## Local data and releases

Development runs can write `game.cfg` in the repository root. Use a temporary settings path in tests.
For an isolated smoke test, install with `cmake --install build/dev --config Release --prefix build/stage`
and run `build/stage/foodrun --smoke-test` on a display. It loads the staged assets and exits after three frames.

Keep build trees, `.cooked/` caches, settings, personal captures and release archives out of commits.
See [docs/rendering.md](docs/rendering.md) for material generation and [docs/releases.md](docs/releases.md)
for portable builds and package checks. Preserve bundled licenses and asset attribution.
