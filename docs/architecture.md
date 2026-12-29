# Architecture

Food Run separates the application, game rules and reusable engine. Public headers mirror
`src/` under `include/`. Private headers stay next to the implementation. CMake targets
and tests keep the historical `subway` prefix.

## Follow a frame

1. [main.cpp](../src/app/main.cpp) starts [Game](../src/app/Game.cpp). Its loop measures
   elapsed seconds and calls `runFrame` to handle SDL input, transitions and rendering.
   The application test drives the same method with fixed intervals on the window thread.
2. [FixedStep](../include/engine/time/FixedStep.h) advances [Simulation](../src/game/Simulation.cpp)
   at 60 Hz. Each tick ages old effects, moves the world, resolves collisions, adds distance
   points and updates the sky. A fixed seed makes tests repeatable on the same standard library.
3. [Renderer](../src/app/Renderer.cpp) passes the read-only game state and fractional tick to
   [WorldScene](../src/game/WorldScene.cpp). The builder uses that remainder for motion between
   ticks. The simulation retains the authoritative positions.
4. [Hud](../src/app/Hud.cpp) or [Menu](../src/app/Menu.cpp) adds the foreground. The
   [scene renderer](../src/engine/graphics/SceneRenderer.cpp) draws the frame.
   [Window](../src/engine/platform/Window.cpp) swaps buffers and reapplies the requested
   VSync interval when the display mode changes.

**Pause** preserves the simulation, clock remainder and camera progress. Graphics previews
rebuild that same instant. The title screen has its own cached street and idle pose.

**Game over** follows `GameState::gameOverReason`. World time stops while the final pickup,
death animation and score panel finish. Restart clears the run and fixed-step accumulator.

## Where to make changes

| Area | Implementation | Check |
| --- | --- | --- |
| Movement, score and health | [Simulation](../src/game/Simulation.cpp), [Collision](../src/game/Collision.cpp) | [Gameplay tests](../tests/GameplayTests.cpp) |
| Presets and saved options | [GraphicsSettings](../src/game/GraphicsSettings.cpp), [Menu](../src/app/Menu.cpp) | [Settings](../tests/SettingsTests.cpp), [application](../tests/graphics/ApplicationTests.cpp) |
| Lettering, counters and icons | [MenuModels](../src/app/MenuModels.cpp), [Hud](../src/app/Hud.cpp) | [Application](../tests/graphics/ApplicationTests.cpp) |
| Lots and street furniture | [SceneryLayout](../include/game/SceneryLayout.h), [Buildings](../src/game/Buildings.cpp), [Scenery](../src/game/Scenery.cpp) | [Buildings](../tests/graphics/BuildingTests.cpp), [scenery](../tests/graphics/SceneryTests.cpp) |
| Player animation | [PlayerCharacter](../src/game/PlayerCharacter.cpp) | [Character](../tests/graphics/CharacterTests.cpp) |
| Pickups and particles | [Entities](../src/game/Entities.cpp), [Leaves](../src/game/Leaves.cpp) | [Collectibles](../tests/graphics/CollectibleTests.cpp), [ripples](../tests/graphics/RippleTests.cpp) |
| Daylight and lamps | [DayNightCycle](../src/game/DayNightCycle.cpp), [WorldScene](../src/game/WorldScene.cpp) | [Sky cycle](../tests/graphics/SkyCycleTests.cpp), [lamps](../tests/graphics/StreetLampTests.cpp) |

Tune game constants in [GameConfig.h](../include/game/GameConfig.h). Keep gameplay and
settings independent of SDL and OpenGL. Register sources in [CMakeLists.txt](../CMakeLists.txt)
or [tests/CMakeLists.txt](../tests/CMakeLists.txt). See [AGENTS.md](../AGENTS.md) for test commands.

## Resource ownership

- Create a window and make its OpenGL 3.3 core context current before constructing GPU resources.
  Destroy those resources before the window. `app::Renderer` relies on reverse member destruction order.
- `WorldScene::build` reads the supplied entity and effect spans during the call. It returns a
  reference to a reusable scene. Append overlays and render before the next build.
- [Scene commands](../include/engine/graphics/Scene.h) borrow textures, meshes, outlines, models
  and evaluated poses. Keep those objects alive, unmoved and unchanged until `render` returns.
- `Window::makeCurrent` selects a context explicitly. Resource methods use the current context
  on the calling thread. Each window balances its own SDL video subsystem reference.

## Rendering contracts

The [rendering guide](rendering.md) covers quality settings, shader inputs and profiling.
[RenderSettings](../include/engine/graphics/RenderSettings.h) validates settings without a GPU.

- Matrices use column-major storage and column vectors. Camera FOV uses degrees. Rotation helpers
  use radians. Supply world-space quad normals and invertible model transforms.
- [SceneVisibility](../src/engine/graphics/SceneVisibility.cpp) computes bounds once per frame.
  Test each shadow, reflection and camera view separately so offscreen casters remain eligible.
  [FrameLighting](../src/engine/graphics/FrameLighting.cpp) prepares the sky, sun and local lights.
- The renderer draws shadow depth before reflections and the main camera. Opaque objects retain
  submission order. Alpha particles sort back to front per view. Additive effects depth-test
  against the world without writing depth. Effects and particles do not cast shadows.
- `Scene::foregroundObjects` holds perspective lettering and sprites with an independent depth
  buffer at drawable resolution. `foregroundBursts` draws their outline effects. Use
  `overlayObjects` for orthographic drawing, with `OverlaySpace::Window` to cover the full window.
  Picking must use the same transforms as drawing.
- `render` owns GL state for the frame. It returns with framebuffer zero bound, texture unit zero
  active, depth testing and writes enabled, and alpha blending and multisampling enabled.
  Polygon offset, alpha-to-coverage, sample coverage and sample masking are off. The program,
  VAO, skinning UBO binding zero and samplers on all renderer units are unbound. Set any other
  state your next pass needs explicitly.
- [RenderState](../src/engine/graphics/RenderState.h) caches bindings and uniforms inside a frame.
  Invalidate affected bindings after raw GL calls that allocate textures or generate mipmaps.

When adding a draw command, update the variant, bounds, shadow and color paths. Check reflections
and both visual styles. Edit GLSL in [shaders](../shaders/) and bind uniforms in
[Programs.h](../src/engine/graphics/Programs.h). CMake regenerates the embedded sources.

## Models and animation

[The CPU importer](../src/engine/assets/GltfLoader.cpp) reads glTF JSON with one external binary
buffer, indexed triangles, node transforms, external textures on `TEXCOORD_0` and optional skins.
It checks byte ranges, indices, node cycles and weights, generates missing normals, centers X/Z,
grounds Y and scales the model to the requested height. It supports masked alpha, double-sided
materials, metallic/roughness, normal, occlusion and emissive maps. GLB, embedded or sparse data,
compressed meshes, extra UV or influence sets and animation clips are unsupported.

[ModelPose](../src/engine/assets/ModelPose.cpp) borrows CPU model data. Set local matrices and call
`evaluate()` to update joint palettes, attachments and posed bounds. Each instance may supply its own
pose for the same model. A null pose selects the bind pose. Shadow, reflection and color passes share
the evaluated transforms and [skinning shader](../shaders/skinning.glsl).

The cat uses a procedural gait. `PlayerCharacter` attaches the separate ears to the head, pivots
around the body and aligns the posed feet to the track. Its animation never changes collisions.

## Reuse the renderer

```cmake
set(SUBWAY_BUILD_GAME OFF CACHE BOOL "" FORCE)
set(SUBWAY_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(path/to/foodrun)
add_executable(my_game main.cpp)
target_link_libraries(my_game PRIVATE subway::graphics subway::platform)
```

Create a `Window`, then a `SceneRenderer`. Populate a `Scene`, call
`renderer.render(scene, window.drawableSize())` and then `window.swap()`.
The [standalone example](../examples/renderer_example.cpp) runs for three frames with
`./build/dev/renderer_example 3`.

For a host that owns its context, set `SUBWAY_BUILD_PLATFORM=OFF` before `add_subdirectory`,
link `subway::graphics` and `subway_glad`, and initialize `gladLoadGLLoader` with the host's
procedure resolver. The renderer never swaps buffers itself.
