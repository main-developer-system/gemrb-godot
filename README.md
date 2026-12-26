# GemRB Godot

A port of the [GemRB](https://gemrb.org) engine to [Godot](https://godotengine.org) 4.7.

GemRB is an open source remake of BioWare's Infinity Engine, the engine of *Baldur's Gate II* and its relatives.
This project rebuilds GemRB 1:1 as a Godot extension in C++: the same rules, scripts, file formats and screens, with Godot
doing the drawing, sound and input. GemRB's Python interface scripts were ported to C++ too, so Python is not needed.

This is not an official GemRB project. It contains **no game content**: you need the data files of a game you own.

## Status

The *Baldur's Gate II* part is ported. The free BG2 demo plays from a new game to its end, and was compared with the original
GemRB step by step: positions, texts, dice rules, saved games and pictures.

| Area | State |
|---|---|
| Resources (KEY, BIF, 2DA, IDS, TLK, SAV) | done |
| Areas, water, doors, fog of war, day and night, weather | done |
| Creatures, animation, pathfinding | done |
| Game scripts | all 426 triggers, 629 actions and 139 object functions |
| Spells, items, effects, combat | all of GemRB's effect opcodes |
| Dialogs, journal, stores, resting, world map | done |
| Menus, character creation, inventory, records, spell books, level up | done for BG2 |
| Sound: WAV, ACM, MUS music, ambients, reverb | done, checked by measurement |
| Movies: MVE and BIK, with subtitles | done; BIK tested with generated movies only |
| Saving and loading, in GemRB's format | done |

### Known limits

- Tested only with the BG2 demo. Everything after the first dungeon is untested, because the demo ends there.
- Throne of Bhaal was tested only with stand-in files.
- Not included: OGG sound and GemRB's Python console.
- Not supported: Baldur's Gate I, Icewind Dale I and II, Planescape: Torment and the Enhanced Editions. Much of their code is
  ported, but their screens are not.
- Built and run only on macOS with Apple silicon. Other systems need entries in `gemrb.gdextension` and have not been tried.

## Download

The [Releases page](https://github.com/main-developer-system/gemrb-godot/releases) has two packages for Macs with Apple chips and macOS 13.3 or later:

- **mac-app**: the finished app, for playing. No Godot and no compiling needed. On the first start it asks for the folder of your
  *Baldur's Gate II* or its demo: the one with the file `chitin.key`.
- **project**: this repository with the engine already compiled, for Godot 4.7. Open `GemRB-Godot/godot` in Godot and press Play.

No game files are included, neither the game's nor the demo's. The packages are not signed with an Apple developer
account, so macOS refuses the first start. Open *System Settings, Privacy & Security* and choose *Open Anyway*. For the
project package, this command in its folder does the same:

```bash
xattr -dr com.apple.quarantine .
```

To choose another game folder later, delete `settings.cfg` in
`~/Library/Application Support/Godot/app_userdata/GemRB Godot/`. A `GemRB.cfg` put there sets the app's screen size.

## Folders

| Path | Content |
|---|---|
| `GemRB-Godot/Start Engine.command` | starts the engine with a double-click (macOS) |
| `GemRB-Godot/godot/` | the Godot project; the built engine goes to `bin/` |
| `GemRB-Godot/port-source/` | the C++ code of this port, its tests and tools |
| `GemRB-Godot/ENGINE SOURCE/` | the original GemRB, unchanged (submodule); some of its data files are read while running |
| `GemRB-Godot/thirdparty/godot-cpp/` | Godot's C++ library (submodule) |
| `external/bg2demo-game/` | your game data; not in this repository |
| `docs/`, `PLAN.md`, `DECISIONS.md` | documentation, see below |

## Build it yourself

You need Godot 4.7, CMake 3.20 or newer and a C++20 compiler (Xcode's command line tools on a Mac).

1. Download the repository with its submodules:

   ```bash
   git clone --recurse-submodules https://github.com/main-developer-system/gemrb-godot.git
   ```

2. Build the engine:

   ```bash
   cd gemrb-godot/GemRB-Godot/port-source
   cmake -S . -B build
   cmake --build build -j6
   ```

   This writes `GemRB-Godot/godot/bin/libgemrb.dylib`.

3. Put the installed game (the folder with `chitin.key`, `dialog.tlk` and `data/`) at `external/bg2demo-game`, or make a
   link of that name to it; otherwise the first start asks for the folder. Saved games and `gem-baldur.ini` are written to that folder.

4. Start it with `Start Engine.command`. Or, from `GemRB-Godot/`, let Godot find the extension once, then start:

   ```bash
   /Applications/Godot_mono.app/Contents/MacOS/Godot --headless --editor --path godot --quit-after 200
   /Applications/Godot_mono.app/Contents/MacOS/Godot --path godot tools/area_walk.tscn -- menu=1
   ```

   The start file looks for `Godot_mono.app` or `Godot.app` in the Applications folder.

## Settings

- **Screen size:** `Width` and `Height` in `GemRB-Godot/godot/GemRB.cfg`, as in GemRB. The picture is enlarged to fit the window.
  The default is 800x600, the largest size the BG2 demo has complete interface artwork for.
- **Everything else** is in the game's own options screen.
- **Keys** come from the game's `Keymap.ini`.
- **Alt+B** (Option+B on a Mac) saves a bug report of the last 30 seconds, with pictures, sound and a log, to `bugs/`. It
  stays on your computer.

## Tests

From `GemRB-Godot/port-source`, after building, each test program takes the game folder and GemRB's own folder:

```bash
for t in resource image anim script are wed cre matching movie path sound; do
  ./build/${t}_tests ../../external/bg2demo-game "../ENGINE SOURCE/gemrb" > /dev/null && echo "$t ok" || echo "$t FAILED"
done
```

`godot/tests/choose_game_test.gd` checks the question for the game folder; `tools/make_release.sh VERSION` builds the two packages.
`tools/bik_check.sh` makes small BIK movies and compares the decoder with ffmpeg. How the port was compared with the running
original is described in [tools/original/README.md](GemRB-Godot/port-source/tools/original/README.md); those scripts contain
folder names of the development computer and need adjusting.

## How it works

- `port-source/src/core` holds GemRB's classes under their own names (`Interface`, `Game`, `Map`, `Actor`, `GameControl`, ...)
  and does not depend on Godot. `script/` has the script functions, `guiscripts/` the former Python screens, `bik/` the BIK decoder.
- `port-source/src/godot` connects them to Godot: video, sound, input and the node `IEArea`, which runs one GemRB frame in each
  Godot frame.
- `godot/tools/area_walk.gd` starts the game and holds the test commands.

## Documentation

- [docs/GEMRB_ARCHITECTURE.md](docs/GEMRB_ARCHITECTURE.md): how the original GemRB is built
- [DECISIONS.md](DECISIONS.md): design decisions, differences from GemRB with their reasons, and measurements
- [PLAN.md](PLAN.md): roadmap and detailed status

## License and credits

GPL-2.0-or-later, like GemRB: see [LICENSE](LICENSE). Most of this code is derived from GemRB, © the
[GemRB contributors](https://github.com/gemrb/gemrb/blob/master/AUTHORS). The BIK decoder comes from GemRB's version of FFmpeg's.
godot-cpp is under the MIT license. The copyright notes in the source files say who wrote what.

*Baldur's Gate* and the *Infinity Engine* belong to their owners, who have nothing to do with this project.
