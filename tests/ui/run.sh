#!/bin/bash
# Builds and runs every tests/ui/*.cpp in a Linux container (Qt 5); exit 0 only when all pass. One line per test.
# A test names the sources it needs in its first lines: "// uses: Albums.cpp Pins.cpp" (found by base name under
# app/src, wherever they live) and "// moc: MemoryPatch.h" (headers to run moc on, built in with the test).
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)

if [ "${1:-}" != "--inside" ]; then
    docker image inspect tengram-uitest >/dev/null 2>&1 ||
        docker build -q -t tengram-uitest -f "$ROOT/docker/uitest.Dockerfile" "$ROOT/docker" >/dev/null || exit 1
    exec docker run --rm -v "$ROOT":/src:ro tengram-uitest bash /src/tests/ui/run.sh --inside
fi

cd /src
OUT=$(mktemp -d /tmp/uitest.XXXXXX)
INC=$(find app/src -type d | sed 's/^/-I/' | tr '\n' ' ')
QT="Qt5Core Qt5Gui Qt5Sql"
find_src() { # base name -> its one path under app/src
    local p
    p=$(find app/src -type f -name "$1")
    [ "$(echo "$p" | grep -c .)" = 1 ] || { echo "$1: $(echo "$p" | grep -c .) matches under app/src" >&2; return 1; }
    echo "$p"
}
# $1: test file, $2: directive
directive() { sed -n "s|^// $2: *||p" "$1" | head -1; }

run_one() {
    local t=$1 name srcs="" moc="" f p
    name=$(basename "$t" .cpp)
    for f in $(directive "$t" uses); do p=$(find_src "$f") || return 1; srcs="$srcs $p"; done
    for f in $(directive "$t" moc); do
        p=$(find_src "$f") || return 1
        moc -o "$OUT/moc_$f.cpp" "$p" || return 1
        srcs="$srcs $OUT/moc_$f.cpp"
    done
    g++ -fPIC -std=gnu++11 -Wno-deprecated-declarations $INC $(pkg-config --cflags $QT) "$t" $srcs \
        $(pkg-config --libs $QT) -o "$OUT/$name" 2>&1 && QT_QPA_PLATFORM=offscreen "$OUT/$name" 2>&1
}

fail=0
for t in tests/ui/*.cpp; do
    name=$(basename "$t" .cpp)
    if log=$(run_one "$t"); then
        echo "PASS $name"
    else
        echo "FAIL $name"
        echo "$log" | head -40 | sed 's/^/     /'
        fail=1
    fi
done
exit $fail
