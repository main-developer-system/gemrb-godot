. ../original/lib.sh
c() { print -n "move $1 $2;wait 200;down $1 $2 1;wait 60;up $1 $2 1;wait 500;" }
B="$(c 691 615)"
EXTRA="do GiveItemCreate(\"BAG01\",Myself,1,0,0);wait 900;key 105;wait 1200;$(c 649 573)$B$(c 481 573)$B$(c 649 615)$B$(c 422 374)$B describe;key 105;wait 900;" zsh sc.sh soa
