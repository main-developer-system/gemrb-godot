# PLAN

## Vision
Remake the GemRB engine 1:1 in Godot, then build an original game on it.

## Status (2026-12-16, interaction in progress)
- GemRB cloned to `gemrb/` (upstream commit 009a634, not tracked here).
- First-pass architecture map: docs/GEMRB_ARCHITECTURE.md.
- BG2 demo extracted from ISO to external/bg2demo-game (install layout; raw unshield output in external/bg2demo). Full-game chitin.key lists 76 BIFs the demo does not ship; expected.
- The core runs on GemRB's own classes, ported whole by name: Interface, GameData, Game, Map, TileMap, Actor and the Scriptable family, the GameScript units, GameControl with the GUI core under it (View, Window, WindowManager, Control, Button, ScrollView, CHUImporter), the ARE/CRE/ITM/SPL/EFF/WED/TIS/WMP importers, WorldMap and AudioSettings. What does not compile yet sits in engine/src/core/deferred/ and engine/src/core/script/deferred/, each with the reason.
- GameScript: 950 of 1,047 trigger, action and object functions live; the other 97 report themselves when reached.
- Viewer (godot/tools/area_walk.tscn) draws GemRB's own Map and drives GemRB's frame each Godot frame: Godot's mouse goes into GemRB's WindowManager through a Godot video driver (GodotVideo), and GameControl picks the cursor and acts on clicks as in GemRB.
- By click, through GemRB's own code: the party walks in formation; doors open (AR0603 door01); containers open (Interface's current container; the item window comes with the GUI stage); info regions set their text (drawn once fonts are ported); travel regions move the party to the next area and the viewer follows (AR0601 to AR0602), with creatures marking their footprint on the search map so the party arrives spread out. `click=X,Y;X,Y` runs scripted clicks for tests.
- GUI scripts in C++ (engine/src/core/guiscripts): the game screen (MessageWindow), dialogs (GUIWORLD, End Dialog works), the action bar (ActionsWindow: standard, group and summon bars, formations, weapons, quick spells and items, modal actions), the portraits (PortraitWindow: health overlay, state icons, flags, selection borders, click and shift-click selection, drag to swap), the options bar (MenuWindow with AI toggle and rest), the clock, tooltips and GemRB's keymap. Clicking a portrait selects that PC and shows its action bar. The inventory window (bg2 GUIINV with the InventoryCommon, PaperDoll and GUICommonWindows top-window code it uses) opens by right-clicking a portrait or by the Inventory key: paper doll from PLT or BAM with equipment overlays, name, class title, AC, HP, gold, encumbrance, every equipment and backpack slot with usability borders and stack counts, the ground pile, and drag and drop between slots, onto the ground and onto another portrait, with GemRB's equip checks. Right-clicking an item opens its info window (description, identify by spell or scroll, drink, learn a scroll, abilities, talking items, familiars); shift-click splits a stack. Stores run as GUISTORE in C++: the StartStore action and bags opened from the item window bring up the store window with its buy/sell, identify, steal, healing, donate, drinks and rooms tabs, prices with charisma, reputation and depreciation, and the item info, amount, rent-confirm and error windows (checked in the viewer with the demo's Adventurer's Mart, Waukeen's Wares temple, Candlekeep inn and a potion case). Spell files now load (SPLImporter). The container window (Container.py) opens on clicking a chest: ground and pack slots with scrolling, taking and dropping items, encumbrance and gold, the container icon and sounds, and closing restores the message and action bars. The color picker (PaperDoll SelectColorForPC) changes the major and minor clothing colors on the paper doll. The spell, equipment and item-ability bars wait for Spellbook and the item calls; they report themselves.
- Tests: engine/build/{resource,image,anim,script,are,wed,cre,path,matching}_tests all pass.
- Known gaps: AR0602's area script starts GemRB's opening cutscene, which blocks clicks there and cannot finish until screen fades and more actions are ported; text and the other GUI windows wait for fonts and the GUI stage; area travel's autosave reports itself until saving is ported; locked doors and containers still wait for TryUnlock's item checks. Saving a store to the cache is not ported; a store stays in memory for the run.

## Roadmap
1. [x] Study GemRB, architecture map
2. [x] Resource layer (KEY/BIF, search path, 2DA, IDS, TLK)
3. [x] Images: palettes, BAM, MOS, TIS, BMP (PLT moves to 5, PNG/PVRZ/V2 formats to 14)
4. [x] Area rendering: WED tilemap, water/lava overlays, tile animation, door tiles, wall polygons (area animations, rain/extended-night tilesets, fog and day/night tint come with ARE in 6)
5. [x] Actors: CRE, CharAnimations, movement, A* pathfinding (PLT paperdolls move to 10 with the inventory GUI; threaded path scheduler, random walk and run-away actions move to 7 with the actions that use them)
6. [x] Area objects: ARE (all of it read), area animations, creatures placed with schedules, wall occlusion, doors, fog of war, day/night and dream tints (containers and regions are loaded and outlined; using them comes with 7 and 9; ambients and rain/weather move to 12; spawns trigger with 7; the extended-night tileset swap and sprite fog move to 14, since the demo has no area to test them on)
7. [ ] GameScript VM and interaction: BCS, 426 triggers, 629 actions, objects; map clicks through GameControl for walking, doors, containers, info text and travel (in progress: 950 of 1,047 script functions live, clicks for all five work in the engine; the rest listed in engine/src/core/script/deferred/ with the class each waits for)
8. [ ] Dialogs (DLG) and journal
9. [ ] Rules: effects (~500 opcodes), items, spells, projectiles, combat
10. [ ] GUI toolkit + CHU layouts, fonts, text system
11. [ ] Port GUI scripts (menus, chargen, inventory, level-up...) to C++
12. [ ] Audio: ACM/WAV/OGG, ambients, MUS music, reverb
13. [ ] Movies (MVE/BIK), saving/loading (GAM/SAV), world map
14. [ ] Other game types (BG1, IWD, IWD2, PST, EE incl. PVRZ/BAM V2/MOS V2), parity testing
