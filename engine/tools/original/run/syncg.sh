# syncg.sh: quick-save in the ORIGINAL, give that save to ours, restart both and load it. Run from build/original
. ./lib.sh; L=../../tools/original/live.py
python3 $L do SV "key 113;wait 2500" --only gemrb >/dev/null; python3 $L stop >/dev/null; sleep 1
Q=game/save/000000001-Quick-Save
find $Q -name baldur.gam -mmin -1 | grep -q . || { echo "no fresh save, nothing copied"; exit 1; }
cp -p $Q/* ../dev/external/bg2demo-game/save/000000001-Quick-Save/
python3 $L start
run A1 "wait 9000;ctl START 0 0;wait 1500;$(clk 803 356 1 1500)$(clk 838 370 1 5000)" 2 >/dev/null; grep "party [1-6]" $TMPDIR/A1.? | cut -d: -f2-
