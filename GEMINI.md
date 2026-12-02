# No Hair Clipping Backpacks (FSMP) — Build Instructions

Always use **separate `xmake` output directories** (`-o build/se1597` and `-o build/ae`) so each target caches its own `commonlibsse-ng.lib`. Switching `--skyrim_se` / `--skyrim_ae` inside a shared `build/` folder invalidates `commonlibsse-ng` (400+ `.cpp` files) and forces a full ~80s rebuild, whereas separate output directories make incremental rebuilds take ~3–5s.

## Release Builds
- **SE 1.5.97:**
  ```bat
  xmake f -m release -o build/se1597 --skyrim_se=y --skyrim_ae=n --skyrim_vr=n && xmake -y
  copy /y build\se1597\windows\x64\release\NoHairClipBack.dll build\release\se1597\NoHairClipBack.dll
  ```
- **AE 1.6.1170 / 1.7.104:**
  ```bat
  xmake f -m release -o build/ae --skyrim_se=n --skyrim_ae=y --skyrim_vr=n && xmake -y
  copy /y build\ae\windows\x64\release\NoHairClipBack.dll build\release\ae\NoHairClipBack.dll
  ```

## Packaging
Run after updating `build\release\{se1597,ae}\NoHairClipBack.dll`:
```bat
powershell -ExecutionPolicy Bypass -File scripts\package_release.ps1
```
