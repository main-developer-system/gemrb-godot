# DECISIONS

Paths in older entries: engine/ is now GemRB-Godot/port-source/, godot/ is GemRB-Godot/godot/, gemrb/ is "GemRB-Godot/ENGINE SOURCE/".

- 2026-12-12: Keep upstream GemRB as an untracked shallow clone in `gemrb/` (gitignored) so it can be updated with git pull; our own repo tracks only docs and the Godot project.
- 2026-12-12: Engine port is licensed GPL-2.0-or-later (user approved).
- 2026-12-12: Language is C++ as a Godot GDExtension (godot-cpp) for the whole engine and the ported GUI logic. Why: the user prioritises speed on weak machines; GDScript is interpreted (roughly 10-50x slower on tight loops) and C# adds a .NET runtime (memory, startup, export size). C++ also lets the port follow GemRB's code structure closely for 1:1 behaviour. Godot nodes are used only for presentation (drawing, input, audio output); GDScript only for editor tools and glue.
- 2026-12-12: Python GUI scripts are ported to C++ (not embedded Python), for the same reason and to avoid shipping an interpreter.
- 2026-12-12: Layout: engine/src/core = plain C++ engine (C++20 since stage 5) (no Godot dependency, unit-testable headless); engine/src/godot = GDExtension wrapper classes; godot/ = Godot 4.7 project loading bin/libgemrb.dylib. godot-cpp master @ 7d69bf2 with API 4.7, cloned to thirdparty/ (gitignored).
- 2026-12-12: Resource layer departs from GemRB in two performance-only ways, with identical results: BIFs are mmap'd and kept open (GemRB reopens per lookup), and compressed BIF/BIFC are expanded in memory instead of to the disk cache.
- 2026-12-12: TLK decoding uses GemRB defaults (ISO-8859-1, UTF-8 for EE) with iconv for other encodings. CTlkOverride (custom strings in saves) and game-state tokens are deferred to the game layer via TlkFile::SetTokenResolver.
- 2026-12-12: Paletted images stay 8-bit to the GPU (index texture + 256-entry palette, expanded in a shader) instead of GemRB's CPU blitters. Same output, a quarter of the memory, and palette effects become per-draw shader parameters. RGBA expansion (Image::ToRGBA) is only for tools.
- 2026-12-12: DecodeRLE stops at the end of the source buffer instead of reading past it as GemRB can on truncated data; output is otherwise identical.
- 2026-12-12: Renderer is Godot's Compatibility (OpenGL 3.3 / GLES3) backend: the oldest GPUs we can target, and the engine is pure 2D.
- 2026-12-12: Area tiles render in one draw call: R8 tile atlas + per-tile palette texture + per-cell texture, with TileOverlay::Draw's layering (half-transparent water at alpha 127, secondary tile blended on top, BG1 variant) done in the fragment shader. Animations use GemRB's exact NextFrame algorithm on the CPU, including its frame-rate-dependent remainder drop, shared per (frame count, fps) group.
- 2026-12-12: INI reader ported (gemrb.ini feature flags such as LayeredWaterTiles come from it in the next stages).
- 2026-12-12: Core moved to C++20 (std::format replaces GemRB's fmt library, so no third-party formatting dependency).
- 2026-12-12: GemRB's error() aborts the program; the port logs it at Fatal level and carries on, so one bad resource cannot kill a session. Callers check results as GemRB's tolerant paths do.
- 2026-12-12: Each actor animation part is its own RenderingServer canvas item with its own ShaderMaterial (8-bit frame + palette texture), shadow first, mirrored with a negative-width rect. Frame textures are shared across actors.
- 2026-12-12: CRE import is split: CreFile fills raw data (stats, names, scripts, raw effects/items/spells) without building game objects; Actor construction from it comes with the rules port (stage 9).
- 2026-12-12: TileProps keeps its packed 32-bit cells but in a shared std::vector instead of a Sprite2D, with the lightmap palette alongside; MakeTileProps is ported from AREImporter into core/AreaProps.
- 2026-12-12: Pathfinding is GemRB's current code (bucket queue A*, grid ray casts, traversability cache) with Actor-typed overloads replaced by circle sizes and a TraversabilityActor interface. Paths were first computed when requested; since 2026-12-14 they go through GemRB's threaded PathFinderScheduler (see below).
- 2026-12-12: Movement keeps GemRB's game tick (15 per second, one step per tick, no catch-up when a frame is late), so creatures move in 15 Hz steps as in GemRB. Smoothing between ticks would be a deliberate departure, to be offered as an option later.
- 2026-12-12: Wall stencils are per object, not GemRB's one screen-sized stencil buffer: each creature and area animation keeps a small RGBA stencil of the walls in front of it (32 px margin), rebuilt only when that set of walls or its region changes. The sprite shader reads it in area coordinates. Same rules and output (dither for creatures, green-channel fade for animations, NoWall off), and no full-screen redraw when the camera moves.
- 2026-12-12: Area animations and creatures share one y-sorted node tree; an animation sorts at Pos.y + height, as GemRB's draw queue does.
- 2026-12-12: BlendBlack animations (GemRB's ONE_MINUS_DST blend) are drawn by a second shader that reads the screen texture, since Godot canvas items cannot choose that blend factor.
- 2026-12-12: Door state lives in core/Door (GemRB Door/DoorTrigger): tiles, wall polygons and impeded search-map cells all switch together, and creatures in the way are pushed aside. The demo's closed doors now really block paths.
- 2026-12-12: Fog of war uses GemRB's geometry fog (the default renderer when the video driver can draw raw geometry): the same per-cell triangle fans and alpha values, built once per change for the whole area as one triangle list and drawn over creatures and animations. Rebuild costs at most about 1.4 ms in AR0602 and happens only on ticks where a fog cell changed. The sprite-based fog (SpriteFogOfWar=1) is not ported yet.
- 2026-12-12: Areas take a ticks_per_second setting (GemRB's 15 by default) so tests can play faster than real time; the game always runs at 15.
- 2026-12-13: The script engine keeps GemRB's tables and declarations whole. engine/tools/gen_script_tables.py copies the trigger/action/object/IDS name tables from GemRB verbatim and writes a logging stub for every GameScript function not ported yet, so trigger.ids and action.ids resolve exactly as in GemRB (synonyms included) from the start and functions are ported in batches by moving them out of the stubs. Rerun the generator after porting a batch.
- 2026-12-13 (replaced 2026-12-14): script string parameters were first kept as one 64-char string. They now overlay StringParam, ieVariable and ResRef in a union exactly as in GemRB; ResRef compares and hashes without case so the overlaid view works.
- 2026-12-13: The game-object layer follows GemRB's classes: Scriptable (core/Scriptable) is the base, Movable sits on it, and a growing Actor sits on Movable. The navigation half formerly called AreaNav is now Map, so script code reads `area->` as in GemRB; it grows into the full Map. The stats and schedule rules ported earlier stay in Movable until the Actor port (stage 9) moves them, with Movable::inParty standing in for Actor::InParty.
- 2026-12-13: GemRB's global `core` (Interface) exists from the start as a small always-present object holding the gemrb.ini features the objects read, the Game clock, and the GameControl/dialog state scripts check (viewport, cutscene, dialog, fades). Game time and ticks moved from the nav layer into it, so tests without a UI run the same code.
- 2026-12-13 (replaced 2026-12-14): Script functions that the runtime called before their batch was ported lived in script/ScriptPending.cpp; object matching and the text parser are now ported and that file is gone. Creatures now load their CRE and area scripts and dialogs and run them every tick, so the warnings show exactly which unported triggers the demo reaches first.
- 2026-12-14: GemRB source files are ported whole, not function by function. engine/tools/port_script_unit.py (GameScript files) and port_core_unit.py (Scriptable classes) run port.py on GemRB's file, then defer_unbuildable.py compiles it and moves only the top-level definitions that do not compile yet into a deferred/<file>.txt beside it, each with the first error it hit. Rerunning after porting a class those definitions need brings them back. The deferred files are the dependency map for stages 8 to 10, and nothing is cut: every GemRB definition is either live or listed.
- 2026-12-14: A GSUtils function that is deferred has its declaration in GSUtils.h commented out ("// deferred:") by the port tool, so a caller of it is deferred too instead of compiling and then failing to link.
- 2026-12-14: Map is a Scriptable (ST_AREA) as in GemRB: the area script runs in its last script slot while the party is in the area, its variables are the MYAREA and ARxxxx scopes, and the path scheduler keys it by global id. As in GemRB, an area without party members runs nothing unless it is a master area (mastarea.2da). Map::Tick is GemRB's Map::UpdateScripts so far (area script, actors, doors, info points); Game::UpdateScripts ticks every loaded map and then syncs the path scheduler.
- 2026-12-14: Paths go through GemRB's PathFinderScheduler on worker threads, with GemRB's default worker count (hardware threads minus one, clamped to 2..8) and "immediate" main-thread mode. Requests expire after 60 game ticks as in GemRB, so tests that run ticks back to back wait for an in-flight request the way real frame time would.
- 2026-12-14: Region triggers (InfoPoint) are ported with Highlightable; Door stays on Scriptable until the interaction stage (8) moves it onto Highlightable with lock picking and trap disarming. Area travel through a travel region reports itself until the world map (stage 11).
- 2026-12-14: Actor keeps BaseStats apart from Modified, as in GemRB. Until the rules (stage 9) stat clamping and the post-change functions (death at 0 HP and the like) are not applied; SetStat reports that once when a value really changes.
- 2026-12-15: GemRB's video driver is GodotVideo (engine/src/godot/GodotVideo): it gives GemRB's WindowManager a screen size and an event manager, and its draw calls do nothing until the GUI stage, since the map itself is drawn by IEArea from GemRB's Map. Godot's mouse events become GemRB events through EventMgr::DispatchEvent, so cursor choice and clicks run GemRB's GameControl code unchanged.
- 2026-12-15: The viewer runs GemRB's frame each Godot frame (WindowManager::DrawWindows), because GameControl picks the cursor while drawing (WillDraw) and a click acts on that cursor. GemRB's window list must not be empty for events to be dispatched (the game window is not in it), so the viewer adds one zero-size window as GemRB's main menu windows would be.
- 2026-12-15: Font::Print and StringSize are hand-written stubs that report themselves (FontUnported.cpp) until the text stage ports Font; AudioBackend is a stand-in holding only the listener position until the audio stage.
- 2026-12-15: Party members join through GemRB's JoinParty script action, not by setting fields, so their EA becomes PC and GemRB keeps them selectable (Actor::UpdateActorState deselects anything else).
- 2026-12-15: The path test picks each walk's goal with a path search at the walker's own size, since GemRB's goals for large creatures must have room for them.
- 2026-12-16: port_script_unit keeps GemRB's own includes of core headers that are ported, so script functions stop being deferred on classes that already exist (107 more went live).
- 2026-12-16: AudioSettings and PlaybackConfig are ported whole; AudioPlayback takes GemRB's config overloads and still plays nothing until the audio stage. GameData.h includes DisplayMessage.h as GemRB's does.
- 2026-12-16: The world map (WMPImporter, WorldMap) loads with the game as in Interface::LoadGame. SaveGameIterator is a stand-in whose CreateSaveGame reports itself, so area travel runs its autosave call; the saving stage replaces it with the whole class.
- 2026-12-16: The viewer follows GemRB's current area: each tick runs Interface::GameLoop's GameControl::ChangeMap for the first selected PC, and when the Game's current area changes the viewer redraws from the new Map, keeping the views of creatures that travelled. PathFinder's creature overloads (BlockSearchMapFor, ClearSearchMapFor) live in PathFinderActors.cpp so PathFinder.cpp still builds without Actor.
- 2026-12-16: GodotVideo is now a real video driver after GemRB's SDL20Video (this replaces the 2026-12-15 entry where its draw calls did nothing). Each GemRB VideoBuffer is a RenderingServer viewport that keeps its pixels between frames; draw calls are recorded per buffer and flushed in SwapBuffers, one canvas item per material run, then the buffers are composited on a CanvasLayer (layer 10) above the Godot-drawn map. Blending, tint, grey and sepia follow GemRB's BlitRGBA shader; clipping is done on the CPU. Sprite textures are rebuilt only when pixels, palette or color key change. The map itself stays drawn by IEArea from GemRB's Map.
- 2026-12-16: GemRB's fonts load through its own BAMFontManager, adapted only to take frames from this port's AnimationFactory. The AnimationFactory keeps one Sprite per frame and decodes its pixels on first lock, as GemRB's BAM sprites do.
- 2026-12-16: std::format has no char16_t, so GemRB's fmt::format(u"...") becomes FormatU16, which formats in UTF-8 (String arguments too) and converts back; non-ASCII text survives. FixedString (ResRef and friends) gained GemRB's string_view conversion and comparisons with C strings.
- 2026-12-16: The windows are released before the GameData that holds the game variables (IEResources' destructor), because GemRB's controls unregister their variable bindings as they are deleted.
- 2026-12-16: GemRB's Python GUI scripts become C++ under engine/src/core/guiscripts, one file per Python module with the same function names (gs::MessageWindow::OnLoad for MessageWindow.OnLoad). The GemRB.* calls they make are ported from GUIScript.cpp into gs::GemRB, the view methods of GUIClasses.py into gs::GUIClasses. Interface::GetGUIScriptEngine returns an engine that finds a function by the module and function names the core passes, as the Python engine does, so the core's calls stay unchanged. A call to a module not ported yet is logged once by name; a C++ exception in a script is logged and the game goes on, as a Python exception does in GemRB.
- 2026-12-16: The viewer runs Interface::HandleEvents and HandleGUIBehaviour each frame before the game update, in Interface::Main's order, and calls Game.EnterGame when the game starts. The zero-size stand-in window is now only made when no Game.py port opened the game screen's windows.
- 2026-12-16: The build type defaults to RelWithDebInfo (optimized, with debug info) so crash stacks from the viewer can be symbolized; the Godot binary cannot be attached to with lldb.
- 2026-12-16: Viewer runs pass --always-on-top: macOS stops drawing a fully covered Godot window, and the screenshot step then times out after 15 s.
- 2026-12-16: The action bar handlers that Python looked up in the module's globals() by name ("Action" + guibtact.2da event + "Pressed") are a name-to-function table in ActionsWindow.cpp. The same table answers keymap.2da's ActionsWindow hotkeys (Dialog, Group_Stop...) through the GUI script engine, so the names stay GemRB's.
- 2026-12-16: GemRB quirks are kept: after an empty selection hides the action buttons, a group selection shows only the formation buttons (GroupControls never makes buttons 0 to 6 visible again), and a fresh Game without a GAM file has all five formation presets set to formation 0. Both are what GemRB does on the same path.
- 2026-12-16: Interface sets MaxPartySize (6, GemRB's default) in the game variables and builds the tooltip from TooltipFont, TooltipBack and the displaymsg tooltip colors, as GemRB's Interface::Init does; the earlier tooltip stand-in had no font and crashed on the first hover.
- 2026-12-16: GodotVideo::CreateSprite fills in the channel shifts and losses from the masks when a PixelFormat comes with masks only (PLTImporter's), as SDL_CreateRGBSurfaceFrom does in GemRB; without it the paper dolls had red and blue swapped.
- 2026-12-16: GUICommonWindows' CreateTopWinLoader returns a C++ function made once per window (GUIINV keeps its Toggle and Open loaders as statics); the script engine passes the pressed button to keymap and options-bar handlers as GemRB's PythonControlCallback does.
- 2026-12-16: The BG2 demo's dialog.tlk marks no string as tagged (no type 4 entries), so the mage class title text "<MAGESCHOOL>" shows unresolved, exactly as GemRB shows it on this data; the full game's TLK resolves it.
- 2026-12-16: The demo party carries no items. The viewer takes action=SLOT:ACTION (for example GiveItemCreate) to give them some for tests, through GemRB.ExecuteString's code; cre_tests prints a creature's filled slots when given its name.
- 2026-12-17: Truecolor window backgrounds (MOS, 24/32-bit BMP) key out pure green as GemRB's MOSImporter and BMPImporter do; the split-stack window's round frame showed a green square without it.
- 2026-12-17: Control and window callbacks set from the C++ GUI scripts catch exceptions and log them, as GemRB prints a Python exception in a callback and goes on. At viewer shutdown the inventory's close and focus handlers run after the Game is gone and log "Actor not found"; this is teardown order only.
- 2026-12-17: Drinking a potion from the item window queues GemRB's UseItem action; the inventory pauses the game, so it takes effect once the window closes, as in GemRB.
- 2026-12-17: GUISTORE is ported one to one, PST, IWD and BG1 branches included. Its item labels show "<ITEMNAME> - <ITEMCOST> GP" on the demo for the same untagged-TLK reason as <MAGESCHOOL>. The inn's room tab opens on the last room (Royal): the room pictures are plain buttons, so each SetVarAssoc writes RentIndex, exactly as in GemRB's script.
- 2026-12-17: SPLImporter's GetSpell and GetExtHeader moved out of the deferred list now that GameData has the casting tables and GetSpecialSpell; the temple's healing tab crashed reading a spell without them.
- 2026-12-17: GUIMA is ported one to one (PST, IWD2 and BG1 branches included), with the GemRB calls it uses (RevealArea, SetMapnote, CreateMovement, GetGameString, WorldMap GetDestinationArea with random encounters, Scrollable_Scroll) and GView.ReplaceSubview for the map controls. The viewer loads the game before it makes the video driver, unlike GemRB, so on first entering the game it rebuilds the world map pictures as driver sprites; without that the world map was black behind the icons.
- 2026-12-17: Clicking AR0603's WaukeenDoor runs the area script's move to AR0700, which the demo does not ship; at the time that crashed on the missing map. Since then the move is refused with an error in the log and the scene carries on (seen 2026-12-23). It is a data gap of the demo.
- 2026-12-17: GemRB's TlkOverride (default.toh/default.tot) is ported with its byte layout but kept in memory: GemRB's copies live in its cache, which it empties at startup, and reach disk only inside save games, which are not ported yet. One deliberate fix: rewriting a custom string with a shorter one now clears the rest of its segment; GemRB leaves the old tail there, so the shorter text read back with the old text's end.
- 2026-12-17: The journal's chapter label and the note dates show <CurrentChapter>, <GAMEDAYS> and the like unresolved on the demo, for the same reason as <ITEMNAME>: the demo TLK marks no string as tagged.

## GUIREC port (2026-12-17)
- GetCombatDetails leaves out DamageOpcodes: only the iwd2 and pst record sheets read it. pst and iwd2 have their own GUIREC.py, so those games get RunPending.
- GameCheck::IsBG2Demo copies bg2/Autodetect.py: the demo is the game whose folder (or data folder) or resources hold BENEVENT.TTF and FEINE22.TTF. It decides NOPORTMD vs NOPORTLG on the record portrait.
- The customize sub-windows that list folders (portraits, voices, scripts, exports) and the export writer wait for GemRB's DirectoryIterator and Interface::WriteCharacter; their buttons report "not ported yet" rather than being hidden.

## Spellbook port (2026-12-17)
- The "Actor not found" errors at exit come from window close handlers running while the viewer tears the game down. GemRB's ~Interface also resets the window manager after the game is gone, so this is kept as in GemRB.
- GUIPR.OpenPriestSpellRemoveWindow is not ported: nothing in GemRB opens it.
- No effect opcodes are registered yet (FXOpcodes is PLAN step 9). Until then "Spell:Learn", "CastSpellOnCondition" and "Sequencer:Store" do not resolve: scrolls show no Write Magic button and the contingency button stays disabled, as GemRB would behave without its opcode plugin.

## Options port (2026-12-17)
- GUIOPT, GUIOPTControls and GUIOPTExtra are one C++ file. Python passed either a strref or a plain string to the help text; a small variant (TextRef) keeps that.
- The INI editor reads gem-<INIConfig> with our IniFile instead of Python's configparser. Inline ';' comments are not stripped, as our IniFile does not; GemRB's own writer never puts comments in that file.
- GemRB.Version is the string of the GemRB tree we port from ("GemRB v0.9.5-git").
- The hidden-options window is taller than the screen. GemRB relies on the window scrolling; our Window does not scroll its own content yet, so the lower rows are cut off for now.
- Load, Save, Quit to start screen and the volume updates go through RunPending until saving, loading, the start screen and the music and ambient managers exist.

## Saving and loading (2026-12-17)
- Our ResRef lowercases, GemRB's keeps case. The writers built file signatures in a ResRef ("GAMEV2.0" came out "gamev2.0", which no reader accepts); port.py now turns `ResRef signature = "` into a FixedString<8>.
- The game starts with Interface::LoadGame(nullptr), GemRB's new-game path (baldur.gam), instead of an empty Game. An empty Game has version GemRB (GAMEV0.0), whose writer emits party entries larger than its reader expects (a GemRB inconsistency that GemRB never hits, since its games always come from a GAM).
- Save previews: GemRB draws the game window alone into its buffer. Godot composes the area and the GUI in one viewport, so GetScreenshot of a window draws one frame with the GUI canvas hidden (RenderingServer::force_draw) and reads that back.
- The custom-string override table (default.toh/.tot) is written to the cache after every change, as GemRB writes those files directly, so CompressSave puts them in saves; LoadGame reopens it from the cache.
- Interface::Main's QuitFlag handling (quit, load, enter game, next script) runs in IEArea::HandleQuitFlags. On a quit or load, every creature view is detached before the game is deleted, since the game owns its party and areas.
- The save-date strings in the demo's TLK (10700 "<HOUR> hours") carry no tag flag, so GemRB shows the tokens unresolved there. (We did too until 2026-12-17; see Text tokens.)
- Known gaps: Map::~Map is not ported (old areas leak on load); the loading screen (LoadScreen.py) and start screen are not ported (RunPending).


## Effects (2026-12-17)
- FXOpcodes is ported whole with the plugin tool; there is no plugin manager, so Interface::Init calls RegisterCoreOpcodes() before the first game loads, as GemRB's plugin loader would.
- The PRO importer is linked in like the EFF importer (MakePluginHolder specialisation), and Interface::IsAvailable now reports PRO, which GetProjectileByIndex checks.
- Sound calls the effects make (IsPlaying, SetPosition, GetLengthMs) are no-ops until the audio stage, so nothing waits on a sound.
- The viewer gained test hooks: effect=SLOT:NAME:P1:P2:TIMING:DURATION applies one effect, watch=SLOT:STAT prints a stat and the effect list, and IE_LOG_LEVEL=4 in the environment shows GemRB's combat log.

## Text tokens and window colors (2026-12-17)
- TLKImporter's built-in, gender.2da and tokentxt.2da tokens live in TlkTokens.cpp, installed into TlkFile as its resolver after Interface::Init. The resolver ends with the engine's token dictionary, as GemRB does.
- Difference from GemRB: none of the 61,393 strings in the BG2 demo's dialog.tlk carries the "has tokens" mark, so bg2's AllStringsTagged = 0 leaves every <TOKEN> raw. A table without a single mark now turns on GemRB's own ALL_STRINGS_TAGGED. A table that marks any string is unaffected.
- The window shader multiplied the texture in twice (Godot 4's fragment COLOR already holds it), which squared the colors of every GemRB window and drew modal ones at the 4th power. Found by comparing screenshots with the MOS art; tests/mos_cmp.gd measures it without a window.
- Test runs that open the game window wait until the user says the Mac is free.

## Spell, equipment and item bars (2026-12-18)
- Spellbook.py's action bar routines live in SpellbookBar.cpp with the engine calls only they make. Python's None for the QSpell variable is an unset variable (UnsetVar); a 0 there would rebind quick spell slot 1 on every cast.
- Difference from GemRB: GUIMG and GUIPR fall back to FLASH when FLASHBR is missing (the BG2 demo has none); without it the book did not refresh after memorizing.
- The viewer fills an incomplete party with the first creatures that load, and one of them (a Tanar'ri) turned hostile and summoned monsters, so resting was rightly refused. party=CRE,CRE sets the exact test party.

## Map drawing (2026-12-18)
- GemRB's Map::DrawMap and GameControl::DrawSelf now run, in place of the viewer's own drawing of creatures and area animations (this replaces the 2026-12-12 entries on per-part canvas items, the y-sorted node tree and per-object stencils for areas; the creature gallery still draws its own). Why: everything the viewer's loop left out (spell animations, projectiles, sparks, piles, circles, reticles, mirror images, blur, text over heads) was already ported and only the loop was missing.
- The map has two layers in GodotVideo (Video::SetMapLayer), below and above the fog. The background tiles and the fog stay IEArea's shaders, so DrawMap leaves out DrawOverlays and DrawFog. The layers are canvas items in the main viewport, not a render target, because spell glows blend with the tiles under them.
- ONE_MINUS_DST (glows) and DST have no Godot blend mode: the shader reads the target, and each such draw has an item of its own with a backbuffer copy of just its rectangle.
- Wall stencils (Video::CreateStencilBuffer) are drawn on the CPU and uploaded, instead of one render target per object at a wall. The screen stencil is remade when the viewport changes size.
- BAM frame textures are kept per palette and dropped after 1800 frames unused.
- Differences from GemRB: with the viewer's fog switched off (F, fog=0) hidden creatures are drawn too; IniSpawn's check in DrawMap waits for IniSpawn (PST).
- Cost on the M2, AR0605, 1280x800: about 1 ms a frame for all of IEArea::_process, 12 to 51 draw calls. Not measured on a weak machine.
- Test actions (action=) go to the front of the creature's queue, so give them last first. shotticks=T1,T2 saves pictures at those ticks.
- Smoke trails draw nearly white in GemRB too: Projectile::AddTrail sets the seven smoke gradients 32 palette entries apart (PALSIZE 32, PST's size) while ScriptedAnimation::SetPalette fills 12, so entries 16 to 27, the ones SPSMPUFF uses, keep the BAM's light grey. A step of 12 gives the dark grey the projectile asks for (gradient 65). The user chose the fix (2026-12-18), so AddTrail steps by 12: a deliberate difference from GemRB.
- Blurred creatures are 37% opaque (GemRB's fixed transparency 160), which looks faint; kept.
- area_walk: outdoor=1 turns weather on in any area, to test action=1:Weather(1) (rain) and Weather(2) (snow); effect= accepts opcode names with a colon.
- 2026-12-18, sound. GemRB's Audio folder, ACMReader, WAVReader and MUSImporter are ported whole. Its OpenAL driver is replaced by AudioMixer (engine/src/core), a software mixer that Godot's audio thread reads through one custom AudioStream (GodotSound). Why: Godot's own 2D players have other distance, cone and filter rules, and GemRB's code drives sources directly; a mixer of ours keeps OpenAL's rules (linear distance, listener 200 above the map, cones, high shelf at 5 kHz, limiter) and can be tested without a speaker.
- The echo is an approximation of OpenAL's reverb with the same parameters (early reflections and four delay lines), not the same algorithm, so it will not sound identical.
- The ambient manager and the music loop run from the main loop, once a frame. GemRB gives each a thread that reads the game's state without a lock. Music keeps three seconds queued (GemRB one), so a stall while loading leaves no hole.
- A source that has finished and gets a new sound plays only the new one. GemRB's OpenAL driver leaves the old ones queued; its SDL driver does what we do.
- A sound that is stopped fades over 4 ms instead of clicking.
- Sound checks: sound_tests (third argument: a folder for WAVs); GEMRB_SOUND_DEBUG=1 logs every sound, ambient and echo with place and volume; area_walk record=PATH,SECONDS saves what is heard. --headless makes no noise; a windowed run does, unless given --audio-driver Dummy.
- Decoded music matches ffmpeg's decoder byte for byte in 97 of 113 files; the other 16 differ only in the last 4 KB (under 0.05 s).
- Cost: 64 sounds at once take 4% of one M2 core, on the audio thread. Not measured on a weak machine.
- The demo lacks some sounds it asks for (ogree10, cha_sm06, aft_m03 and others, and the BC1 battle song); cader09 is an empty file. These stay silent, as in GemRB.
- An actor that left the party while playing (died, or dismissed) belongs to the game; its viewer node no longer deletes it, which crashed the exit.
- 2026-12-19, character creation. GemRB's bg2 CharGen scripts are C++: Start.cpp (menu), CharGenSteps.cpp (each step and CharGenEnd), CharGenLooks.cpp (portrait, colours, voice), LevelUpChoices.cpp (proficiencies, skills, spells, saves, THAC0, lore, hit points), CharGenSupport.cpp (shared helpers). CharGenScripts() maps script names to them.
- Kept as GemRB has it: pages open with their last choice highlighted while Done stays off; mages pick spells of all nine levels (its splwizkn.2da); the fighter/mage/thief spell level looks at the first class only.
- Two deliberate differences: the number in "You have been given ... proficiencies" and the thief's points text is filled in (GemRB leaves it blank), and a class spell that is missing, or that has level 0 (the demo's thief snare SPCL412, which the core learns but reports as failed), no longer stops the last step. In GemRB the script's exception would leave the player stuck there.
- Fixed: LUCommon.CanLevelUp read its argument with the wrong type and always looked for character 0, so the level-up notice never showed; the same table returned a number where the core reads a bool.
- Fixed: avatar paper dolls look race and gender up by row number, as GetValue does, not by row name.
- The demo's scripts have no EquipWeapon action, so the start logs "Invalid scripting action: equipweapon()".
- Testing: area_walk menu=1 starts at the main menu; click=cPACK:WINDOW:CONTROL[:N] waits up to 10 s for that control and clicks it (N times); watch= also prints when a recording ends. Headless runs use a 1280x800 screen.
- Creation screens checked by eye (2026-12-19). Two gaps come from the demo's data, not our code: 32 of its 48 portraits have no medium picture (and there is no NOPORTMD), so the overview's portrait stays black for them; and the greyed Accept button has no picture, so the menu's version text shows through. GemRB covers the second by treating the demo specially, but it recognises the demo by two fonts (BENEVENT, FEINE22) that our extracted copy lacks, so IsBG2Demo is false here, as it would be in GemRB with this copy. Left alone.
- area_walk: pPATH among the click= steps saves a picture (needs a window); menu=1 hides the viewer's text and uses a black background.
- 2026-12-19, level up and dual class. LevelUp.py and LUHLASelection.py are LevelUp.cpp, DualClass.py is DualClass.cpp; the choice pages were already in LevelUpChoices.cpp.
- Deliberate differences from GemRB: going back or cancelling a dual class forgets the new mage spells of all nine levels (GemRB only the first, though its splwizkn.2da lets a new mage pick from all nine) and turns Done off again; a kit without a row in dualclas.2da counts as its class when the class buttons light up; the class list is emptied on each opening; the dual class' name for the high-level abilities comes from the class, not from a row with the same number.
- Kept as GemRB has it: a bounty hunter gets 25 skill points a level, not the 20 in thiefskl.2da, because thiefscl.2da has no column for the kit; a dual class that passes its old level in one jump gets hit points for every new level, not only those past the old one; "wrong multiclass bits (0), using old class!" is logged once when a dual class starts (GemRB's own comment expects it).
- Fixed, a deliberate difference the user approved (2026-12-19): BG2 stores Yoshimo's kit as 0x400B (the base-class flag plus the kitlist row). GemRB tests that bit by bit, so he matched the berserker: as a fighter he got berserk (SPCL321, SPCL322), and as a thief his level-ups gave the plain thief's table. Actor::GetKitIndex and IsKitInactive now read the row (KitIndexFromRow), so he gets his bounty hunter traps. Actor::GetKitName still tests bits, as in GemRB.
- Testing: area_walk runs aSLOT:ACTION among the click= steps. The record button is cGUIW10:0:4, Level Up cGUIREC:2:37, Dual-Class cGUIREC:2:0. Minsc starts a conversation in AR0603, which blocks the buttons.
- 2026-12-19, the record's last windows: voice, AI script and export are in GUIRECCommon.cpp, party reform in PartyReform.cpp.
- Deliberate differences from GemRB: Play in the voice window plays the line it found (GemRB steps once more and can land on a missing one, so it stays silent); the voice "default" uses the numbered BG1 lines only in BG1, since in BG2 it stands for an ordinary set; party reform hides every empty portrait frame, not only the first.
- The demo has voices Female1 to 3 and Male001 to 003 but not BG2's defaults female4 and male005, so "default" is silent with this data, as in GemRB.
- Kept as GemRB has it: party reform closes at once when nobody can be sent away (the player's own characters cannot); export overwrites a file of the same name without asking; Cancel in the customize window does not undo choices already confirmed.
- Not tested: a party that is too large (reform opened by the game), and parties of more than six.
- path_tests now loads dialog.tlk. The walker sometimes speaks when selected, and without strings that crashed the test in three of eight runs; the game itself always loads them first.
- Testing: area_walk stat=SLOT:STAT:VALUE sets a base stat; stat=1:215:2048 makes a character exportable, as a created one is.
- Record, level-up, dual-class and party windows checked by eye (2026-12-19, 1280x800). What looks odd comes from the demo's data, not our code: the party windows' backgrounds are narrower than their 1024-pixel layout, and Done, Remove and Cancel there have no frame because the layout asks for cycle 10 of GUISTMSC, which has 4; the dual-class proficiency page has no title label and the spell page an unused blank button; the record's line ": 12" lacks its name because string 61932 is past the end of the demo's dialog.tlk.
- 2026-12-22, the engine follows GemRB's main loop. Interface::GSUpdate and GameLoop are ported and IEArea runs them, so the global timer works: screen fades and shake, scripted camera moves, party banter, area comments. Before, IEArea had its own shorter update and none of these ran. Tests at a higher tick rate set Interface::updateInterval; the game leaves it at GemRB's 15 updates a second.
- The camera is shared both ways: Godot's camera sets GemRB's viewport, and when the game moves its viewport (script, arrow keys, window edge, dialog, wheel) Godot's camera follows. When both move in one frame, the game's move wins.
- Keyboard and wheel go to the game as SDL's events do in GemRB (IEArea::gemrb_key_event, gemrb_mouse), including the rule that cutscenes block them. The viewer's own keys moved to Alt plus the key, because the game needs the letters; right-drag panning became the game's middle-drag.
- Game::DelMap unloads areas behind the party. IEArea follows the area change right after the game update, asks the new area which creatures it holds instead of touching the old ones, and drops views of creatures that left; otherwise travelling into a third area crashed.
- Changed shops go through the cache into saves, as in GemRB (GameData::SaveStore). It writes an endless stock as amount 1 with flag -1, so more of a saved shop differs from the original than what was bought.
- The hero's death plays its movie (since 2026-12-23), then opens GemRB's game over window. "Invalid scripting action: setcursorstate(0)" and "runtopoint([0.0])" in the log are GemRB's own, since BG2's action.ids has neither.
- The window's close button asks first and quits the second time (GemRB AskAndExit); cheat keys (Ctrl) are on by default, as in GemRB. The close button has not been tried in a real window.
- Testing: click= steps k KEY[:MOD[:PART]], ?SLOT:TRIGGER, ?store:NAME, ?dialog:, ?debug:BITS; they go on while the game is paused, and each prints the loaded areas, the fade and who is busy in a cutscene. The opening scene needs place=3741,2801 (STARTPOS.2DA): elsewhere Imoen cannot reach the hero and the scene never ends.
- 2026-12-22: The script engine starts inside Interface::Init, before the default game loads, as in GemRB. It used to start after, so the companions stored in baldur.gam had no scripts at all (Jaheira never called out). A script asked for too early now logs an error.
- Player AI scripts (.bs) are resource type 0x3F9, the original's number; GemRB's 0x100003EF does not fit our 16-bit types. Without the type, party AI never ran. Party AI starts off in the demo's game; the AI button turns it on.
- MoveBetweenAreasCore, not in GemRB: when the target area does not exist (the demo lacks AR0406), a party member stays, a companion the game stores is moved out of the map, and anyone else is removed. GemRB would crash.
- Not bugs, checked in the data: Sooty Ball (SPIN931) blinds for 10 seconds, so its victim cannot target even an adjacent enemy; bare fists only stun, so a creature immune to that is left at 1 hit point, as in GemRB.
- Testing: @NAME clicks a creature, ?talk, ?who, ?actor, ?fog and ?=NAME:TRIGGER (see the head of area_walk.gd). A click on a missing control ends the run. Godot ignores the alarm signal, so test runs need a real kill timer.
- 2026-12-22, the rest of the opening dungeon needed no change to the game itself, only to the test tools. Not bugs, checked in GemRB's source or the demo's data: a hero blocked by an enemy waits until given a new order (Movable matches GemRB); "Couldn't find '*' (type 0x3ee)" is logged on backstabs because GemRB applies BackstabResRef without checking for "*"; Ilyich never offers the acorn answer because he reads "Acorns" from GLOBAL while the dryads set it in AR0602; Malaaq stands in AR0602's file but its script moves him to AR0601 at the start, where clicking the lamp should make him appear.
- After a fight a companion may start talking, and until that is answered the game refuses to save or open containers. A test has to answer it (?talk).
- Testing: ?go walks the party by a click, ?meet waits for a talk, ?heal once or ?heal:on constantly, @pile clicks the fullest heap on the ground. In fights order attacks again and again; party AI only attacks within weapon range.
- 2026-12-23, deliberate difference from GemRB: a creature hidden by the script action Deactivate stays hidden after saving and loading. GemRB only clears a runtime flag, so after a reload the genie Malaaq walked up without his lamp being clicked. Deactivate now also sets the creature variable GEM_HIDDEN (creature variables are saved), Activate sets it to 0, and loading it hides or shows the creature.
- Not bugs, checked in the data or GemRB's source: a failed disarm sets the trap off; GSLIME holds its victim for two seconds, which deselects them; gifts to a full pack fall on the floor; the alarm in Ellesime's room opens Door08 far away and two clay golems walk in.
- Testing: area_walk end=1 quits after the last click= step (runs take about a minute instead of the whole recording time). Keep tps at 120: 400 changes how long walks take. Portraits are cGUIW10:1:0 to 5; for a mage/thief, cGUIW10:3:3 searches for traps and cGUIW10:3:4 is thieving. ?talk takes one number per choice, not per line. @pile and regions print "detected" for spotted traps.
- 2026-12-23, deliberate difference from GemRB: an invisible creature can see itself. GemRB's Myself object keeps the "not hidden" filter (its own comment says you are always visible to yourself), so See(NearestEnemyOf(Myself)) found nobody and invisible assassins and mephits stood beside the party without attacking.
- 2026-12-23, deliberate difference from GemRB: when the leader cannot get within reach of a door (40 pixels) because friends crowd it, a selected, living companion already within reach opens it. In GemRB the door stays shut. Corrected 2026-12-24: it stepped in whenever a companion stood near the door, even if the leader could walk there. Now the leader tries first, as in GemRB, and a companion takes over only at the point where GemRB drops the order (ToggleDoor).
- Object matching again hides a target protected by Protection:Creature from the creatures it is protected against, as GemRB does; the port had left this out. Nothing in the demo playthrough exercised it.
- The story text screen (TextScreen.py) is ported. One difference: if its table is missing, the game resumes; GemRB's script stops there and leaves the game paused.
- Not bugs, checked in the data: mephits keep coming until their portal is destroyed; Ulvaryl flees as mist when she sees the party; the game will not save near invisible enemies.
- sound_tests has a speed check (64 sounds under a fifth of a core) that fails when nine other suites run beside it. Run it after the others.
- Testing: ?fight:NAMES:TICKS fights whatever matches, ?loot:X,Y empties a container, ?use:X,Y clicks one.
- 2026-12-23, movies: GemRB's MVE player is ported (MVEPlayer, MoviePlayer, the mve decoders, Interface::PlayMovie). As in GemRB a movie takes over the game loop until it ends or a key or click skips it (S toggles subtitles); it runs inside one Godot frame, so presentFrame shows each picture and pollInput fetches the input. All seven demo movies match ffmpeg on every picture (six significant bits a color) and every sound sample ffmpeg gives.
- Movies, deliberate differences from GemRB: silent movies keep their first picture (GemRB takes the second chunk for sound setup and loses it); pictures are timed against a clock instead of waiting the rest of each picture's time, which would leave out the wait for the screen; skipping also stops the sound already queued; sizes of sound blocks are checked.
- movie_tests decodes every movie and checks its picture count and sound length; given a folder as third argument it also writes the pictures and sound there, to compare with ffmpeg.
- Building without touching the playable copy: cmake -B build -DGEMRB_GODOT_BIN=<folder>. engine/build/dev is a full separate copy (project, game data, saves) for test runs; the setting stays in the build folder until changed back to godot/bin.
- Testing: area_walk ?later:MS:KEY presses a real key later, also while a movie plays.
- 2026-12-23, full screen: the game's screen stays 1280x800 and Godot scales the finished picture to the window (project stretch mode "viewport", aspect "keep"), as GemRB does with SDL's logical size; other shapes get black bars. The Full Screen option (and its key) now changes the window, and the saved setting is used when the main menu starts. Before, the option was only remembered and a larger window left the picture small in its corner (found by the user). The enlarged picture is smoothed (linear), like SDL with GemRB's default ScaleQuality = best. Godot's own copy to the window is always nearest, so ScaledPicture (IEArea.cpp) takes the main viewport off the window and shows its texture through a second viewport of the window's size, fitted before every frame because this stretch mode sends no signal for a new size. Seen in a real window in full screen (2940x1846) the same day; area_walk's pPATH step now saves what the window shows.
- 2026-12-23, scope (the user): the goal is the engine, not the demo. Where GemRB would look the same with the demo's files, a flaw is left alone; differences from GemRB are fixed.
- 2026-12-23, game speed: GemRB's Time.ticksPerSec (half of "Maximum Frame Rate", 15) was never set and stayed 0, so in a game started without tps= the fades never moved, the area scripts waited for them, Wait() lasted no time and overhead text vanished at once. The user's new game got stuck before the opening scene. All test runs had set tps=, which hid it. Now set in ReadGameTimeTable; are_tests checks it. Testing rule: anything a player does is also run once without tps= (area_walk pace=N hurries only the clicks).
- 2026-12-23, scope (the user agreed): stage 14 is the final comparison with GemRB. Support for the other games (BG1, IWD, IWD2, PST, Enhanced Editions) is parked; the port is 1:1 for BG2, not for everything GemRB runs. It can come back if the user's own game needs something from them.
- 2026-12-23, black screen after a fade (found by the user): GemRB paints the map over the whole game window buffer every frame; here the map has its own layers and the buffer keeps its pixels, so a fade's black stayed on top for good. SetMapLayer now clears the buffer before the map is drawn (this also covers on-screen text and a disabled window's shade). Tests without a window print "covered N%" with every step: how much full-size rectangles hide the map. It must be 0% when no fade runs.
- 2026-12-23, review of the startup and main loop against GemRB's Interface.cpp: besides the game speed, the saved brightness, contrast and tooltip delay were only applied when changed in the options; now also at start. Values GemRB sets that we lack otherwise belong to parked games or to loading GemRB does in another way here.
- 2026-12-23, stage 14 started early (the user asked for a wide comparison): the original GemRB and ours play the same steps side by side (engine/tools/original). Found and fixed on the game screen: the game window was not registered under the name GAMEWIN, so open windows neither dimmed nor switched off the game; creatures without a portrait showed a placeholder; showing an area always unpaused the game quietly (now only when an area is opened directly by the viewer); the version label; edge scrolling assumed a 60 Hz screen.
- 2026-12-23, deliberate difference from GemRB: fx_find_traps does nothing when its target has no area. GemRB crashes on loading a save made while a thief was searching for traps.
- 2026-12-23, comparison, second round: the save list lost the chapter name when a save has chapter 0; Python's index -1 takes the last name, so ours does too. Everything else played side by side matched (see PLAN.md, stage 14). Web's glow stays as GemRB's formula and shader have it; the original's test build without OpenGL blends it twice.
- 2026-12-23, for the performance stage: in a fight at 144 Hz a frame costs about 3 ms to draw and under 3 ms of game code, but some frames took 12 to 30 ms while the Mac was busy with other work. Measure again on a quiet machine; texture memory grew from 154 to 171 MB during the fight.
- 2026-12-24, comparison, third round. On travel our game spent 1.7 to 2.5 seconds building the new area's textures; the global timer counted that as passed time, so a scripted camera move or fade was over at once (the camera jumped to the corner where GemRB glides). Two fixes: each tile's palette is set in one step (Palette hashes all 256 colors on every change, so setting them one by one hashed 256 times), which brings the wait to about 0.14 s on a busy Mac; and GlobalTimer::RestartFrom, not in GemRB, leaves that time out of the timer.
- The mouse wheel over the map scrolls it by the mouse scroll speed for each click while "Zoom Lock" is 1, the same number of pixels in both games.
- The demo's party window has no Remove button (GUIW10 window 24 stops at control 10), so removing a member there cannot be compared with this data; joining and leaving by script match.

## Bug recorder (2026-12-24)

- Alt+B (Option+B) writes the last 30 seconds to `bugs/bug_DATE_TIME/` in the workspace (git-ignored; the newest 20 are kept, older ones are deleted, only folders with that exact name form). GemRB has nothing like it; it belongs to the viewer and does not change the game. It runs whenever a person plays and is off in scripted runs unless `recorder=1`; `recorder=0` turns it off.
- A report holds `log.txt` (read this first), `sound.wav`, `frames/` (640 pixels wide, about 15 a second, JPEG), `screen.png` (the moment of the key, full size), `frame_times.csv` and `state.txt` (every window, control and creature). All times are seconds before the key, so the files line up.
- The sound is copied from our own mixer after mixing. No microphone or system sound is ever opened.
- Every sound is logged where the mixer starts, ends or cuts it, with volume, place, listener, and the engine functions that led to it (the call stack is stored as addresses and turned into names only when a report is written).
- Pictures are read back two frames after they are drawn, so the game need not wait for the graphics card; JPEG and file writing happen on the recorder's own thread. A thread that falls behind loses pictures, not memory.
- Rule for using reports: the log first, then at most two sheets of pictures for a bug unless the user agrees to more. Automatic scanning is not built; it waits until reports have proved useful.
- Clock change made during the play test, verified beside the original (13.9 and 13.9 ticks a second, 12.3 and 12.2 in the opening scene): updates keep a fixed schedule instead of drifting by up to a frame each, and the global timer reads the schedule's time.
- Measured in a window on the user's Mac (2026-12-24, 30 s of menu, travel and a fight): 0.12 ms a frame on average on the game's thread, over 3 ms in 2 of 3167 frames, 7 ms once; a report is about 21 MB. Not compared with a run without the recorder.

## Play test from a new game (2026-12-24)

- Area map: GemRB draws the unexplored part as up to about 170000 separate black points. Our video driver now joins neighbouring points into rectangles, covering the same pixels. A frame with the map open went from about 60 ms to about 9 ms, and the picture differs from GemRB's only in the turning clock.
- Esc on the death window closes it and leaves a dark screen with no Load or Quit button. The original GemRB does the same, so it stays as it is until the user decides otherwise.
- Esc during a talk: a deliberate difference from GemRB. There, Esc closes the disabled map window; the map goes black, and the next mouse move after the talk stops the program on an assertion. In ours the map stayed visible but took no more clicks. Now Esc never closes the map window (`WindowManager::DispatchEvent`). Checked by pressing Esc in two talks and walking away afterwards. Not yet checked again on the death window, which uses the same path.
- Esc during a talk, second path: in some talks (Imoen's after resting, for one) the map window stays enabled and only the map ignores events. Esc then reached `Window::OnKeyPress`, which closed the window in the same way; the original's map goes black there too. The game window is now excepted in both places. Checked with three Esc presses in that talk, then ending it and walking away.
- Animations during a talk: GemRB stops game animations whenever scripts stop, so also during most talks. Ours read a separate flag that nothing in the game set, so spell effects played on. `Animation::IsFreezed` now also asks the engine. Checked beside GemRB, paused and in a talk: the picture stands still in both, apart from the ring that pulses under the speaker.
- Camera after loading or changing area: our viewer centred it itself, over the position the engine had set. It now only follows the engine. After loading a save both views are at the same position. After a scripted move into another area (AR0601) the hero stands at the same place on the screen in both.
- Test step `state` (ours only) prints what decides whether the map takes clicks: map, dialogue and window flags, and the focus.
- Mirrored creatures: many monsters have pictures for one side only, and GemRB flips them for the other. Ours moved the picture but did not flip it, so the genie Aataqah faced the wrong way beside his ring. Three causes: the sprite type of BAM frames had its own copy of the flip flag, hiding the one the drawing reads; `BlitGameSprite` did not apply a sprite's own flip and blend flags as SDLVideo.cpp does; and our drawing moved a flipped picture by its width, though Godot flips it in place. Checked beside GemRB on the genie, zoomed in. Party members have separate pictures for each side, so they were never affected.
- Second run from a new game, by hand, accepting Jaheira: both talks, the cage key, handing items over by portrait, equipping and freeing her match GemRB. Minsc's break-out is avoided in the original, because it crashes on an area the demo lacks.
- Script commands were used to reach rooms sooner, to remove the duergar and to hand over the exit key. Those parts were therefore not played by hand.

## 2026-12-25: play test, second level (AR0602, AR0601, AR0603) to the exit

- Result: talks, traps, chests, keys, portals, wand pedestals, potions, resting and healing, rewards and arrival places match the original GemRB. No new bug found.
- Seen in play: the assassin leader's two hidden helpers attack in ours and stand idle in GemRB. Same code, only `Myself` differs: this is the deliberate difference of 2026-12-23 (an invisible creature can see itself). It makes fights with hidden enemies harder in ours than in GemRB.
- Script commands were used where a fight was lost to the dice or the party was worn out: the AR0601 mephits, two golems, the four mephit portals and their mephits, the clone and her assassin, the mephit ambush in the corridor, two duergar and two wand traps in the wand hall, and the assassin leader with his helpers for the walk on. The leader's fight was also fought by hand in both.
- Not compared: the genie's flask trade (declined), and anything after the exit.
- The original GemRB crashes at the exit, because the area's tile map is missing from the demo; ours stays in the old area and shows the story text. It also crashes after Esc outside a talk (fixed in ours on purpose).
- Neither game saves while enemies are near, hidden ones included.
- The shared test description now prints each creature's allegiance, target, last heard and id.

## 2026-12-25: doors no longer trap people (deliberate difference from GemRB)

- Decided by the user ("what you recommend"): fix the doors, and keep hidden enemies attacking (the difference of 2026-12-23).
- Cause: `Door::SetDoorOpen` moves people aside (`JumpActors`) before `UpdateDoor` blocks the door's new cells. The spot under their feet still counts as free, so nobody moves, and then the door covers them. No path starts from a covered spot until the door moves again.
- Fix: `Door::StepAside`, after `UpdateDoor`: whoever no longer fits steps to the nearest spot where they do. The search spreads from their feet over open ground, so it never crosses a wall or a closed door. Only for doors used by hand (`playsound`); script doors stay as in GemRB.
- Test (`are_tests`): at the demo's 29 doors, from every nearby standing place a guard could have walked to (1112 places), trapped at 80 before the fix and at 0 after; farthest step 40 pixels; nobody put on the other side of a closed door.
- Not trapped, and left alone: someone shut in a prison cell by somebody else. Their door is opened from outside.

## Throne of Bhaal upgrade, Movies menu and the check of stages 7 to 10 (2026-12-25)
- The demo has no Throne of Bhaal files. `engine/tools/original/tob_standins.py` writes small stand-ins (copies of demo
  files under the missing names, and short tables) into clones of the test games, so the original and ours can both run the
  upgrade. The upgraded saves are compared with `upgdiff.py`: identical for a Throne of Bhaal save, one with an imported
  hero, and a Shadows of Amn save that gains a new area. This proves the code, not the real game's data.
- Deliberate difference: if the starting equipment table names an item that does not exist, GemRB's GetItem raises an error
  and the rest of the upgrade is lost, although its script plainly means to skip that item. Ours skips it.
- Kept as in GemRB: learning the improved Bhaal powers stops at the first one ("Severe spellbook problems"), because the
  script asks for level 3 where the spell sits on another level. Both games end with the same powers (stand-in spells).
- AddNewArea reads each link's encounter areas from the row of the area, not of the link. That is GemRB's slip; kept.
- Found by comparing names by machine and fixed: items dropped onto a bag in the inventory were not put inside, and the
  QuitGame and DemoEnd script actions led nowhere.
- The demo's splashsc table ends in blank rows, so the end pictures need about 30 clicks, in both games. Left alone.
- GemRB's console (Ctrl+Space) runs Python. There is no Python here, so it has no counterpart; the user decides.

## BIK movies (2026-12-25)
- GemRB's BIK decoder (old FFmpeg code, GPL 2 or later) is ported in `engine/src/core/bik`. No outside library.
- As in GemRB, a BIK movie is found under the name of an MVE movie and known by its first bytes.
- Deliberate differences, all faults in GemRB's decoder: mono sound got 0 channels (no sound, or a crash); a movie without
  sound had the first four bytes of each picture read as the size of its sound; pictures whose size is no multiple of 16
  were written past the end of their memory.
- Colors: BT.601 up to a height of 576, BT.709 above, video range. This is what SDL's automatic mode does as far as I know;
  it was compared with ffmpeg, not with the original's screen. ffmpeg wraps very bright values to 0, ours stops at 255.
- ffmpeg was already on the Mac and is only used by the test, never by the game.

## Last comparisons, without a window (2026-12-25)
- Compared through screen descriptions and saves, with stand-ins in the test copies: movie subtitles, dual class (fighter to
  mage, mage to thief), a sling until its bullets run out, travel by clicking the world map (with and without an ambush),
  resting outdoors (quiet and interrupted), screen shake, the close button (in the game and on the start menu). All match.
- Not a difference: when a talk starts, GemRB grows the text window one frame later. In an area smaller than the screen the
  view ends up lower or not, depending on whether a game tick falls into that frame (seen: 69 pixels after a rest).
- Not a difference: a screen shake lasts a little longer at a low frame rate, because GemRB drops the rest of a late tick.
- Dual class to thief stops in the original with the demo's own snare ability (SPCL412 has level 0). Ours goes on.
- Subtitles are written to the log as they change, so that they can be compared without a window.

## Speed targets (2026-12-25)
- Weakest computer, agreed by the user: a laptop from about 2015 with 8 GB and built-in graphics. Taken as an Intel i5-5200U:
  about 845 in Geekbench 6 on one core, this Mac's M2 about 2596 (cpu-monkey.com), so times here count three times there.
  This is an estimate; nothing has run on such a laptop.
- Measured on the M2 with Godot headless at 60 frames a second (`tob_perf.sh`): game code only, no drawing.

| What | Measured here | Estimated there | Proposed target there |
| --- | --- | --- | --- |
| Frame in ordinary play (95% under) | 3.1 ms | 9 ms | 10 ms of game code, 16.7 ms with drawing |
| Frame in a fight with 16 enemies (95% under) | about 4 ms (5.3 to 5.6 before the changes below; 7 to 8 in the first seconds, when they all set off) | 12 ms | 10 ms: just missed |
| Longest hitch while playing (inventory or map opening) | 22 to 28 ms | 67 to 85 ms | 100 ms |
| Changing areas, longest frame | 77 to 127 ms | 0.2 to 0.4 s | 1 s |
| Quick save | 105 ms | 0.3 s | 0.5 s |
| Loading a game, longest frame | 414 ms | 1.2 s | 3 s |
| Memory, peak, without the graphics memory | 375 to 480 MB | same | 1 GB |
| Storage, engine library without Godot and game data | 8 MB | same | 50 MB |

- Not measured: drawing on built-in graphics, heat, start-up time, areas after the first dungeon.
- Movies hold the game's frames while they play, so a frame of 23.6 s in these logs is the death movie, not a hang.

## Faster fights (2026-12-25)
- Same fight, 16 skeletons, 60 frames a second, no drawing, on the M2: average frame 3.2 to 3.5 ms before, 1.9 to 2.2 after;
  peak memory 661 MB before, 276 MB after.
- Creature pictures are shared between creatures whose colors are equal (by the palette's hash, which GemRB also compares
  by). Before, each creature uploaded its own copy. Pictures of colors that just pulsed by are dropped after 60 frames.
- A selection circle's shape is worked out once per size; brightness and contrast go to the graphics server only when they
  change; setting a palette color to what it already is does not hash the palette again.
- Checked by comparing with the old way at every draw of a fight: 50000 creature pictures and 10000 circles, none wrong.
  Seen on the screen since: creatures, bodies and circles look right. What is left is spread over many small parts, so the next step is measuring the drawing.

## On the screen (2026-12-25)
- The fight with 16 skeletons in a window: 95% of frames under 1.6 to 2.4 ms of game code, so 5 to 7 ms on the 2015 laptop, inside
  the 10 ms target. The same fight without a window took about 4 ms; the likely reason, not checked, is that macOS gives a
  background program slower cores. The window numbers count.
- Without a frame limit the fight ran at about 145 frames a second, probably the display's own limit, so a whole frame with drawing takes
  at most 7 ms on the M2. Up to 462 draw calls, 98 MB of video memory. The graphics time itself reads 0 in this mode on the
  Mac, so how built-in graphics from 2015 cope is not known; that needs such a computer.
- Subtitled BIK movies, filmed by the bug recorder: text at the same place, size and color as in the original's pictures;
  each picture compared matches one frame decoded by ffmpeg, ours as closely as the original's, and in order.
  The recorder films movies too.

## Screen size (2026-12-25)
- godot/GemRB.cfg holds Width and Height as in GemRB's own configuration file (before, 1280x800 was fixed in the project);
  size=WxH after "--" overrides it for tests. The window opens at that size in points, as SDL's does.
- Compared with GemRB on nine screens (start, game, inventory, record, map, journal, mage book, options, store) without a window:
  all windows and controls, 208 lines, have the same position and size at 1280x800, 1024x768, 800x600 and 640x480.
- The gaps the user reported are GemRB's: this demo has whole interface artwork only up to 800x600. At 1024x768 and
  above the side bars stop short, the bottom bar is narrower than the screen and the windows stay 512x480. The user
  chose 800x600, enlarged to the screen, as the default (2026-12-25): complete artwork and a larger interface, for less
  map at once and black strips left and right on a wide screen. A new widescreen interface is left for the user's own game.
- Seen on the screen at 800x600 on the 2940x1846 full screen: both games' windows are 800x632 points with the title bar.
  Resized wide and tall, full screen and back, ours keeps its shape, enlarged and smooth, with bars only where the window's shape differs
  (240 of 2940 pixels on each side in full screen). Resizing was done by a test step, not by dragging.
- A first start menu with empty buttons, one over the title, showed only in the test copies: a stand-in worldm25.wmp left there made
  GemRB offer Throne of Bhaal, whose texts and pictures the demo lacks. Removed. The real demo starts with the main menu, same in both games.
- area_walk steps for this: winshot FILE (the whole window), winsize W H (pixels), full on|off.

## Release packages (2026-12-26)
- The first start asks for the game's folder (tools/choose_game.gd) and remembers it in user://settings.cfg. In the workspace the demo in
  external/ is still used without asking. A folder counts as BG2 if it has dialog.tlk and chitin.key names four files that GemRB's
  bg2/Autodetect.py looks for.
- The cache is now in Godot's user folder: an app has no working folder of its own.
- Godot 4.7.2 crashes while quitting after `--import` when it has just found a new extension; removing the extension stops it. Opening the
  editor without a window for 200 frames does the same work and quit cleanly each time tried, so the start file and the release script use that.
- The engine is compiled for macOS 13.3 and later (std::format needs it). v0.1.0 was compiled for macOS 26 only; v0.1.1 replaces it.
- The app holds only the Apple-chip half of Godot's template, because our engine has no Intel version.
