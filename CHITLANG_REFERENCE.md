# ChitLang Language Reference (v2.16)

## Declarations & Structure
- `mod "Name" version "x.y.z"` -- Mod header & `.omwscripts` manifest metadata
- `import math, entity, combat, world, native, events, ui, inventory` -- Tree-shaken stdlib imports
- `const NAME = expr` / `state var = expr` -- Constants & persistent savegame state
- `enum Name:` / `class Name:` / `def fn(a: float) -> float:` -- Enums, OOP metatables, and typed functions
- `cpp_native fn(double x):` / `raw_lua:` -- Inline C++20 DLL plugins & raw Lua escape hatch

## Control Flow & Lifecycle Events
- `if` / `elif` / `else`, `unless cond:`, `match expr:` / `case val:` / `case _:`, `guard cond:`
- `for x in list:`, `while cond:`, `repeat N:`, `break`
- `on init:`, `on save:`, `on load:`, `on frame(dt):`, `every Ns:`
- `on key("X"):`, `on key_release("X"):`, `on mouse_click:`
- `on hit(attacker, target, dmg):`, `on activate:`, `on equip:`, `on event("Name"):`

## Built-in Gameplay Verbs
- `raycast(dist)` -- Casts crosshair ray (`ray.hit`, `ray.actor`, `ray.pos`, `ray.dist`)
- `damage target, amt` / `knockback target, force` / `push target, vx, vy, vz`
- `heal amt` / `restore_magicka amt` / `restore_fatigue amt`
- `spawn "record_id" at pos` / `vfx "mesh.nif" at pos` / `sound "sound_id"`
- `give "record_id", count` / `take "record_id", count` / `teleport cell, pos` / `set_scale target, s`
- `shake intensity, sec` / `rumble intensity, sec` / `hitstop ms` / `cap_fps n`
- `banner "text", sec` / `say "text"` / `notify "text"` / `log "text"` / `broadcast "Event"`

## Player & Ray Properties
- `player.hp`, `player.max_hp`, `player.magicka`, `player.max_magicka`, `player.fatigue`, `player.max_fatigue`
- `player.level`, `player.sneaking`, `player.running`, `player.pos`, `player.cell`, `player.forward`
- `ray.hit`, `ray.actor`, `ray.pos`, `ray.dist`

## CSSE SDK v20 Additions (use csse)
- csse.exec_console(cmd) — Executes a registered CSSE console command (csse_ver, csse_help, or plugin commands) via OpenMW_EngineHooks and returns the reply string.
- csse.lua_stats() — Returns (pcalls, active_states) from the LuaJIT C-VM bridge.
- csse.ver() — Shortcut for csse.exec_console("csse_ver").
- csse.help() — Shortcut for csse.exec_console("csse_help").