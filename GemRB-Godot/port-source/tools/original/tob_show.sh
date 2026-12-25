cd /Users/main/Custom/AI-Projects/GemRB/GemRB-Godot/port-source/build/tob
for s in orig ours; do python3 ../../tools/original/upgdiff.py $1.$s > $1.$s.txt; done; python3 ../../tools/original/upgdiff.py ../original/game/save/000000001-Quick-Save > start.txt
echo "## upgrade changed in the original:"; diff start.txt $1.orig.txt | cut -c1-110 | head -${2:-60}; echo "## original against ours:"; diff $1.orig.txt $1.ours.txt | cut -c1-260 | cut -c1-110 | head -${3:-14}; grep -a "NO SUCH\|Traceback\|Error: \|Invalid scr" $1.*.log | cut -c1-200 | head
