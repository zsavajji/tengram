#!/bin/sh
# Builds the engine against the fake TDLib, runs every drive and compares each transcript with golden/<drive>.transcript.
# Exit 0 only when every drive passes and every transcript matches.
#   run.sh                 build, run all drives, compare
#   run.sh --record        the same, then write the transcripts of the drives that passed as the golden files
#   run.sh drive4 flood    only these drives (names as listed below)
#   run.sh --no-build      skip build.sh (the binaries in build/harness-host are current)
#   run.sh --no-compare    only the drives' own asserts, no golden files
# Drives: drive (drive.py), drive2 to drive31, drive6-never (drive6.py never), flood, db_test (db_test.sh). They run
# HARNESS_JOBS at a time (6 unless set; 1 runs them one after another): each has its own folder, engines and ports. drive6
# and drive6-never use real 60 s timers, so they start first and a full run is about as long as the slower of them.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
H=$ROOT/tests/harness
OUT=$ROOT/${HARNESS_OUT:-build/harness-host}
RUN=$OUT/run
ALL="drive drive2 drive3 drive4 drive5 drive7 drive8 drive9 drive10 drive11 drive12 drive13 drive14 drive15 drive16 drive17 drive18 drive20 drive20b drive20c drive21 drive22 drive23 drive24 drive25 drive26 drive27 drive28 drive29 drive30 drive31 flood db_test"
SLOW="drive6 drive6-never"
JOBS=${HARNESS_JOBS:-6}

one() {  # one <name>: runs the drive, leaves $RUN/<name>.status (the exit code), .out and .transcript
  name=$1
  script=${name%%-*}
  args=
  [ "$script" = "$name" ] || args=${name#*-}
  rm -f "$RUN/$name.transcript" "$RUN/$name.status"
  start=$(date +%s)
  if [ -f "$H/drives/$script.py" ]; then
    python3 "$H/drives/$script.py" $args </dev/null >"$RUN/$name.out" 2>&1
    echo $? >"$RUN/$name.status"
  elif [ -f "$H/drives/$script.sh" ]; then
    sh "$H/drives/$script.sh" </dev/null >"$RUN/$name.out" 2>&1
    echo $? >"$RUN/$name.status"
    sed "s|$ROOT|<ROOT>|g" "$RUN/$name.out" >"$RUN/$name.transcript"
  else
    echo "no drive $name" >"$RUN/$name.out"
    echo 2 >"$RUN/$name.status"
  fi
  echo $(( $(date +%s) - start )) >"$RUN/$name.secs"
}

# run.sh --one <name>: what the pool below starts for each drive.
if [ "${1-}" = --one ]; then
  one "$2"
  exit 0
fi

record=0
build=1
compare=1
names=
for a in "$@"; do
  case $a in
    --record) record=1 ;;
    --no-build) build=0 ;;
    --no-compare) compare=0 ;;
    -*) echo "usage: run.sh [--record] [--no-build] [--no-compare] [drive ...]" >&2; exit 2 ;;
    *) names="$names $a" ;;
  esac
done
[ -n "$names" ] || names="$ALL $SLOW"

if [ $build = 1 ]; then
  sh "$H/build.sh" || { echo "BUILD FAILED"; exit 1; }
fi
mkdir -p "$RUN" "$H/golden"
pkill -f "$OUT/tengramd" 2>/dev/null  # an engine a crashed drive left behind

# The slow drives first, so the others run beside them; then at most JOBS at a time.
order=
for n in $names; do
  case " $SLOW " in *" $n "*) order="$order $n" ;; esac
done
for n in $names; do
  case " $SLOW " in *" $n "*) ;; *) order="$order $n" ;; esac
done
# shellcheck disable=SC2086
printf '%s\n' $order | xargs -n 1 -P "$JOBS" sh "$0" --one

fail=0
for n in $names; do
  st=$(cat "$RUN/$n.status" 2>/dev/null || echo 99)
  secs=$(cat "$RUN/$n.secs" 2>/dev/null || echo 0)
  gold=$H/golden/$n.transcript
  if [ "$st" != 0 ]; then
    echo "FAIL  $n (exit $st, ${secs}s)  output: $RUN/$n.out"
    tail -15 "$RUN/$n.out" | sed 's/^/        /'
    fail=1
  elif [ ! -f "$RUN/$n.transcript" ]; then
    echo "FAIL  $n (no transcript, ${secs}s)"
    fail=1
  elif [ $compare = 0 ]; then
    echo "PASS  $n (${secs}s)"
  elif [ $record = 1 ]; then
    cp "$RUN/$n.transcript" "$gold"
    echo "REC   $n (${secs}s)"
  elif [ ! -f "$gold" ]; then
    echo "FAIL  $n (no golden file: run.sh --record $n, ${secs}s)"
    fail=1
  elif cmp -s "$RUN/$n.transcript" "$gold"; then
    echo "PASS  $n (${secs}s)"
  else
    echo "DIFF  $n (${secs}s)  golden: $gold  now: $RUN/$n.transcript"
    diff -u "$gold" "$RUN/$n.transcript" | head -80
    fail=1
  fi
done
exit $fail
