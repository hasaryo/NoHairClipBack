No Hair Clipping Backpacks (FSMP) - SKSE Plugin
Copyright (C) 2026 hasaryo

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version, with the CommonLibSSE-NG Modding
Exception (see EXCEPTIONS.md).

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License in LICENSE.txt for more details.

You should have received a copy of the GNU General Public License
along with this program. If not, see https://www.gnu.org/licenses/.

================================================================================

# No Hair Clipping Backpacks (FSMP)

Source Code: https://github.com/hasaryo/NoHairClipBack
Nexus Mods: https://www.nexusmods.com/skyrimspecialedition/mods/PLACEHOLDER

SKSE64 plugin for Skyrim Special Edition (1.5.97) and Anniversary Edition
(1.6.1170, 1.7.104.0) that prevents FSMP (Faster HDT-SMP) physics hair from
clipping through equipped backpacks and back-gear.

## Features
- Zero-jiggle smooth 16x16 Gaussian-smoothed backpack heightfield envelope.
- Two hair modes: Tuck Behind Backpack (default) and Drape Over Backpack.
- Asymmetric exponential smoothing (20 ms engage / configurable release) with
  side-leak containment.
- OBody NG & RaceMenu morph aware (hashed vertex rebuild detection).
- Optional In-Game Menu (choose only one in the FOMOD installer):
  either a zero-ESP SKSE Menu Framework ImGui menu OR an ESL-flagged
  SkyUI / MCM Helper menu (NoHairClipBack.esp), or None (INI only).

## Requirements
- SKSE64 (https://skse.silverlock.org/)
- Address Library for SKSE Plugins
  (https://www.nexusmods.com/skyrimspecialedition/mods/32444)
- FSMP - Faster HDT-SMP
  (https://www.nexusmods.com/skyrimspecialedition/mods/57339)
- Optional in-game menu (choose at most one in the FOMOD):
  - SKSE Menu Framework (https://www.nexusmods.com/skyrimspecialedition/mods/120352)
  - MCM Helper (https://www.nexusmods.com/skyrimspecialedition/mods/53000)

## Building from Source

### Requirements
- XMake 3.0.0+ (https://xmake.io)
- Visual Studio 2022 / 2026 MSVC C++23 toolchain
- CommonLibSSE-NG (lib/commonlibsse-ng, commit 92a4f91b5)

### Clone
```bat
git clone --recurse-submodules https://github.com/hasaryo/NoHairClipBack.git
cd NoHairClipBack
```

### Build for Skyrim SE 1.5.97
```bat
xmake f -m release -o build/se1597 --skyrim_se=y --skyrim_ae=n --skyrim_vr=n -y
xmake build -y
```

### Build for Skyrim AE 1.6.1170 / 1.7.104.0
```bat
xmake f -m release -o build/ae --skyrim_se=n --skyrim_ae=y --skyrim_vr=n -y
xmake build -y
```
