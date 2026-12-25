# at X Y [BUTTON]: scrolls there, clicks that point of the area
at() { print -n "do MoveViewPoint([$1.$2],INSTANT);wait 400;move 640 400;wait 200;down 640 400 ${3:-1};up 640 400 ${3:-1};" }
clk() { print -n "move $1 $2;wait 150;down $1 $2 ${3:-1};up $1 $2 ${3:-1};wait ${4:-300};" }
cont="$(clk 467 776 1 700)"
run() { zsh cmp.sh "$@" | sed 's/^\([<>]\)  *1 @208.*/\1 (message log)/' | grep -v "Constitution\|^--- *$\|/Aldric - What" }
S="key 49;wait 400;$(clk 467 776 1 350)"
f() { grep -v "cha_sm\|wal_ps\|ResourceManager\|stance" ; }
sheet() { python3 - "$@" <<'P'
import sys
from PIL import Image
t=sys.argv[1:]; w=Image.new('RGB',(1600,500*len(t)))
for i,n in enumerate(t): w.paste(Image.open(f'runs/live/{n}.png').resize((1600,500)),(0,500*i))
w.save('runs/live/qq.png')
P
}
jump() { print -n "do JumpToPoint([$1.$2]);do ActionOverride(\"Imoen\",JumpToPoint([$(($1+40)).$2]));wait 700;" }
legs() { local p; for p in "$@"; do print -n "$(at ${p%,*} ${p#*,})wait 4500;"; done }
who() { for x in a b; do echo "== $x"; grep "area \|party [12] " $TMPDIR/$1.$x | cut -c1-120; done }
VMAXY=${VMAXY:-2879}
at() { local vy=$(( $2 - 400 )); (( vy < 0 )) && vy=0; (( vy > VMAXY )) && vy=$VMAXY; local vx=$(( $1 - 640 )); (( vx < -64 )) && vx=-64; print -n "do MoveViewPoint([$1.$2],INSTANT);wait 300;$(clk $(( $1 - vx )) $(( $2 - vy )) ${3:-1} 150)"; }
talk() { python3 - "$@" <<'P'
import sys
from PIL import Image
t=sys.argv[1:]; w=Image.new('RGB',(1500,250*len(t)))
for i,n in enumerate(t):
    m=Image.open(f'runs/live/{n}.png')
    for s in (0,1): w.paste(m.crop((1280*s+130,515,1280*s+1060,800)).resize((750,230)),(750*s,250*i))
w.save('runs/live/tt.png')
P
}
