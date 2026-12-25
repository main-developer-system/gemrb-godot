# hd.sh TAG "steps" SECONDS: ours without a window, from the menu, steps separated by ;
G=/Applications/Godot_mono.app/Contents/MacOS/Godot; F=$PWD/runs/$1.txt
{ print -l "wait 9000" "ctl START 0 0" "wait 1500"; print -r -- "$2" | tr ';' '\n'; print -l describe quit; } | grep . > $F
cd ../dev/godot; LIM=$3 zsh ../../original/lim.sh $G --headless --path . --audio-driver Dummy tools/area_walk.tscn -- menu=1 recorder=0 steps=$F > $TMPDIR/$1.log 2>&1
