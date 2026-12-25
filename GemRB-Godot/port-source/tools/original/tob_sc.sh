# sc.sh NAME: tob, imp (hero counted as imported) or soa; upgrades the quick save in both, saves, keeps both saves
cd /Users/main/Custom/AI-Projects/GemRB/GemRB-Godot/port-source/build/tob
python3 ../../tools/original/tob_standins.py orig/override dev/external/bg2demo-game/override > /dev/null
[ $1 = imp ] && for r in orig dev/external/bg2demo-game; do sed -i '' 's/^RESTINN = 1/ImportedChar = 1/' $r/override/defaults.ini; done
for r in orig dev/external/bg2demo-game; do
  setopt null_glob; rm -rf $r/save/*Quick-Save*; q=$r/save/000000001-Quick-Save; cp -Rc ../original/game/save/000000001-Quick-Save $q
  [ $1 != soa ] && cp $q/WORLDMAP.wmp $q/worldm25.wmp
done
[ $1 = soa ] && go="ctl START 7 2;wait 6000;ctl START 0 0;wait 800;ctl START 0 1;wait 1500;describe;ctl GUILOAD 0 26" || go="ctl START 7 3;wait 6000;ctl START 0 0;wait 800;ctl START 0 1;wait 1500;describe;ctl GUILOAD 0 26"
zsh both.sh $1 "$go;wait 7000;describe;${EXTRA}key 113;wait 4000" 75
for s in orig ours; do rm -rf $1.$s; done
for p in orig:orig ours:dev/external/bg2demo-game; do n=(${p#*:}/save/*Quick-Save*(om)); cp -R $n[1] $1.${p%%:*}; echo $1 ${p%%:*} $n[1]:t; done
