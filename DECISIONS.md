# DECISIONS

- 2026-12-12: Keep upstream GemRB as an untracked shallow clone in `gemrb/` (gitignored) so it can be updated with git pull; our own repo tracks only docs and the Godot project.
- 2026-12-12: Engine port is licensed GPL-2.0-or-later (user approved).
- 2026-12-12: Language is C++ as a Godot GDExtension (godot-cpp) for the whole engine and the ported GUI logic. Why: the user prioritises speed on weak machines; GDScript is interpreted (roughly 10-50x slower on tight loops) and C# adds a .NET runtime (memory, startup, export size). C++ also lets the port follow GemRB's code structure closely for 1:1 behaviour. Godot nodes are used only for presentation (drawing, input, audio output); GDScript only for editor tools and glue.
- 2026-12-12: Python GUI scripts are ported to C++ (not embedded Python), for the same reason and to avoid shipping an interpreter.
- 2026-12-12: Layout: engine/src/core = plain C++17 engine (no Godot dependency, unit-testable headless); engine/src/godot = GDExtension wrapper classes; godot/ = Godot 4.7 project loading bin/libgemrb.dylib. godot-cpp master @ 7d69bf2 with API 4.7, cloned to thirdparty/ (gitignored).
- 2026-12-12: Resource layer departs from GemRB in two performance-only ways, with identical results: BIFs are mmap'd and kept open (GemRB reopens per lookup), and compressed BIF/BIFC are expanded in memory instead of to the disk cache.
- 2026-12-12: TLK decoding uses GemRB defaults (ISO-8859-1, UTF-8 for EE) with iconv for other encodings. CTlkOverride (custom strings in saves) and game-state tokens are deferred to the game layer via TlkFile::SetTokenResolver.
- 2026-12-12: Paletted images stay 8-bit to the GPU (index texture + 256-entry palette, expanded in a shader) instead of GemRB's CPU blitters. Same output, a quarter of the memory, and palette effects become per-draw shader parameters. RGBA expansion (Image::ToRGBA) is only for tools.
- 2026-12-12: DecodeRLE stops at the end of the source buffer instead of reading past it as GemRB can on truncated data; output is otherwise identical.
- 2026-12-12: Renderer is Godot's Compatibility (OpenGL 3.3 / GLES3) backend: the oldest GPUs we can target, and the engine is pure 2D.
- 2026-12-12: Area tiles render in one draw call: R8 tile atlas + per-tile palette texture + per-cell texture, with TileOverlay::Draw's layering (half-transparent water at alpha 127, secondary tile blended on top, BG1 variant) done in the fragment shader. Animations use GemRB's exact NextFrame algorithm on the CPU, including its frame-rate-dependent remainder drop, shared per (frame count, fps) group.
- 2026-12-12: INI reader ported (gemrb.ini feature flags such as LayeredWaterTiles come from it in the next stages).
