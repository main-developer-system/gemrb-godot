# resshot.sh W H: the original at that size, hidden window, a picture of each main screen
W=$1; H=$2; T=$PWD; mkdir -p res/$W; L=$(cat L2)
sed "s/^Width=.*/Width=$W/;s/^Height=.*/Height=$H/" run.cfg > run$W.cfg
sh="wait 9000;$L;ctl GUIW10 1 0"
P="wait 600;shot $T/res/$W/game.bmp;describe"
for k in 105:inv 114:rec 109:map 106:jour 111:opt 119:mage; do P="$P;key ${k%%:*};wait 900;shot $T/res/$W/${k#*:}.bmp;describe;key ${k%%:*};wait 500"; done
P="$P;do StartStore(\"RIBALD\",Myself);wait 1500;shot $T/res/$W/store.bmp;describe;quit"
print -r -- "wait 9000;describe;wait 500;shot $T/res/$W/start.bmp;${L#wait 3000;};wait 500;ctl WIN 1 0;$P" | tr ';' '\n' > res$W.txt
LIM=55 GEMRB_STEPS=$T/res$W.txt SDL_MAC_BACKGROUND_APP=1 SDL_AUDIODRIVER=dummy zsh ../original/lim.sh ../original/b/gemrb/gemrb.app/Contents/MacOS/gemrb-plain -c $T/run$W.cfg > res$W.orig.log 2>&1
echo "$W: $(ls res/$W | tr '\n' ' ')"; grep -a "NO SUCH" res$W.orig.log | head -5; grep -a "^window" res$W.orig.log | sort | uniq -c | sort -rn | head -40
