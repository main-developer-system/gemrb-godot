#!/bin/zsh
# Double-click to start the engine with the game data in ../external/bg2demo-game.
# Godot itself is not in this folder: the engine is an extension that Godot loads.
here=${0:A:h}
godot=/Applications/Godot_mono.app/Contents/MacOS/Godot
[[ -x $godot ]] || godot=/Applications/Godot.app/Contents/MacOS/Godot
[[ -x $godot ]] || { echo "Godot 4.7 is not in the Applications folder."; exit 1 }
[[ -f "$here/godot/bin/libgemrb.dylib" ]] || { echo "The engine is not built yet: see README.md."; exit 1 }
# a fresh download: Godot has to find the extension once
[[ -f "$here/godot/.godot/extension_list.cfg" ]] || $godot --headless --editor --path "$here/godot" --quit-after 200
exec $godot --path "$here/godot" tools/area_walk.tscn -- menu=1 "$@"
