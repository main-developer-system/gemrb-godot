for s in orig ours; do echo "== $s"; awk '/^area [Aa]/{v=$4" "$6} /^window/{w=w" "$2} /^step.*describe/{print v,w;w=""}' $1.$s.log | uniq -c; done
