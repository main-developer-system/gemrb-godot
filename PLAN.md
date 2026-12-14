# PLAN

## Vision
Remake the GemRB engine 1:1 in Godot, then build an original game on it.

## Status (2026-12-12, stage 6 done)
- GemRB cloned to `gemrb/` (upstream commit 009a634, not tracked here).
- First-pass architecture map: docs/GEMRB_ARCHITECTURE.md.
- BG2 demo extracted from ISO to external/bg2demo-game (install layout; raw unshield output in external/bg2demo). Full-game chitin.key lists 76 BIFs the demo does not ship; expected.
- Resource layer ported (KEY, BIF/BIFC, directory sources, GemRB search order, 2DA, IDS, TLK) and tested: engine/build/resource_tests and godot/tests/resource_smoke.gd.
- Area viewer: godot/tools/area_viewer.tscn (main scene) renders demo areas through the tile shader.
- Creatures: godot/tools/actor_gallery.tscn shows every distinct demo animation; godot/tools/area_walk.tscn walks a party on demo areas by click (engine/build/path_tests checks pathfinding and walking on all 8 demo areas).
- Areas load whole from their ARE: creatures, animations, doors that open and block paths, fog of war and the day/night tint (godot/tools/area_walk.tscn; engine/build/are_tests reads all 356 demo AREs and toggles every door).
- Images ported (palettes, BAM/BAMC V1, MOS/MOSC V1, TIS, BMP); every BAM/MOS/TIS/BMP in the demo decodes (engine/build/image_tests).

## Roadmap
1. [x] Study GemRB, architecture map
2. [x] Resource layer (KEY/BIF, search path, 2DA, IDS, TLK)
3. [x] Images: palettes, BAM, MOS, TIS, BMP (PLT moves to 5, PNG/PVRZ/V2 formats to 14)
4. [x] Area rendering: WED tilemap, water/lava overlays, tile animation, door tiles, wall polygons (area animations, rain/extended-night tilesets, fog and day/night tint come with ARE in 6)
5. [x] Actors: CRE, CharAnimations, movement, A* pathfinding (PLT paperdolls move to 10 with the inventory GUI; threaded path scheduler, random walk and run-away actions move to 7 with the actions that use them)
6. [x] Area objects: ARE (all of it read), area animations, creatures placed with schedules, wall occlusion, doors, fog of war, day/night and dream tints (containers and regions are loaded and outlined; using them comes with 7 and 9; ambients and rain/weather move to 12; spawns trigger with 7; the extended-night tileset swap and sprite fog move to 14, since the demo has no area to test them on)
7. [ ] GameScript VM: BCS, 426 triggers, 629 actions, objects (in progress: BCS reader, runtime, object matching, text parser, region triggers, threaded path scheduler done; 242 triggers and 140 actions live, the rest listed in engine/src/core/script/deferred/ with the class each waits for)
8. [ ] Dialogs (DLG) and journal
9. [ ] Rules: effects (~500 opcodes), items, spells, projectiles, combat
10. [ ] GUI toolkit + CHU layouts, fonts, text system
11. [ ] Port GUI scripts (menus, chargen, inventory, level-up...) to C++
12. [ ] Audio: ACM/WAV/OGG, ambients, MUS music, reverb
13. [ ] Movies (MVE/BIK), saving/loading (GAM/SAV), world map
14. [ ] Other game types (BG1, IWD, IWD2, PST, EE incl. PVRZ/BAM V2/MOS V2), parity testing
