<p align="center">
  <img src="assets/boomdeck_icon_256.png" width="112" alt="BOOMDECK icon" />
</p>

<h1 align="center">BOOMDECK</h1>

<p align="center">
  <strong>Ultra-fast C++20 VFX Soundpad &amp; Live Voice FX Engine for Windows</strong><br />
  Dual Speaker/Mic routing · +48 dB Mic Boost · Bass Boosted Meme DSP · Direct3D 11 GPU Shaders
</p>

<p align="center">
  <img src="assets/screenshot.png" alt="BOOMDECK v1.3 Screenshot" width="900" />
</p>

---

## Features

- **Blazing Fast Native Performance** — Modern C++20 + Direct3D 11 + Dear ImGui + WASAPI (`miniaudio`). ~1.3 MB self-contained executable with zero external runtime DLLs, non-blocking background waveform/cover startup scan, 48 MB LRU clip cache, downsampled 512px cover textures, compact font atlas, and ~70 MB RAM at idle.
- **GPU-Accelerated VFX & Animations** — Fullscreen HLSL audio-reactive aurora/synthwave shader, radial bass orb, 48-bar FFT spectrum analyzer, click ripples, pad spark bursts, floating combo popups, chromatic aberration on heavy bass hits, 5 color themes, VFX intensity slider, and restrained drop-only background shake.
- **Dual Output Routing (`Speaker` | `Mic` | `Both`)**
  - Independent **My Ears** (`0–200%`) and **Mic Send** (`0–200%`) volume controls + live meters and mute toggles.
  - **Real Mic Voice Mixing** — Mix your physical microphone voice together with soundpad sounds into a virtual cable (e.g. free VB-CABLE) for Discord and games.
- **+48 dB Mic Boost & Meme DSP Presets**
  - Mic Boost slider from **`0 dB` to `+48 dB`** with quick jumps (`0`, `+18`, `+32`, `+42 dB`) and selectable clipping modes (**Limiter**, **Saturate**, **HardClip**).
  - One-click presets: **`BASS BOOSTED MEME`**, **`DEEP FRIED`**, **`EARRAPE +45 dB`**, **Bass Boost**, **Megaphone**, **Nightcore**, **Slowed + Reverb**, and **Clean**.
  - Full **Fine-Tune EQ & DSP** tab (60 Hz Sub Bass, 145 Hz Bass, 900 Hz Mid, 6 kHz Treble, Sub-Harmonic Rumble, Overdrive, Bitcrush, Reverb, Speed/Pitch, Radio Bandpass).
- **Live Voice FX (Real Mic Processing)**
  - Toggle **`Voice FX`** to apply the active preset, EQ, and boost directly to your **real microphone voice** in real time.
  - Built-in **Noise Gate** (`-65` to `-18 dB`), **zero-DC drive**, **24 Hz DC blocker**, gated sub-harmonic rumble, and **`Hear Myself` (Sidetone)** preview.
- **Organized Tabbed UI (`Soundboard` | `FX` | `Stats` | `Settings`)**
  - **Soundboard:** Simplified layout with multiple playlists, drag-and-drop import, waveform seek bar, Loop (`Off / 1 / All`), **Overlap / Single** mode (*stop previous sound when playing a new one*), Search, and a compact `...` menu for Shuffle and Grid/List view.
  - **Global Action Keybindings (`Settings → Keybindings`):** Bind global hotkeys for **Pause / Resume**, **Stop All**, **Next / Previous Sound**, **Mute Mic Send**, **Toggle Voice FX**, and **Toggle Meme Bass**. Supports `End`, `Home`, `Ins`, `Del`, `PgUp/PgDn`, Arrows, `Pause`, `ScrLk`, `NumLk`, `PrtSc`, `Caps`, `Space`, `Tab`, `Enter`, `Bksp`, `L/R Shift/Ctrl/Alt`, `F1–F24`, Numpad, Mouse `X1`/`X2`, and OEM punctuation.
  - **Automatic In-Place GitHub Updater & What's New:** Checks GitHub Releases asynchronously on startup via WinHTTP, shows a glowing header pill (`Update vX.Y.Z`) and **What's New** release notes popup, and updates `BoomDeck.exe` **in-place** (removing the old binary and restarting while preserving all playlists, sounds, covers, and settings).
  - **Saved Custom Presets:** Save your own EQ, DSP, clipping mode, and Mic Boost (`0 → +48 dB`) combinations by name in the **`FX`** tab, reload in 1 click, update by saving the same name, or delete anytime.
  - **Custom & Embedded Cover Images on Cards:** Automatically extracts embedded artwork from **MP3 (ID3v2 `APIC`)**, **FLAC (`PICTURE`)**, and **M4A/MP4 (`covr`)** files, plus manual `PNG`/`JPG`/`BMP`/`GIF`/`TGA` images via right-click → **Set Cover Image...** or drag-and-drop — rendered with smooth fade-in, subtle hover zoom, center-crop, and readable gradient scrim.
  - **Arabic Shaping & BiDi Support:** Pure C++20 Arabic contextual shaping (connected letters + Lam-Alef ligatures) and RTL visual reordering with merged Arabic fonts.
  - **Smooth Tab Transitions:** Gliding active nav indicator and cubic ease-out fade + slide transitions across `Soundboard`, `FX & Presets`, `Stats`, and `Settings`.
  - **Broad Format Support:** `WAV`, `MP3`, `FLAC`, `OGG` via `miniaudio` + **`M4A`, `AAC`, `WMA`, `MP4`, `MOV`, `OPUS`, `WEBM`** via Windows Media Foundation (full Unicode filename support).
  - **Starter Meme Sound Pack:** Synthesizes 8 playable WAV sounds (`F1–F8`: Vine Boom, MLG Airhorn, 808 Bass Drop, Bruhh Wobble, Laser Zap, Arcade Coin, Dramatic Hit, Neon Bass Beat) on first launch if `sounds/` is empty.
  - **Stats Dashboard:** Total sounds, total plays, bass-boosted plays, time played, peak dB ever hit, highest combo, and Top-5 leaderboard.
  - **Auto-Saved Settings:** Persists playlists, audio devices (by name), volumes, boost, FX, noise gate, hotkeys, cover images, theme, and stats to `boomdeck_data.json`.

---

## Routing Through Your Microphone (Discord / Games)

Windows blocks standard desktop apps from injecting audio directly into a hardware microphone capture endpoint without a signed driver/APO. The safe, anti-cheat-friendly setup is:

1. Download and install free **[VB-CABLE](https://vb-audio.com/Cable/)**.
2. Open **BOOMDECK → `Settings` → `Audio Devices`** and click **`Refresh`**.
3. BOOMDECK auto-selects **`Speakers (VB-Audio Virtual Cable)`** as **Mic Output**.
4. In **Discord / your game**, set **Input Device / Microphone** to **`CABLE Output (VB-Audio Virtual Cable)`**.
5. *(Optional)* Enable **Mix My Real Mic Voice Into Output** (and pick your real microphone) so friends hear both your voice and your sounds together!

---

## Keyboard Shortcuts

| Key | Action |
|---|---|
| `Space` | Play / Pause active track |
| `Esc` | Stop All sounds |
| `←` / `→` | Seek ±5 seconds |
| `F1`–`F8` | Starter sound hotkeys (rebindable via right-click → **Edit**) |
| Right-click card | Play, Set/Clear Cover Image, Favorite, Edit/Hotkey, Remove |

---

## Build From Source (Windows)

### Requirements
- Visual Studio 2022 (or Build Tools) with C++ x64 toolchain (MSVC 19.3+)
- CMake 3.20+
- Ninja *(optional, recommended)*

All third-party headers (`imgui`, `miniaudio`, `stb_vorbis`, `stb_image`, `nlohmann/json`) are vendored inside `third_party/`.

```bat
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The standalone executable will be generated at `build\BoomDeck.exe`.

---

## Third-Party Credits

- [Dear ImGui](https://github.com/ocornut/imgui) (MIT)
- [miniaudio](https://github.com/mackron/miniaudio) (Public Domain / MIT-0)
- [stb](https://github.com/nothings/stb) — `stb_vorbis` & `stb_image` (Public Domain / MIT)
- [nlohmann/json](https://github.com/nlohmann/json) (MIT)

---

## Creator

Created by **[BuilderH7X](https://github.com/BuilderH7X)**.

---

## License

Released under the [MIT License](LICENSE).
