# The original GemRB, for the comparison (stage 14)

Built in `port-source/build/original` (git-ignored) from a copy of `ENGINE SOURCE/`, so its build script cannot
install its git hook here or rename an id inside Homebrew's SDL library. Nothing in the engine's
own code is changed; `test-hook.patch` redirects that build step and adds a hook to the SDL driver.

- Configure: Ninja, `-DLAYOUT=home -DSDL_BACKEND=SDL2 -DOPENGL_BACKEND=None -DPYTHON_VERSION=3.12
  -DUSE_SDLMIXER=OFF -DUSE_LIBVLC=OFF -DUSE_LTO=OFF -DDISABLE_WERROR=ON`. The build has to run
  outside the sandbox (Apple's nib compiler).
- Start file: `GemRB.cpp` with `plain.m`, linked to `libgemrb_core`; the Mac app itself opens a
  settings window and writes to the user's preferences.
- `GEMRB_STEPS=file` takes steps, one a frame: `wait MS`, `move X Y`, `down X Y BUTTON`,
  `up X Y BUTTON`, `key CODE`, `text T`, `shot FILE.bmp`, `quit`. The window stays hidden;
  `SDL_MAC_BACKGROUND_APP=1` keeps it out of the Dock.
- Also in the patch: `ctl PACK WINDOW CONTROL [BUTTON]` clicks a control, `describe` prints the open
  windows, their controls and the creatures (`describe.inc`, used by both games), and fx_find_traps
  survives a target without an area, which crashes GemRB when such a save is loaded.
- `duo.py NAME steps/FILE.txt --limit SECONDS` (run in `port-source/build/original`) plays the same steps
  in both games; `check TAG` compares picture and description. Results are in `runs/NAME`.
  Our side reads the steps through area_walk's `steps=`.
- Not differences: dice, random portraits and loading tips; half-covered creatures blend smoothly
  here and are dithered in ours, because GemRB dithers only when built with OpenGL.
- It has to draw with the graphics card (metal). SDL's software renderer leaves windows black.
- It uses its own copy of the demo (`port-source/build/original/game`), never the user's.
- More steps: `ctrl LETTER` (GemRB's cheat keys, `ctrl j` moves the party to the pointer),
  `act NAME|partyN [BUTTON]` clicks a creature where it stands (0 only points), `do ACTION` runs a
  game script action as the first party member, such as `do StartStore("RIBALD",Myself)`.
- `steps.py` writes the step files for fights, spells, shops, talking, resting, doors, containers,
  inventory, journal and formations (run in `port-source/build/original`, needs `steps/load.txt`).
- `savediff.py A B` compares two save folders part by part; `follow.py RUN [WORDS]` lists the party,
  chosen creatures and new messages at each `describe`.
- Also not differences: the original's test build is silent, so the white circle that pulses while a
  voice plays is missing there; glows that a wall may cover come out too faint there (without OpenGL
  GemRB blends them twice); a movie keeps the steps running there and holds them in ours; a still
  pointer keeps its picture until the mouse moves, in both; `describe` stops our game for about 0.2 s.
- The patch also guards GUISAVE.py against the demo's chapter number, which breaks its save screen.
- `wheel X Y CLICKS` turns the wheel (up is positive). In the original it goes to what the pointer is
  already over, so put a `move X Y` before it.
- Only one original can run at a time: they share a cache folder, and a second one fails to start.
- Also not differences: the action bar sometimes stays visible behind a book, in both; a spell just
  memorised shows only after reopening the book in the original, because the demo lacks FLASHBR; the
  party window hides every unused slot in ours, GemRB stops at the first.
- Without a window: `tob_both.sh TAG "steps" SECONDS` runs both games at once (SDL's dummy screen, Godot headless) on clones
  of the test games in `port-source/build/tob`; `tob_sc.sh tob|imp|soa` upgrades a save in both, `tob_show.sh NAME` compares.
  Copy the `tob_*.sh` files there without the `tob_` in front. When the Mac is busy, lengthen the waits.
- `close` presses the window's close button, in both games.
- More `tob_` helpers: `prep.py` puts the quick save back with a changed hero (class, item swaps, item counts), `place.py AREA X Y`
  puts the party in another area, `restare.py [CREATURE]` makes AR0607 an outdoor area (whose rests that creature interrupts),
  `wmap2.py [AREA]` puts the demo's areas on the world map (with an ambush in that area; travelling also needs exit cells, color 14,
  in the area's search map), `nd.sh TAG` lists differences between two runs, `last.sh LOG` prints the last screen, `cmpsave.sh TAG`
  and `casecheck.py` compare the saves. If an autosave exists, the quick save is the second entry of the load screen.
- `perf start`, later `perf NAME` (ours only): what the frames in between cost; `tob_perf.sh TAG "steps"` runs ours alone for it.
- `tob_prof.sh TAG` profiles a fight with 16 skeletons; `tob_incl.py TAG.sample` lists the time per function.
- `run/` and the other `tob_*` files (2026-12-25): the scripts and settings that lived only in `port-source/build/original` and
  `port-source/build/tob`, saved before those folders were cleaned up. To compare again, rebuild the original as above and copy
  `run/` to `port-source/build/original` and `tob_NAME` to `port-source/build/tob/NAME`, each with its own copy of the demo.
