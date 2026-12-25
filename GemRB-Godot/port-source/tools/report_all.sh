#!/bin/zsh
cd /Users/main/Custom/AI-Projects/GemRB/GemRB-Godot/port-source
out=${TMPDIR:-/tmp}/reportall.log
: > $out
for u in Particles TileOverlay TileMap Highlightable Scriptable Selectable Movable OverHeadText Door Container InfoPoint CombatInfo PCStatStruct Spellbook Item EffectQueue Inventory Store Dialog Actor AreaAnimation MapReverb VEFObject WorldMap Map Game GlobalTimer EventMgr View KeyMap DisplayMessage DialogHandler GameControl Core Font Control ScrollView ScrollBar Window GUIAnimation Button Tooltip WindowManager Projectile ScriptedAnimation Label Progressbar Slider TextEdit GemMarkup TextContainer TextArea MapControl WorldMapControl Console; do
  perl -e 'alarm 1500; exec @ARGV' python3 -I tools/port_core_unit.py build $u > $TMPDIR/pu_$u.log 2>&1
  echo "$u: $? $(grep -E 'compiles|stubs|outside' $TMPDIR/pu_$u.log | tr '\n' ' ')" >> $out
done
for p in ITMImporter EFFImporter WEDImporter CREImporter AREImporter WMPImporter STOImporter DLGImporter CHUImporter; do
  perl -e 'alarm 1500; exec @ARGV' python3 -I tools/port_plugin.py build plugins/$p/$p.cpp > $TMPDIR/pu_$p.log 2>&1
  echo "$p: $? $(grep -E 'compiles|stubs|outside' $TMPDIR/pu_$p.log | tr '\n' ' ')" >> $out
done

for s in GSUtils.cpp Actions.cpp Triggers.cpp Objects.cpp; do
  perl -e 'alarm 1800; exec @ARGV' python3 -I tools/port_script_unit.py build $s > ${TMPDIR:-/tmp}/ps_$s.log 2>&1
  echo "$s: $? $(tail -1 ${TMPDIR:-/tmp}/ps_$s.log)" >> $out
done
python3 -I tools/gen_script_tables.py | tail -1 >> $out
echo ALLDONE >> $out
