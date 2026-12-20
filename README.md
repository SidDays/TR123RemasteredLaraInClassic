# Remastered Lara in Classic Mode for Tomb Raider I–III Remastered

A runtime mod for **Tomb Raider I–III Remastered** that renders **Remastered HD Lara (`.TRM` outfits & braid)** inside **Classic graphics mode** across **TR1, TR2, and TR3**—unlocking every official outfit and custom `.TRM` outfit mod in Classic mode from both the **Pause Menu** and **Photo Mode**.

> Looking to swap **authentic 1996–1998 Classic low-poly outfits** instead? See the companion standalone mod [**ClassicModeOutfits**](https://github.com/SidDays/TR123RemasteredClassicModeOutfits)!

---

## Features

- **All 41+ official & custom `.TRM` outfits in Classic mode:** Works seamlessly with every official outfit (TR1–3, Golden Mask, FMV, AOD, bonus outfits) as well as community custom `.TRM` outfit mods.
- **Matching `.TRM` braid across TR1, TR2, and TR3:** Enables the Remastered braid draw gate in Classic mode so outfits display their proper Remastered hair/braid.
- **Selectable lighting model (`LightingMode`):**
  - `classic` *(default)* — Bridges Classic room lighting (`ls_adder` in TR1/TR2, Classic RGB ambient/sun/point lights in TR3) onto Remastered Lara so she blends with Classic environments.
  - `remastered` — Runs the game's full Remastered per-room & dynamic lighting pipeline on Lara.
- **Un-greyed Outfit menus:** Makes the Outfit selector selectable and white in both the Pause Menu (**Options → Outfit**) and **Photo Mode** while in Classic graphics mode.
- **Non-destructive & mod-compatible:** Never modifies game files on disk. Loads via a full 47-export `hid.dll` proxy, avoiding conflicts with:
  - **ReShade** (`opengl32.dll` / `dxgi.dll`)
  - **TRR Mods / New Modern Controls** (`winmm.dll`)
  - **Tomb Raider I–III Reforged**
- **Update-resilient:** Uses AOB pattern scanning inside `tomb1.dll`, `tomb2.dll`, and `tomb3.dll` with safe fallbacks rather than hardcoded binary offsets.

> **Note:** Both `RemasteredLaraInClassic` and `ClassicModeOutfits` load via `hid.dll`, so install only the one you want active at a time.

---

## Installation

1. Download the release archive (`RemasteredLaraInClassic.zip`).
2. Copy `hid.dll` and `RemasteredLaraInClassic.ini` into your **Tomb Raider I–III Remastered** installation folder (next to `tomb123.exe`).
3. *(Linux / Steam Deck)* Set your Steam launch options to:
   ```
   WINEDLLOVERRIDES="hid=n,b" %command%
   ```
4. Launch the game, switch to Classic graphics mode, and choose any outfit via the Pause Menu (**Options → Outfit**) or **Photo Mode**.

### Uninstall

Delete `hid.dll`, `RemasteredLaraInClassic.ini`, and (optionally) `RemasteredLaraInClassic.log` from your game folder.

---

## Configuration (`RemasteredLaraInClassic.ini`)

| Section | Key | Default | Description |
| --- | --- | --- | --- |
| `[General]` | `Enabled` | `1` | Master switch (`0` runs as a pure `hid.dll` pass-through proxy). |
| `[General]` | `LightingMode` | `classic` | `classic` (bridges Classic room shade/RGB) or `remastered` (full Remastered lighting rig). |
| `[General]` | `EnableOutfitMenuInClassic` | `1` | Un-greys the Outfit selector in both the Pause Menu and Photo Mode while in Classic mode. |
| `[General]` | `EnableLogging` | `1` | Writes diagnostic logs to `RemasteredLaraInClassic.log`. |
| `[General]` | `LogLevel` | `1` | `0` = Errors, `1` = Info, `2` = Debug. |

---

## Known Limitations

- In `LightingMode = classic`, Lara matches the room's Classic ambient/sun lighting smoothly, but dynamic local light sources (flares, flames, enemy glow) are less pronounced than on native low-poly Classic meshes. Switch to `LightingMode = remastered` in `RemasteredLaraInClassic.ini` if you prefer dynamic Remastered lighting on Lara.

---

## Building from Source (Windows x64)

Requirements:
- Visual Studio 2022 or newer (Desktop development with C++, x64 MSVC, CMake, MASM)
- Ninja (optional; automatically falls back to Visual Studio generator)

```powershell
# Build Release x64
.\scripts\build.ps1

# Build and create a distributable zip under dist\RemasteredLaraInClassic.zip
.\scripts\package.ps1

# Optional: build and deploy to your local game folder via environment variable
$env:TR123_GAME_DIR = "<path-to-Tomb Raider I-III Remastered>"
.\scripts\build.ps1 -Deploy
```

### Project Structure

- `src/proxy/` — Full 47-export x64 `hid.dll` proxy loader.
- `src/core/` — Configuration (`RemasteredLaraInClassic.ini`), logging, and host PE fingerprinting.
- `src/hooks/` — Minimal `LoadLibrary*` IAT hooks on `tomb123.exe` to detect `tomb1.dll` / `tomb2.dll` / `tomb3.dll`.
- `src/runtime/` — AOB-based patches for `.TRM` Lara & hair rendering in Classic mode, Classic/Remastered lighting bridge, and Pause Menu / Photo Mode un-greying.
- `config/` — Default `RemasteredLaraInClassic.ini`.
- `scripts/` — Build (`build.ps1`) and release packaging (`package.ps1`) scripts.
