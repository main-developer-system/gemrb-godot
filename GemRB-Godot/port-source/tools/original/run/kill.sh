# K N : remove up to N nearest enemies around the hero and Jaheira by command
K() { local i; for i in $(seq $1); do print -n "do ApplyDamage(NearestEnemyOf(Player1),150,CRUSHING);wait 120;do ApplyDamage(NearestEnemyOf(Player3),150,CRUSHING);wait 120;"; done; }
