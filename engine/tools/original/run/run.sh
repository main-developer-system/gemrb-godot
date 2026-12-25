#!/bin/zsh
# the original GemRB, silent and with its window hidden: run.sh STEPS LOG SECONDS
cd ${0:A:h}
SDL_MAC_BACKGROUND_APP=1 GEMRB_STEPS=$1 LIM=$3 zsh /private/tmp/claude-501/s/164411107982/scratchpad/lim.sh $PWD/b/gemrb/gemrb.app/Contents/MacOS/gemrb-plain -c $PWD/run.cfg > $2 2>&1
