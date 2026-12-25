# cmp.sh TAG "steps": both games, then the lines that differ in the descriptions
./lv "$1" "$2" --all > $TMPDIR/$1.txt
awk '/^## /{f=($2=="gemrb")?"a":"b"; next} {print > ("'$TMPDIR/$1'." f)}' $TMPDIR/$1.txt
for x in a b; do grep -E "^ +(actor|area|window)|MSGWIN|'" $TMPDIR/$1.$x | sed 's/AR0/ar0/' > $TMPDIR/$1.d$x; done
diff $TMPDIR/$1.da $TMPDIR/$1.db | cut -c1-330 | head -${3:-24}; echo ---; grep -E "ERROR|WARN" $TMPDIR/$1.b | grep -v "find or read sound\|QueryText" | cut -c1-160 | head -5; grep -E "NO |NOT " $TMPDIR/$1.txt
