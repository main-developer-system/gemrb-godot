# DECISIONS

- 2026-12-12: Keep upstream GemRB as an untracked shallow clone in `gemrb/` (gitignored) so it can be updated with git pull; our own repo tracks only docs and the Godot project.
- 2026-12-12: Engine port is licensed GPL-2.0-or-later (user approved).
- 2026-12-12: Language is C++ as a Godot GDExtension (godot-cpp) for the whole engine and the ported GUI logic. Why: the user prioritises speed on weak machines; GDScript is interpreted (roughly 10-50x slower on tight loops) and C# adds a .NET runtime (memory, startup, export size). C++ also lets the port follow GemRB's code structure closely for 1:1 behaviour. Godot nodes are used only for presentation (drawing, input, audio output); GDScript only for editor tools and glue.
- 2026-12-12: Python GUI scripts are ported to C++ (not embedded Python), for the same reason and to avoid shipping an interpreter.
