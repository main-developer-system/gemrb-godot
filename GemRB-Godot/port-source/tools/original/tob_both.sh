# both.sh TAG "steps" SECONDS: the clones with the stand-ins, windowless, both games; TAG.orig.log and TAG.ours.log
cd /Users/main/Custom/AI-Projects/GemRB/GemRB-Godot/port-source/build/tob
{ print -l "wait 14000"; print -r -- "$2" | tr ';' '\n' | sed 's|^ *||'; print -l describe quit; } | grep . > $1.txt
( LIM=$3 GEMRB_STEPS=$PWD/$1.txt SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy zsh ../original/lim.sh ../original/b/gemrb/gemrb.app/Contents/MacOS/gemrb-plain -c $PWD/run.cfg > $1.orig.log 2>&1 ) &
( cd dev/godot; LIM=$3 zsh ../../../original/lim.sh /Applications/Godot_mono.app/Contents/MacOS/Godot --headless --path . --audio-driver Dummy tools/area_walk.tscn -- menu=1 recorder=0 steps=../../$1.txt > ../../$1.ours.log 2>&1 ) &
wait
