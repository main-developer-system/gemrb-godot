#!/bin/zsh
# make_release.sh VERSION: builds the two release packages for Macs with Apple chips, in release/ of the repository:
#   GemRB-Godot-VERSION-mac-app.zip      the finished app; asks for the game's folder
#   GemRB-Godot-VERSION-project.zip      the Godot project with the engine compiled
# Needs godot/bin/libgemrb.dylib, and release/macos.zip from Godot's official export templates (same version as Godot, without .NET).
set -e
V=$1; [[ -n $V ]] || { echo "usage: make_release.sh VERSION"; exit 1 }
cd ${0:A:h}/../../..; R=$PWD; E=$R/GemRB-Godot; O=$R/release
godot=/Applications/Godot_mono.app/Contents/MacOS/Godot; [[ -x $godot ]] || godot=/Applications/Godot.app/Contents/MacOS/Godot
[[ -f $O/macos.zip && -f $E/godot/bin/libgemrb.dylib ]] || { echo "macos.zip or libgemrb.dylib is missing"; exit 1 }
W=$O/work-$V; [[ -e $W ]] && { echo "$W is in the way"; exit 1 }
mkdir -p $W/p $W/app

# the project, as committed, with the engine
git archive HEAD | tar -x -C $W/p
for s in "ENGINE SOURCE" thirdparty/godot-cpp; do git -C "$E/$s" archive HEAD | tar -x -C "$W/p/GemRB-Godot/$s"; done
# GemRB's demo stays out: the engine doesn't use it, and its music has a license of its own that is not checked
rm -r "$W/p/GemRB-Godot/ENGINE SOURCE/demo"
mkdir -p $W/p/GemRB-Godot/godot/bin; cp $E/godot/bin/libgemrb.dylib $W/p/GemRB-Godot/godot/bin/
strip -x $W/p/GemRB-Godot/godot/bin/libgemrb.dylib 2>/dev/null; codesign -f -s - $W/p/GemRB-Godot/godot/bin/libgemrb.dylib
mv $W/p $W/GemRB-Godot-$V
(cd $W && ditto -c -k --norsrc --keepParent GemRB-Godot-$V $O/GemRB-Godot-$V-project.zip)

# the app
P=$W/GemRB-Godot-$V/GemRB-Godot
cat > $P/godot/export_presets.cfg <<X
[preset.0]
name="macOS"
platform="macOS"
runnable=true
export_filter="all_resources"
include_filter="GemRB.cfg"
exclude_filter="tests/*"
export_path=""
[preset.0.options]
custom_template/release="$O/macos.zip"
custom_template/debug="$O/macos.zip"
export/distribution_type=1
binary_format/architecture="universal"
application/icon="res://icon.icns"
application/bundle_identifier="org.gemrbgodot.engine"
application/short_version="${V#v}"
application/version="${V#v}"
application/min_macos_version_arm64="13.3"
codesign/codesign=1
notarization/notarization=0
privacy/documents_folder_usage_description="To read your game and write its saved games."
privacy/downloads_folder_usage_description="To read your game and write its saved games."
privacy/desktop_folder_usage_description="To read your game and write its saved games."
privacy/removable_volumes_usage_description="To read your game and write its saved games."
X
# not --import: Godot 4.7.2 crashes while quitting after it, when it has just found a new extension
$godot --headless --editor --path $P/godot --quit-after 200 > $W/import.log 2>&1
$godot --headless --path $P/godot --export-release macOS "$W/app/GemRB Godot.app" > $W/export.log 2>&1 || { tail -20 $W/export.log; exit 1 }
A="$W/app/GemRB Godot.app"; D="$A/Contents/Resources/gemrb"; mkdir -p "$D"
cp -R "$P/ENGINE SOURCE/gemrb/override" "$P/ENGINE SOURCE/gemrb/unhardcoded" "$D/"
cp "$R/LICENSE" "$D/COPYING"; cp "$P/ENGINE SOURCE/AUTHORS" "$D/AUTHORS"
cp "$P/thirdparty/godot-cpp/LICENSE.md" "$D/godot-cpp-LICENSE.md"
# Godot's template is for both kinds of chip, our engine only for Apple's
for b in "$A"/Contents/MacOS/*; do lipo -thin arm64 "$b" -output $W/thin && cat $W/thin > "$b"; done
codesign -f --deep -s - "$A"; codesign --verify --deep --strict "$A" && echo "app signed (ad hoc)"
(cd $W/app && ditto -c -k --norsrc --keepParent "GemRB Godot.app" $O/GemRB-Godot-$V-mac-app.zip)
ls -la $O/*.zip
