# PLAN

## Vision
Remake the GemRB engine 1:1 in Godot, then build an original game on it.

## Status (2026-12-12)
- GemRB cloned to `gemrb/` (upstream commit 009a634, not tracked here).
- First-pass architecture map: docs/GEMRB_ARCHITECTURE.md.
- BG2 demo extracted from ISO to external/bg2demo-game (install layout; raw unshield output in external/bg2demo). Full-game chitin.key lists 76 BIFs the demo does not ship; expected.
- Next: per-subsystem deep dives, answers to the open questions in the map.
