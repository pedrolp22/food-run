# Food Run

Guide a cat down a three-lane city street. Collect healthy food to gain speed and
dodge cones and barriers.

**[Download for Windows or Linux](https://github.com/pedrolp22/food-run/releases)** · [How to play](docs/PLAYING.md) · [Build from source](#build-from-source)

| Normal | Retro |
| --- | --- |
| ![Food Run's cat and gold title lettering on a city street](docs/images/title.webp) | ![The cat chasing a green pickup at dusk in Retro mode](docs/images/gameplay.webp) |

## Play

Extract the .zip file for your OS, open `foodrun.exe` on Windows or run `./foodrun` on Linux.
OpenGL 3.3 driver required with glibc 2.35 on Linux.

- **A / D** or **← / →** moves lanes.
- **Green** pickups give 100 points, increase speed and restore one heart. **Red** pickups
  slow you down and cost a heart. Hit an obstacle or lose all three hearts and the run ends.
- **Esc** pauses the game.

## Build from source

Use CMake 3.20+, Ninja and a C++20 compiler. CMake looks for SDL2 locally and downloads
a pinned release if needed. GLAD and stb_image are included.

```sh
cmake --preset dev
cmake --build --preset dev --parallel 2
./build/dev/foodrun
```

On Windows, run the commands from a Visual Studio developer terminal and launch
`build\dev\foodrun.exe`. Development builds use the repository's `assets/` as a fallback
and save `game.cfg` alongside that directory.

## Test and contribute

Run `ctest --preset dev` on an OpenGL display. For the CPU tests alone, no display or SDL is needed.

```sh
cmake --preset headless
cmake --build --preset headless --parallel 2
ctest --preset headless
```

| I want to… | Start here |
| --- | --- |
| Change the rules or scoring | [Simulation](src/game/Simulation.cpp) and [collisions](src/game/Collision.cpp) |
| Follow a frame from input to display | [Architecture](docs/architecture.md) |
| Tune the visuals or profile a replay | [Rendering](docs/rendering.md) |
| Use the renderer on its own | [Example](examples/renderer_example.cpp) and [CMake setup](docs/architecture.md#reuse-the-renderer) |
| Build a portable ZIP | [Release guide](docs/releases.md) |

## Credits and license

Developed by **DedThred**, **Lorenzzo** and **rdhd**. Cat model by **AzDrekstar**.

Copyright (C) Food Run contributors. The original code is free software under the
[GNU GPL version 3 or later](LICENSE), distributed without warranty.
Bundled libraries and models keep their own licenses. See [third-party notices](THIRD_PARTY_NOTICES.md).
