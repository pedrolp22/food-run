# Rendering

[GraphicsSettings](../src/game/GraphicsSettings.cpp) converts the saved preferences into
[RenderSettings](../include/engine/graphics/RenderSettings.h). Change game defaults in
[GameConfig.h](../include/game/GameConfig.h). The [architecture guide](architecture.md#rendering-contracts)
covers pass order, resource lifetime and OpenGL state.

## Visual styles

| | Normal | Retro (`RenderMode::Psx`) |
| --- | --- | --- |
| World resolution | 50%, 75% or 100% of the drawable | Fits the window aspect within 640 × 320 |
| Surface detail | Perspective UVs and trilinear mip filtering | Partial affine UVs, vertex snapping and nearest texels |
| Lighting | Per-pixel shading | Interpolated vertex shades with per-pixel highlights |
| Presentation | Optional FXAA | RGB555 color, selective dithering and optional distance fog |

Use `retroRasterFor(drawable)` for every game view. At 1920 × 1080 the Retro world is
569 × 320. The HUD and menus use full-resolution 3D geometry after presentation.
World shadows, outlines, lens distortion and color quantization stop at the world layer.

Both styles use **cel shading**. [lighting.glsl](../shaders/lighting.glsl) softens transitions
between diffuse light bands. [screen_effects.frag](../shaders/screen_effects.frag) reads
depth, surface normals and coverage to add outlines and optional contact occlusion.
The cat only gets an outer contour. Coverage checks keep hair and whisker cutouts from
darkening the surfaces behind them.

## Shadows

The game uses two directional shadow maps. The street map covers the whole view.
A second map covers a 10 × 10 square in light space centered on the three lanes.
Its center stays fixed during lane changes. This keeps the cat, its feet and the road
in the same detailed region throughout the camera transition.

| Advanced → Shadows | Street map | Lane map |
| --- | ---: | ---: |
| Off | Disabled | Disabled |
| Low | 512² | 256² |
| Medium | 1,024² | 512² |
| High | 2,048² | 1,024² |

The **Low graphics preset** turns shadows off. Selecting Low under **Advanced → Shadows**
enables the smallest map pair.

- [WorldScene](../src/game/WorldScene.cpp) sets the light direction, shadow volume and focus.
  `maxGroundStretch` limits shadow length as the sun sets and settles at the night value.
- [SceneRenderer](../src/engine/graphics/SceneRenderer.cpp) crops the light projection in X/Y
  and keeps the full depth range. Each pass culls independently and shares the pose and
  [alpha cutoff](../shaders/shadow.frag) with the color pass. Set `focusHalfExtent` to zero
  for a single map in a custom scene.
- The shader adjusts depth at each sample for the receiver slope. Bilinear depth comparisons
  implement a weighted 3 × 3 filter across the street and a 5 × 5 filter near the runner.
  Only the transition band samples both maps.
- Retro shadow edges use a surface-aligned pattern that fades at subpixel sizes. Set
  `dithered_shadows = true` in `game.cfg` for a checkerboard across the entire shadow.
  `ModelInstance::smoothShadows` keeps the cat's self-shadowing continuous in either case.

Compare a thin offscreen caster in [ShadowTests](../tests/graphics/ShadowTests.cpp) and the
running pose in both outer lanes in [CharacterTests](../tests/graphics/CharacterTests.cpp).

## Window reflections

[PlanarReflectionPass](../src/engine/graphics/PlanarReflectionPass.cpp) groups coplanar
facades, crops mirrored cameras to visible glass and schedules captures within two limits.
The full-view size is the longest side before cropping.

| Reflections | Captures per frame | Pixels per frame | Full-view size |
| --- | ---: | ---: | ---: |
| Off | 0 | 0 | Disabled |
| Low | 2 | 32,000 | 256 px |
| Medium | 3 | 72,000 | 512 px |
| High | 4 | 152,000 | 1,024 px |

[Buildings](../src/game/Buildings.cpp) assigns stable `reflectionId` and `reflectionGroupId`
values as lots scroll. The leading nearby street view gets a capture every frame when
three or more views compete on Medium or High. The other views share the remaining
pixels by screen area, distance and time since their last update. Side faces become
eligible again after 64 ms. New views and camera changes can trigger earlier updates.
Local reflections fade into the environment between 90 and 120 world units.

Between captures the renderer reprojects each cached image every frame. It estimates
parallax from the camera, the moving building and `WindowMaterial::reflectionDepth`.
The game uses the width between sidewalks for street windows and half the lot spacing
for end walls. Zero depth keeps an image fixed to the pane.
[The facade shader](../shaders/skyscraper.frag) blends updates over at most 60 ms
and uses whichever crop covers a pixel.
The pool retains recent images through brief occlusions. Open rays sample the current sky,
so clouds, moon and stars can move between captures. The game's textured sky skips a
six-face cubemap render.

### Profiling reflections

Use the same display, driver, resolution and replay for each comparison.

```sh
cmake --preset dev
cmake --build --preset dev --target reflection_profile --parallel 2
./build/dev/reflection_profile 480 --1080p --high --fast --effects
./build/dev/reflection_profile 360 --1080p --normal --gameplay --effects
```

[The profiler](../tools/ProfileReflections.cpp) warms up for 45 frames. The first command
replays maximum-speed nighttime gameplay in both styles with High reflections. The second
compares Off, Sky only, Low, Medium and High during a seeded daytime run. `--effects`
includes ambient occlusion, outlines and cel shading. `--psx` selects Retro alone.
Use `--landscape` for 1280 × 720 or omit size flags for 720 × 1280.

GPU timestamps bracket the world render including shadows and reflections. Wall time also
includes scene assembly and GPU completion. The CSV reports percentiles and counts GPU
frames over 16.67 ms. The HUD, buffer swap and compositor are outside these measurements.
Check presentation timing separately with VSync enabled.

## Materials and assets

[GameAssets](../src/game/GameAssets.cpp) registers textures, meshes and outlines. Set
`pbrSurface` on a quad, cube or model to use the shared [material shader](../shaders/material.glsl).
`buildingSurface` selects facade shading. `skyscraperWindows` enables the glass layer.
The sun, sky and up to 16 local lights share the same material response. Street lamps
add light and emission at dusk without additional shadow passes.

| Texture | Data |
| --- | --- |
| Base color and emissive | sRGB color, with alpha for coverage on cutouts |
| `*_surface.png` | Linear R occlusion, G roughness, B metallic, A reflectivity |
| `*_normal.png` | Tangent-space normal, scaled by `MaterialTextures::normalScale` |
| `*_glass.png` | Linear R mask distinguishing glass from masonry |

Standard glTF metallic/roughness maps use only G and B. Set `packedReflectivity` for
custom maps that use alpha. The occlusion texture supplies R for indirect lighting.
Transparent fences and foliage need matching UVs and alpha cutoffs across passes.

The game uses checked-in PNGs. Install Pillow only to regenerate maps. Use the first
command for the whole catalog or the second to inspect a single profile outside the assets.

```sh
python3 scripts/generate_material_maps.py
python3 scripts/generate_material_maps.py --texture assets/textures/skyscraper/skyscraper.png \
  --profile skyscraper --output-dir build/facade-maps
```

See [the generator](../scripts/generate_material_maps.py) for profiles, seed and normal
strength. `*_height.png` files are inspection aids. The optional
`cmake --build --preset dev --target cook_textures` command writes disposable mip chains
to `.cooked/` folders. The loader falls back to PNGs when source timestamps or sizes change.
