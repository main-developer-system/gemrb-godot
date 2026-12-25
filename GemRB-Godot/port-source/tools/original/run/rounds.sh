# rounds.sh N: fight rounds in both games until nobody hostile is near, at most N
for i in $(seq 1 $1); do o=$(FROM=${FROM:-1} python3 fight.py HF 12); echo "$o" | sed "s/enemies.*//" | cut -c1-200; echo "$o" | grep -q attack || break; done
