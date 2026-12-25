#!/bin/zsh
# SPDX-License-Identifier: GPL-2.0-or-later
# Makes small BIK movies, decodes them with ffmpeg and with ours, and compares. Run from port-source/.
setopt no_bg_nice 2>/dev/null
mkdir -p build/bik
one() { local n=$1; shift
	python3 tools/make_bik.py build/bik/$n.mve $@ > /dev/null &&
	ffmpeg -v error -y -f bink -i build/bik/$n.mve -f rawvideo -pix_fmt yuv420p build/bik/$n.yuv || { echo "$n: no reference, FAILED"; return 1 }
	local pcm=()
	[[ $4 != none ]] && ffmpeg -v error -y -f bink -i build/bik/$n.mve -f s16le build/bik/$n.pcm && pcm=(build/bik/$n.pcm)
	echo "$n: $@\n$(./build/bik_tests build/bik/$n.mve build/bik/$n.yuv $pcm)" }
one rdft 320 176 30 rdft & one stereo 320 176 30 rdft stereo & one dct 320 176 30 dct stereo &
one silent 160 96 20 none & one odd 332 188 20 dct & one big 640 480 8 rdft stereo & wait
