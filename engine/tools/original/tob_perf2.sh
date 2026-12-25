# perf.sh TAG "steps": ours alone, headless, held at 60 frames a second, with the memory it took
{ print -l "wait 9000"; print -r -- "$2" | tr ';' '\n'; print quit; } | grep . > $1.txt
( cd dev/godot; LIM=80 zsh ../../../original/lim.sh /usr/bin/time -l /Applications/Godot_mono.app/Contents/MacOS/Godot --headless --max-fps 60 --path . --audio-driver Dummy tools/area_walk.tscn -- menu=1 recorder=0 $PERFARGS steps=../../$1.txt > ../../$1.perf.log 2>&1 )
grep -a "^perf\|NO SUCH\|SCRIPT ERR\|Parse Err\|peak memory\|maximum res" $1.perf.log
