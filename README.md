

# Chit Studio & ChitScript (v8.0.0) — Pure C++20 OpenMW Health Check, Scripting Language & CSSE Bridge

**ChitScript** is a 100% pure C++20, zero-dependency Windows x64 studio and ahead-of-time gameplay compiler for **OpenMW 0.49, 0.50, and 0.51+**. It compiles indentation-based `.chit` mods into nil-safe OpenMW-Lua packages + native C++20 `.dll` plugins, audits load orders, and links live to a running `openmw.exe` session via **[OpenMW_NativeLoader (CSSE)](https://github.com/muahwii/OpenMW_NativeLoader)**.


## What's New in v8.3.0 (Linux x64 + Frame Profiler & Auto-Optimizer)

- **Native Linux x64 & Steam Deck CLI (`ChitLang-v8.3.0-linux-x64.tar.gz`):** Prebuilt zero-dependency C++20 `chitlang` & `chit` binaries with automatic `~/.config/openmw` and Steam Deck Flatpak OpenMW path detection (`./chit install` installs to `~/.local/bin`).
- **Frame-Budget & Allocation Profiler (`chit profile`):** Ranks every active Lua script's per-frame `onUpdate` cost (`O(N^2)` spatial loops, per-frame raycasts, vector3/string allocations, unthrottled ticks) across hundreds of mods in ~400ms.
- **Non-Destructive Modlist Optimizer (`chit optimize --apply` / `--rollback`):** Generates a high-priority `ChitOptimizedPatch/` overlay throttling heavy background `onUpdate` scripts, flags oversized `>16MB` DDS textures, strips UTF-8 BOMs from `openmw.cfg`, and creates automatic `.chitopt.bak` snapshots.
- **Compatibility Patch Synthesizer (`chit synth-patch`):** Automatically generates a drop-in `ChitAutoPatch/` mod bridging cross-mod `GLOBAL` interface collisions and dampening event ping-pong loops.
## Key Capabilities
- **ChitLang Native C++20 AOT Compiler (`dist\chitlang.exe` / `chit.exe`):**
  - Compiles expressive `.chit` gameplay scripts into complete OpenMW 0.51+ mod packages (`player.lua`, `global.lua`, `.omwscripts`, `l10n`) plus inline `cpp_native` C++20 `.dll` plugins.
  - First-class **`import csse`** module binding directly into CSSE's LuaJIT 5.1 C-VM namespace (`csse.call`, `csse.resolve`, `csse.cosave_write`, `csse.cosave_read`, `csse.is_key_down`, `csse.consume_key`, `csse.sdk_version`).
  - Built-in static validator and Lua 5.1 runtime sandbox (`chit validate-all examples\pack VALIDATION_REPORT.md` & `chit verify-all examples\pack` — `36/36` showcase presets passing with 0 errors).
- **Native Win32 Dark IDE Studio (`dist\ChitScript.exe` — `1.2 MB` pure C++20):**
  - RichEdit syntax highlighting, auto-indent, `Ctrl+F` Find, status bar, Load Order & `openmw.cfg` editor, `openmw.log` error inspector, and live shared-memory telemetry + Lua hot-injector (`Local\OpenMW_PluginState` / `Local\OpenMW_PluginCmd`).
- **One-Click Load-Order & Script Auto-Fixer (`28` Audit Rules `CS001`—`CS901`):**
  - Fixes wrong plugin master ordering (`openmw.cfg`), duplicate/missing `content=` entries, missing `data=` paths, unreferenced `.omwscripts`, deprecated enums (`ShortBlade`), handler casing (`OnUpdate` -> `onUpdate`), and silent UTF-8 BOM bugs with automatic `.bak` snapshots.

![Chit Studio Preview](assets/chit-studio-preview.jpg)

## One-Line Auto-Install (Windows x64)

```powershell
irm https://raw.githubusercontent.com/muahwii/ChitScript-ChitLang/main/install.ps1 | iex
```

Or extract any release .zip and run `chitlang.exe install` to register `chit` in your User `PATH` and create Start Menu + Desktop shortcuts.

## Quick Start
1. Build from source in pure C++20 (`x86_64-w64-mingw32-g++` + `windres`):
   ```powershell
   .\build.ps1 -Clean -Package
   ```
2. Run **`dist\ChitScript.exe`** for the Dark IDE Studio, or compile any `.chit` mod from the CLI:
   ```powershell
   chit compile-lua examples\pack\032_CsseSynchronousCppBridge.chit dist_lua
   ```
3. Launch OpenMW with **[OpenMW_NativeLoader (CSSE)](https://github.com/muahwii/OpenMW_NativeLoader)** installed and click **`Live OpenMW`** in ChitScript Studio to stream real-time telemetry or hot-inject Lua snippets.

