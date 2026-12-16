# Yermuki

**Sega Saturn emulator frontend for Windows**  
**Version: 1.0.0 Alpha** · Author: **kimi**

> **This is an early alpha build.**  
> Expect bugs, incomplete features, and games that do not run correctly yet.  
> Feedback and test reports are welcome.

---

## Status (Alpha)

| Area | State |
|------|--------|
| Menu / navigation | Working |
| Game list + launch | Working for many titles |
| BIOS select | Working (copies into engine names) |
| Keyboard / mouse | Working |
| Gamepad (Xbox / PS3 / PS4 / PS5) | Auto-detect |
| Themes / FPS / resolution | Working |
| **Audio** | **Known issues** (timing / slowdown / glitches) |
| **Japanese releases** | **Known issues** (crashes or fail to boot on some dumps) |
| Cheats / patches folders | Listed only (not fully applied in-core yet) |

**Do not treat this build as stable.** Save often in-game if a title works; exit safely with Esc back to the menu when possible.

---

## Known problems

### Sound
- Audio may run slightly slow, stutter, or desync from video.
- Menu ↔ game transitions can still cause short glitches.
- Sample-rate matching is experimental in this alpha.

### Japanese games
- Some Japanese disc images may **crash** the app or fail after BIOS select.
- Prefer tested **CUEs/CHDs** with a matching regional BIOS when possible.
- Non-ASCII file names are shown in a simplified form in the list; paths on disk are unchanged.

### Display
- Output resolution (480p–1440p) scales the Saturn framebuffer to the window. It is not a full internal hi-res core mode.
- Fullscreen exclusive mode is not finalized.

---

## Requirements

- Windows 10/11 **x64**
- `Yermuki.exe` + `SDL2.dll` in the same folder
- `cores/saturn_engine.dll` (Saturn libretro-compatible engine)
- Saturn **BIOS** in `system/` (user-supplied; not included)

---

## Folder layout

```
Yermuki.exe
SDL2.dll
cores/
  saturn_engine.dll
system/          ← BIOS (.bin)
games/           ← .chd / .cue / .iso
saves/
cheats/
patches/
assets/
  themes/        ← menu backgrounds theme0–theme4
```

---

## Quick start

1. Unzip the release archive completely.
2. Put BIOS files into `system/`.
3. Put games into `games/`.
4. Run `Yermuki.exe`.
5. **BIOS** → select a BIOS → Enter.  
6. **GAMES** → select a title → **GAME INFO** → **PLAY**.

**Esc** — back / leave game to list.

---

## Controls (default)

| Action | Keyboard |
|--------|----------|
| Menu navigate | Arrow keys / mouse |
| Confirm | Enter / click |
| Back | Esc |
| In-game (default) | Z/X/A/S style binds — change under **REMAP BUTTONS** |

Gamepad is detected automatically (Xbox / DualShock / DualSense style names).

---

## Settings (overview)

- **OUTPUT RES** — real window size (480p / 720p / 1080p / 1440p)
- **FPS CAP** — 30 / 60 (VSync) / 90 / 120
- **FPS COUNTER** + position (left / center / right)
- **MENU THEME** — 5 backgrounds
- **LANGUAGE** — EN / RU label
- **VIBRATION** — on supported pads
- **REMAP BUTTONS** — keyboard and pad (Tab switches mode)

---

## Legal

- **Yermuki** frontend © kimi.
- The bundled Saturn **engine** is a libretro-compatible core derived from open-source Mednafen/Beetle-style projects and is subject to **GPLv2** (or later) obligations.  
  See `LEGAL.txt` in the release package.
- **No copyrighted BIOS or commercial ROMs are included.** You must provide your own legally obtained BIOS and dumps.
- SEGA and Sega Saturn are trademarks of their respective owners. This project is not affiliated with SEGA.

---

## Building from source

```bat
cmake -B build -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
```

Or MinGW / Dev-C++: compile `src/main.c` + `src/core_loader.c`, link **SDL2**, place `SDL2.dll` and `cores/saturn_engine.dll` beside the exe.

---

## Roadmap (after Alpha)

- [ ] Stabilize audio path
- [ ] Improve Japanese / non-ASCII path and BIOS edge cases
- [ ] Apply cheats/patches through the core
- [ ] Optional exclusive fullscreen
- [ ] Cover art from `games/` side images

---

## License note for GitHub

Frontend code in this repository is provided for the Yermuki project by **kimi**.  
Redistribution of the binary must keep `LEGAL.txt` and respect the engine’s GPL terms.

---

**Yermuki 1.0.0 Alpha** — expect bugs; thank you for testing.
