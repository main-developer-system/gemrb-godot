# The original GemRB, for the comparison (stage 14)

Built in `engine/build/original` (git-ignored) from a copy of `gemrb/`, so its build script cannot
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
- `duo.py NAME steps/FILE.txt --limit SECONDS` (run in `engine/build/original`) plays the same steps
  in both games; `check TAG` compares picture and description. Results are in `runs/NAME`.
  Our side reads the steps through area_walk's `steps=`.
- Not differences: dice, random portraits and loading tips; half-covered creatures blend smoothly
  here and are dithered in ours, because GemRB dithers only when built with OpenGL.
- It has to draw with the graphics card (metal). SDL's software renderer leaves windows black.
- It uses its own copy of the demo (`engine/build/original/game`), never the user's.
