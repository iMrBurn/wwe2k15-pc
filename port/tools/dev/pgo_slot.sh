# usage: bash port/tools/dev/pgo_slot.sh <step>   steps, in order, in one PC slot (about 1 h 30):
#   base   normal build + half-pack test + 4-way measure on 2 cores            (~15 min)
#   train  instrumented build, one 1v1 and one 4-way, merge the profile        (~35 min)
#   use    build with the profile + the same 4-way measure                     (~25 min)
#   final  NORMAL build again (always run it, also after a failure)            (~17 min)
# Optional: fast = the 4-way measure with --wwe2k15_fast_half_pack=true (needs the build of "base").
# The game window must stay in front. Separate profile, muted, 1280x720: the user's save is never used.
# Compare: work/dev/pgo_base*.{log,txt} with work/dev/pgo_use*.{log,txt} (summary printed at the end of each measure).
# Run-to-run noise is about +-15 % (random wrestlers): repeat a measure before believing a small gain.
R=/c/Dev/wwe2k15-pc2; S=$R/work/dev; B=$R/port/out/build/win-amd64-release; PGO=$R/work/pgo
D=$R/port/tools/dev; mkdir -p $S $PGO
export PATH="/c/Program Files (x86)/Microsoft Visual Studio/Installer:$PATH"  # clang-cl and build.ps1 need vswhere
GAME_ARGS="--user_data_root=C:/Dev/wwe2k15-pc2/work/univ2k15/profile --audio_mute=true --fullscreen=false --window_width=1280 --window_height=720 --monitor=2"
busy() { tasklist | grep -qiE "wwe2k15|WWE 2K15 Launcher|ninja|clang-cl|lld-link" && { echo "BUSY: a game or a build is running"; exit 1; }; }
build() { # build [extra build.ps1 arguments]
  busy
  powershell -NoProfile -ExecutionPolicy Bypass -Command "\$env:PATH = \"\${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;\" + \$env:PATH; & C:\Dev\wwe2k15-pc2\port\tools\build.ps1 $*; exit \$LASTEXITCODE" > $S/pgo_build.log 2>&1 \
    || { tail -20 $S/pgo_build.log; echo "BUILD FAILED (work/dev/pgo_build.log)"; exit 1; }
}
summary() { # summary <tag>: render-thread work and interval of the [perf] lines of the last 40 s, per-thread CPU
  echo "== $1"; grep '\[perf\] [0-9]* frames' $S/$1.log | tail -4 | sed 's/.*\[perf\] //'
  grep '\[perf\] cpu per frame' $S/$1.log | tail -4 | sed 's/.*\[perf\] //'; head -8 $S/${1}_cpu.txt
}
measure() { # measure <tag> [game args]
  t=$1; shift; busy
  EXE=wwe2k15_native.exe AFF=3 bash $D/fatal4.sh $t $B $GAME_ARGS "$@" || exit 2
  summary $t
}
case "$1" in
  base)
    build
    ( cd $S && "/c/Program Files/LLVM/bin/clang-cl.exe" //nologo //O2 //EHsc //std:c++20 "$(cygpath -w $D/half_pack_test.cpp)" //Fe:half_pack_test.exe && ./half_pack_test.exe ) || echo "HALF PACK TEST FAILED (needs the VS environment?)"
    measure pgo_base ;;
  fast) measure pgo_fast --wwe2k15_fast_half_pack=true ;;
  train)
    build -Pgo generate
    rm -f $B/pgo-*.profraw
    busy; EXE=wwe2k15_native.exe bash $D/ab3.sh pgo_train1 $B $GAME_ARGS || exit 2
    measure pgo_train2
    "/c/Program Files/LLVM/bin/llvm-profdata.exe" merge -o "$(cygpath -m $PGO/wwe2k15.profdata)" $B/pgo-*.profraw || { echo "MERGE FAILED"; exit 1; }
    ls -l $PGO/wwe2k15.profdata ;;
  use)
    [ -f $PGO/wwe2k15.profdata ] || { echo "no profile: run train first"; exit 1; }
    build -Pgo use -PgoProfile C:\\Dev\\wwe2k15-pc2\\work\\pgo\\wwe2k15.profdata
    measure pgo_use ;;
  final) build; echo "normal build restored" ;;
  *) head -9 "$0" ;;
esac
