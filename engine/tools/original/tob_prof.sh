# prof.sh TAG: a fight with 16 skeletons, profiled
python3 prep.py >/dev/null; F=""; for x in 2900 2980 3060 3140 3220 3300 3380 3460; do for y in 1700 2060; do F="$F;do CreateCreature(\"SKELWA01\",[$x.$y],0)"; done; done
: > $1.perf.log
( for i in {1..60}; do sleep 1; grep -qa "perf warm" $1.perf.log && break; done; sample $(pgrep -f "Godot --headless.*steps=../../$1.txt" | tail -1) 8 1 -file $PWD/$1.sample >/dev/null 2>&1 ) &
zsh perf.sh $1 "ctl START 7 2;wait 6000;ctl START 0 0;wait 800;ctl START 0 1;wait 1500;ctl GUILOAD 0 27;wait 6000;ctl GUIW10 1 0;wait 300;heal on$F;perf start;wait 1500;perf warm;wait 9500;perf profiled;wait 6000;perf fight16;describe"; wait
grep -a "deathand" $1.perf.log
