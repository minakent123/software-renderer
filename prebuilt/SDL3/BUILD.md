SDL3 prebuilt assets for this repository are organized as:

- `prebuilt/SDL3/macos/arm64/include/SDL3`
- `prebuilt/SDL3/macos/arm64/debug/lib/libSDL3.a`
- `prebuilt/SDL3/macos/arm64/release/lib/libSDL3.a`

Regenerate them with:

```bash
./scripts/build_sdl3_prebuilt_macos.sh
```

The script builds from the `third_party/SDL3` submodule (pinned to `release-3.4.22`) and refreshes the checked-in headers and static libraries.

The macOS frameworks linked in `CMakeLists.txt` follow the `Libs` line of the `sdl3.pc` file the install step generates. When updating SDL3, compare that line again.
