# cmpsave.sh TAG: what the newest quick save holds in both, and where they differ
for p in orig:orig ours:dev/external/bg2demo-game; do n=(${p#*:}/save/*Quick-Save*(om)); python3 ../../tools/original/upgdiff.py $n[1] > $1.${p%%:*}.txt; echo $n[1]; done
diff $1.orig.txt $1.ours.txt | cut -c1-300; python3 ../../tools/original/savediff.py orig/save/*Quick-Save*(om[1]) dev/external/bg2demo-game/save/*Quick-Save*(om[1]) | cut -c1-300 | head -${2:-24}
