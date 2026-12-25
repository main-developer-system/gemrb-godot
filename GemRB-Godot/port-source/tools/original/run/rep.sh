# rep.sh TAG : from the quick save in AR0603's corridor to 10 s into the fight with the assassin leader; prints the two helpers
. ./lib.sh; L=../../tools/original/live.py
python3 $L stop >/dev/null; sleep 1; python3 $L start >/dev/null
C="$(clk 467 776 1 450)key 49;wait 350;"
run $1 "wait 9000;ctl START 0 0;wait 1500;$(clk 803 356 1 1500)$(clk 838 370 1 4500)key 61;wait 200;$(at 1756 1690)wait 2500;$(at 1756 1770)wait 3500;$(at 1650 1920)wait 5000;$C$C$C$C$(clk 467 776 1 400)key 61;do MoveViewPoint([1912.2119],INSTANT);wait 300;move 640 394;wait 100;down 640 394 1;up 640 394 1;wait 300;wait 300;wait 300;wait 300;wait 300;wait 300;wait 300;wait 300;" 2 >/dev/null
for s in a b; do echo $1 $s; grep -a " party 0 at 1[4-9][0-9][0-9],[12][0-9]\|actor None party 1" $TMPDIR/$1.$s | grep -a actor | grep -v CSThief| sed 's/^ *actor//; s/ face.*action/ action/' | cut -c1-120; done
