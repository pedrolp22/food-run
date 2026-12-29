# Portable releases

Build from the repository root. Packages include the game, assets, player instructions,
licenses and attribution. Keep personal settings, texture caches and inspection images
out of the ZIP. The [package rules](../cmake/Packaging.cmake) install
[PLAYING.md](PLAYING.md) as plain text in `README.txt`.

## Linux x86-64

Use CMake 3.20+, Ninja, a C++20 compiler, Python 3 and the SDL development dependencies
listed in [CI](../.github/workflows/release.yml). The portable build fetches pinned SDL
sources and links SDL, libstdc++ and libgcc statically. Build on Ubuntu 22.04 to target
glibc 2.35. Newer distributions can raise this requirement.

```sh
cmake --preset release -DSUBWAY_ENABLE_GRAPHICS_TESTS=ON
cmake --build --preset release --parallel 2
ctest --preset release
cpack --config build/release/CPackConfig.cmake -C Release -B dist
python3 scripts/verify_package.py dist --smoke-test
```

The tests and smoke check need a display. See [AGENTS.md](../AGENTS.md) for the Xvfb
command. The smoke check extracts the archive, starts the game from another working
directory and renders three hidden menu frames using the packaged assets.

## Windows x64

Run these commands from a Visual Studio 2022 developer terminal with the Desktop
development with C++ workload and Python 3 installed.

```powershell
cmake -S . -B build/release -G "Visual Studio 17 2022" -A x64 -DSUBWAY_PORTABLE_RELEASE=ON
cmake --build build/release --config Release --parallel 2
ctest --test-dir build/release -C Release --output-on-failure
cpack --config build/release/CPackConfig.cmake -C Release -B dist
python scripts/verify_package.py dist --version-check
```

MSVC uses the static runtime. To cross-compile on Linux with MinGW-w64, use a
separate build tree. Validate the resulting executable on Windows.

```sh
cmake -S . -B build/windows -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64.cmake \
  -DSUBWAY_PORTABLE_RELEASE=ON -DSUBWAY_BUILD_TESTS=OFF
cmake --build build/windows --parallel 2
cpack --config build/windows/CPackConfig.cmake -C Release -B dist
python3 scripts/verify_package.py dist
```

## Publish on GitHub

1. Set the version in [CMakeLists.txt](../CMakeLists.txt). In [the patch notes](RELEASE_NOTES.md),
   group player-facing changes since the previous release by feature. GitHub uses the file
   as the draft body and adds the title `Food Run vX.Y.Z`.
2. Run [the workflow](../.github/workflows/release.yml) on the candidate commit. Branch pushes,
   pull requests and manual runs build and test both platforms. Download and extract both
   workflow artifacts into an empty `dist/` directory. Check the two runtime ZIPs and checksums
   together with `python3 scripts/verify_package.py dist --release-tag v0.2.0` for this version.
3. When ready, tag the tested commit with `v` followed by its exact project version.
   A tag push repeats the builds and checks both packages against the tag.
   [source_release.py](../scripts/source_release.py) archives the tagged files.
4. Review the draft on GitHub before publishing. It should contain the two runtime ZIPs,
   the corresponding source ZIP and three SHA-256 files. Keep the matching source available
   with the binaries.
