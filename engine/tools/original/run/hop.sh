# hop.sh "X Y" "X Y" ... : walk hop by hop; after each hop fight until nobody hostile is near (both games)
. ./lib.sh
for p in "$@"; do run H "key 61;wait 200;$(at ${=p})wait 5500" 2 >/dev/null; for i in 1 2 3 4; do o=$(FROM=1 python3 fight.py HF 12); echo "$o" | sed "s/enemies.*//" | cut -c1-200; echo "$o" | grep -q attack || break; done; done
