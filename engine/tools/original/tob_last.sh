# last.sh LOG: the windows of the last describe
awk '/^step.*describe/{q=p;p="";next} {p=p"\n"$0} END{print q}' $1 | LC_ALL=C grep -a "^window\|^  .*@" | cut -c1-${2:-120}
