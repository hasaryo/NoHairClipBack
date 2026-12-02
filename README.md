```text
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
```

# No Hair Clipping Backpacks (FSMP)

**Source Code:** [https://github.com/hasaryo/NoHairClipBack](https://github.com/hasaryo/NoHairClipBack)  
**Nexus Mods:** *(link placeholder — update after publishing)*

SKSE64 plugin for Skyrim Special Edition (`1.5.97`) and Anniversary Edition (`1.6.1170`, `1.7.104.0`) that prevents **FSMP (Faster HDT-SMP)** physics hair from clipping through equipped backpacks and back-gear.

## Features
- **Zero-Jiggle Smooth Backpack Envelope:** Extracts equipped backpacks (Slot 47 by default, plus named backpack gear and optional cloak/cape slots 46, 48, and 60), prunes front chest straps in bind-pose space, and builds a `16 x 16` Gaussian-smoothed 2D heightfield in torso-local coordinates.
- **Two Hair Modes:** **Tuck Behind Backpack** (default, with inward side-leak containment) and **Drape Over Backpack**.
- **Asymmetric Exponential Smoothing:** Fast engagement (`20 ms`) with smooth configurable release (`80 ms` default) so hair never chatters or twitches.
- **OBody NG & RaceMenu Morph Aware:** Hashes skinned vertex positions and rebuilds automatically on equipment, scale, or morph changes.
- **Optional ESL-Flagged MCM Helper Menu (`NoHairClipBack.esp`):** Toggle On/Off, switch Tuck/Drape mode, tune clearance margin, side-leak containment, smoothing, and cloak/cape slot inclusion in-game.

## Requirements
- [SKSE64](https://skse.silverlock.org/)
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444)
- [FSMP - Faster HDT-SMP](https://www.nexusmods.com/skyrimspecialedition/mods/57339)
- [MCM Helper](https://www.nexusmods.com/skyrimspecialedition/mods/53000) *(optional, for the in-game MCM menu)*

## Installation
1. Download the archive matching your Skyrim version (`SE 1.5.97`, `AE 1.6.1170`, or `AE 1.7.104`).
2. Install with your mod manager (MO2 / Vortex).
3. Enable `NoHairClipBack.esp` (ESL-flagged) if you use MCM Helper.
4. Optional: Configure settings in-game via **MCM -> No Hair Clipping Backpacks (FSMP)** or edit `SKSE/Plugins/NoHairClipBack.ini`.

## Building from Source

### Requirements
- [XMake](https://xmake.io) 3.0.0+
- MSVC C++23 toolchain (Visual Studio 2022 / 2026)
- CommonLibSSE-NG (`lib/commonlibsse-ng`, commit `92a4f91b5`)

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
