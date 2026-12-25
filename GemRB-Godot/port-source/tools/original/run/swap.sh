# swap.sh: put the test copy's library and viewer script into the playable game; run from GemRB-Godot/, after committing
G=/Applications/Godot_mono.app/Contents/MacOS/Godot
if ps -Ao command | grep -v grep | grep -q "MacOS/Godot"; then echo "GODOT RUNNING, no swap"; exit 1; fi
sums() { (cd ../external/bg2demo-game; find save characters gem-baldur.ini -type f | sort | xargs -I{} shasum "{}" | shasum) }
b=$(sums); old=$(git rev-parse --short HEAD~1)
cp -p godot/bin/libgemrb.dylib port-source/build/previous/libgemrb-$old.dylib
L=port-source/build/dev/godot/bin/libgemrb.dylib
cp $L godot/bin/libgemrb.new && mv godot/bin/libgemrb.new godot/bin/libgemrb.dylib
cmp $L godot/bin/libgemrb.dylib && echo "library equal"
cmp port-source/build/dev/godot/tools/area_walk.gd godot/tools/area_walk.gd && echo "script equal"
(cd godot; LIM=40 zsh ../port-source/build/original/lim.sh $G --headless --path . tools/area_walk.tscn -- menu=1 demo=0 > $TMPDIR/menu.log 2>&1)
echo "script errors: $(grep -c 'SCRIPT ERROR' $TMPDIR/menu.log)"; grep "menu started" $TMPDIR/menu.log
[ "$b" = "$(sums)" ] && echo "saves and settings unchanged" || echo "SAVES CHANGED"
