# LIM=seconds lim.sh COMMAND...: stop the command after that long
"$@" & p=$!
( sleep ${LIM:-60}; kill -9 $p 2>/dev/null ) & w=$!
wait $p; r=$?; kill $w 2>/dev/null; exit $r
