# GemRB architecture map (first pass)

Source studied: `gemrb/` (shallow clone of github.com/gemrb/gemrb, commit `009a634`, 2026-12-11).
Size: ~201k lines of C++ (core + plugins), ~43k lines of Python (GUI scripts).

This is the top-level map. Each subsystem below will get its own deep-dive document
(`docs/subsystems/*.md`) before we port it. Line counts are C++ `.cpp+.h`.

## 1. What GemRB is

An open reimplementation of BioWare's Infinity Engine (IE). It ships **no game content**:
it reads the original games' data files (BG1, BG2, IWD, IWD2, PST, the EE editions,
How). Everything game-specific is either in the original data, in GemRB's own
`unhardcoded/` tables (2DA files replacing values the original EXEs hardcoded), or in
per-game Python GUI scripts.

Three layers:

| Layer | Where | Role |
|---|---|---|
| Core (C++) | `gemrb/core` | Engine: world simulation, scripting VM, rules, GUI toolkit, resource system |
| Plugins (C++) | `gemrb/plugins` | One plugin per file format / backend (importers, video, audio, effect opcodes) |
| GUIScripts (Python) | `gemrb/GUIScripts` | All menus, character generation, inventory, level-up, journal etc., per game |

## 2. Boot and main loop

- `GemRB.cpp` → `Interface` (`core/Interface.cpp`, the global `core`): reads `GemRB.cfg`,
  loads plugins (`PluginLoader`, `PluginMgr`), mounts resource sources, loads game-type
  config, starts Python (`plugins/GUIScript`) and runs `GUIScripts/<game>/Start.py`.
- `Interface::Main()` is the frame loop: poll events (`GUI/EventMgr`), `HandleFlags()`
  (deferred requests such as load game, quit, change map), `GameLoop()`, then draw the
  window tree (`GUI/WindowManager`), then `Video::SwapBuffers`.
- `GameLoop()` → `GSUpdate()` asks `GlobalTimer` whether an AI tick elapsed (frozen while a
  dialog has `DF_FREEZE_SCRIPTS`). On a tick: `Game::UpdateScripts()`.
- `Game::UpdateScripts()`: global script update → drain finished background pathfinding →
  each loaded `Map::UpdateScripts()` → combat-music counter → unload maps above
  `MAX_MAPS_LOADED` → `PathFinderScheduler::Sync` → timed events (death window) →
  party-wiped / party-overflow checks that call into Python.

**Timing.** The simulation is tick-based, not frame-based. `Time.defaultTicksPerSec`
(15 AI ticks/s in the originals), with round, turn, attack-round, fade lengths read from
`gametime.2da`; one hour = 300 s, one day = 24 h. Rendering runs at display rate and
interpolates animation independently. A faithful port must keep this split: a fixed-step
simulation in `_physics_process`-style ticks, decoupled from Godot's render frame.

## 3. Resource system (`core/ResourceManager`, `core/System/VFS`, `core/Streams`)

- Resources are addressed by **ResRef** (8-char, case-insensitive name) + **type id**
  (`Resource.h`, `ie_restype.py`).
- Lookup order is a stack of `ResourceSource`s: override dirs → GemRB `override/` and
  `unhardcoded/<game>` → `shared` → game `CHITIN.KEY` index into BIF archives
  (`KEYImporter`, `BIFImporter`) → cached/decompressed BIFC/BIF (`ZLibManager`) → save
  game folder.
- Streams: `DataStream` abstraction (file, memory, mmap, sliced), endian helpers.
- Godot mapping: a custom `ResourceFormatLoader` set, or a runtime VFS in GDScript/C#/
  GDExtension. Decision pending (see Open questions).

## 4. File formats (plugins, one per format)

| Format | Plugin | Content |
|---|---|---|
| KEY / BIF / BIFC / SAV | KEYImporter, BIFImporter, SAVImporter | archives and index |
| 2DA / IDS / INI | 2DAImporter, IDSImporter, INIImporter | tables, symbol lists, spawn ini |
| TLK | TLKImporter | localized string table (StrRefs), tokens like `<CHARNAME>` |
| BAM | BAMImporter | paletted RLE sprite animations (cycles/frames) |
| MOS / TIS / PVRZ | MOSImporter, TISImporter, PVRZImporter | backgrounds, area tiles, EE compressed textures |
| WED | WEDImporter | area tilemap layout, overlays (water/lava), door tiles, wall polygons |
| ARE | AREImporter (2.7k) | area: actors, regions, containers, doors, ambients, spawns, notes, map bitmaps |
| CRE | CREImporter (2.9k) | creatures: stats, inventory, spells, scripts; V1.0/1.2/2.2/9.0 variants |
| ITM / SPL / EFF / PRO | ITMImporter, SPLImporter, EFFImporter, PROImporter | items, spells, effects, projectiles |
| DLG | DLGImporter | dialog state graph with trigger/action text |
| BCS | (core GameScript parser) | compiled AI scripts |
| CHU | CHUImporter | GUI window/control layouts |
| GAM / WMP / STO | GAMImporter, WMPImporter, STOImporter | save state, world map, stores |
| BMP / PNG / PLT | BMPImporter, PNGImporter, PLTImporter | images; PLT = paperdoll recolorable |
| ACM / WAV / OGG / MUS | ACMReader, WAVReader, OGGReader, MUSImporter | sound, music playlists |
| MVE / BIK | MVEPlayer, BIKPlayer | movies |
| TTF | TTFImporter | fonts (BAM fonts handled in core) |

The authoritative external reference for all byte layouts is the IESDP
(Infinity Engine Structures Description Project). GemRB's importers are the reference
for how fields are *interpreted*. Both will be used.

## 5. World model (`core/Map`, `core/Scriptable`, `core/Game`)

- `Game`: party, NPC pool, global variables, journal, game time, loaded maps, world map.
- `Map` (area): tilemap (`TileMap`, `TileOverlay`), search/height/light bitmaps
  (`TileProps`), wall polygons, actors, doors, containers, info points, ambients,
  area animations, spawns (`IniSpawn` for PST/IWD), projectiles, particles, fog of war
  (`FogRenderer`), reverb.
- `Scriptable` class tree (`core/Scriptable`, 19k lines):
  `Scriptable` → `Selectable` → `Movable` → `Actor`; `Highlightable` → `Door`,
  `Container`, `InfoPoint`. Every scriptable has up to 8 script slots, an action queue,
  local variables, triggers list, overhead text.
- `Actor` (the largest class): stats (base + modified, `ie_stats.py`), `Inventory`
  (slot layout from `slottype.2da`), `Spellbook`, `CombatInfo`, `CharAnimations`
  (animation id → BAM resref rules, palettes, orientations), effect queue, PC stats.
- Movement: `PathFinder` (A* on the search map, 16 orientations), `PathFinderScheduler`
  runs path requests on worker threads and syncs once per tick.

## 6. Game scripting (`core/GameScript`, 23k lines) — the heart of behaviour

- BCS scripts are blocks of `IF <triggers> THEN RESPONSE #weight <actions> END`.
- Registry in `GameScript.cpp`: **426 triggers, 629 actions, ~150 object selectors**
  (`Player1`, `NearestEnemyOf`, `LastAttackerOf`, …). IDS files (`trigger.ids`,
  `action.ids`, `object.ids`) map names to opcodes per game.
- Evaluation: each tick a scriptable runs its scripts top-down; first block whose
  triggers pass queues its chosen response's actions. Actions are instant or blocking
  (`ProcessActions`), with interruptibility flags.
- `ParseBCS`/`ParseText`: compiled and text forms (dialog actions are text compiled at
  load). `Matching`/`Targets`: object filtering and target lists.
- Dialogs (`Dialog`, `DialogHandler`): states, transitions gated by triggers,
  actions executed on transition, journal entries; UI driven via Python callbacks
  (`GUIWORLD.DialogStarted`, `NextDialogState`, …).

## 7. Rules and effects

- Effects are the universal mechanism for anything that changes a creature: item
  bonuses, spells, potions, states. `Effect`, `EffectQueue` (timing modes: duration,
  permanent, while-equipped, delayed, …; resistance, saving throws, probability rolls).
- Opcode implementations: `FXOpcodes` (376 effects, shared BG-style), `IWDOpcodes` (114),
  `PSTOpcodes` (26). Spec notes in `docs/en/Engine/Effects.txt`.
- Spells/items: casting, headers by level, projectiles (`ProjectileServer`, `PRO`),
  scripted visual effects (`ScriptedAnimation`, `VEFObject`), particles.
- Combat: `CombatInfo`, THAC0/AC, attacks per round, criticals, damage types/resists,
  mostly table-driven (`unhardcoded/*/*.2da`, ~100 tables per game).
- 3E rules for IWD2 (feats, `ie_feats.py`) live alongside AD&D 2E rules, switched by
  game-type flags.

## 8. Rendering (`core/Video`, `plugins/SDLVideo`, `core/Sprite2D`, `core/Palette`)

- Abstract `Video` driver; the SDL2 backend (optionally OpenGL) is the only real one.
- Everything is 2D sprites: paletted 8-bit with RLE, plus 32-bit. Per-draw blit flags:
  palette tinting (colour gradients from `Charcolors`), shadow/transparent indices,
  greyscale/sepia (petrify, stone), blending modes, mirroring, stencil (wall
  occlusion via WED wall polygons dithering actors behind walls).
- Draw order per area: tiles → overlays (animated water) → area animations / actors /
  doors sorted by y and height → projectiles/VVCs → fog/explored mask → GUI.
- Godot mapping: shaders for palette lookup and blit flags; `CanvasItem` y-sort;
  stencil via shader masks. Pixel-exact match must be validated side by side.

## 9. GUI (`core/GUI`, 16k lines) + Python (`plugins/GUIScript`, `GUIScripts/`)

- Retained-mode toolkit: `View` → `Window`, `Control` → `Button`, `Label`, `TextArea`
  (rich text system with BAM fonts), `TextEdit`, `ScrollBar`, `Slider`, `Progressbar`,
  `MapControl`, `WorldMapControl`, and `GameControl` (the game viewport: selection,
  cursor modes, formations, targeting, hotkeys).
- Layouts come from CHU; behaviour comes entirely from Python. `GUIScript.cpp` exposes
  **281 `GemRB.*` functions** to Python, plus metaclass wrappers (`GUIClasses.py`).
- Per-game folders (`bg1`, `bg2`, `iwd`, `iwd2`, `pst`, `demo`) override common scripts.
- Godot mapping: either embed Python (not native to Godot) or port the 43k lines of
  Python to GDScript. Major decision (see Open questions).

## 10. Audio (`core/Audio`, `OpenALAudio`, `SDLAudio`)

- Sound effects with 3D-ish positional attenuation (`SpatialMonitor`), area ambients
  (`AmbientMgr`, day/night, radius, random intervals), music via MUS playlists of ACM
  segments with loops/branch points (`MusicLoop`), area reverb (`MapReverb`, EAX-like).

## 11. Saving (`GAMImporter`, `SAVImporter`, `SaveGameIterator`)

- A save is a folder: `BALDUR.GAM` (party, globals, journal), `.SAV` archive of every
  visited area's ARE (compressed), stores, world map, portraits/screenshot.
- `SaveGameAREExtractor` lazily unpacks areas from the save.

## 12. Configuration and game-type differences

- `GemRB.cfg` (user), `docs/en/gemrb_ini.txt` / `default_ini.txt` (per-game `gem.ini`
  feature flags). `unhardcoded/<game>/*.2da` replaces hardcoded EXE values; `override/`
  ships fixes and missing resources. Behaviour forks via `GameType` and ~100 feature flags
  (`InterfaceConfig`, `GF_*` / `HasFeature`).

## 13. Platform/infra

CMake build; SDL2, Python 3, OpenAL, zlib, libpng, Vorbis, optional VLC, Tracy profiler.
Ports: Linux, macOS, Windows, Android, Vita, Amiga. Tests in `gemrb/tests` (gtest) and
`testing/`.

## 14. Port order proposal (to discuss)

1. Resource VFS + KEY/BIF/2DA/IDS/TLK readers (gives access to everything).
2. BAM/MOS/TIS/WED → static area rendering with palettes (first visible milestone).
3. ARE/CRE + actor animations + pathfinding (walk around an area).
4. GameScript VM (BCS) + dialogs.
5. Effects/opcodes + items/spells + combat.
6. GUI toolkit + CHU + the Python GUI layer.
7. Audio, movies, saving, world map, remaining game types.

## 15. Open questions for you

- **License.** GemRB is GPL-2.0-or-later. A 1:1 port that follows its code is a
  derivative work and must also be GPL. Your own later game can stay separate if it only
  uses the engine. Fine with GPL for the engine?
- **Language.** GDScript only, C# or a GDExtension in C++ for the hot paths (BCS VM,
  pathfinding, blitting)?
- **GUI scripts.** Port all Python GUI scripts to GDScript, or keep Python embedded?
- **Target data.** Which original game do we validate against first (BG2 is the most
  complete in GemRB)? You need a legally owned copy installed on this Mac.
