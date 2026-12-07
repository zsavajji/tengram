#!/bin/sh
# Builds the engine for this Mac against the scripted fake TDLib (fake_client.cpp), into build/harness-host/:
#   tengramd_host    every engine source, the fake TDLib (tests/harness/fake_*.cpp), the fake HTTPS, the phone stubs
#   tengramd_fast    the same with mode.cpp compiled -DMODE_TEST_FAST (short timers)
#   tengramd_nohub   the same with the Hub log backend saying there is no Hub (hub_fail.cpp for hub_log.cpp)
#   dbq_host         tests/dbq.cpp, to read the encrypted chats.db
# The engine sources are found by `find engine -name '*.cpp'` (any sub-folder); EXCLUDE (by base name) are the ones that
# cannot compile on the host, and phone_stubs.cpp stands in for them. Objects are rebuilt when the source, a header under
# engine/ or tests/harness/, or this script is newer.
# Needs build/harness/tdhost (TDLib's libraries for the host): see tests/harness/README.md.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT"
H=tests/harness
O=${HARNESS_OUT:-build/harness-host}
EXTRA=${HARNESS_FLAGS:-}  # extra compile and link flags
TDH=${TDH:-build/harness/tdhost}
SSL=${OPENSSL_PREFIX:-/opt/homebrew/opt/openssl@3}
OPUS=${OPUS_PREFIX:-/opt/homebrew/opt/opus}
EXCLUDE="calls.cpp bb10.cpp hub_qnx.cpp https.cpp"

for f in "$TDH/libtdapi.a" "$TDH/tddb/libtddb.a" "$TDH/sqlite/libtdsqlite.a" "$TDH/tdutils/libtdutils.a" "$TDH/tdutils/td/utils/config.h"; do
  if [ ! -f "$f" ]; then
    echo "build.sh: $f is missing: TDLib is not built for the host. Build it as tests/harness/README.md says." >&2
    exit 1
  fi
done
[ -f third_party/td/td/generate/auto/td/telegram/td_api.h ] || [ -f build/prefix/include/td/telegram/td_api.h ] ||
  { echo "build.sh: no td_api.h (third_party/td/td/generate/auto, made by TDLib's build, or build/prefix/include from scripts/build-deps.sh)" >&2; exit 1; }
[ -d "$SSL/include/openssl" ] || { echo "build.sh: no OpenSSL at $SSL (brew install openssl@3, or set OPENSSL_PREFIX)" >&2; exit 1; }

mkdir -p "$O/obj"

# libopus for opus_ogg.cpp: Homebrew's, else a static one built from build/opus-1.6.1 here.
if [ ! -f "$OPUS/include/opus/opus.h" ] || [ ! -f "$OPUS/lib/libopus.a" ]; then
  OPUS=$ROOT/$O/opus
  if [ ! -f "$OPUS/lib/libopus.a" ]; then
    echo "build.sh: building libopus from build/opus-1.6.1"
    # cmake, out of the tree: build/opus-1.6.1 was configured in place (autotools, for the phone), which a second configure refuses
    (cmake -S "$ROOT/build/opus-1.6.1" -B "$O/opus-build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF \
       -DOPUS_BUILD_PROGRAMS=OFF -DOPUS_BUILD_TESTING=OFF -DCMAKE_INSTALL_PREFIX="$OPUS" >"$O/opus-build.log" 2>&1 &&
     cmake --build "$O/opus-build" >>"$O/opus-build.log" 2>&1 && cmake --install "$O/opus-build" >>"$O/opus-build.log" 2>&1) ||
      { echo "build.sh: libopus build failed, see $O/opus-build.log" >&2; exit 1; }
    [ -f "$OPUS/lib/libopus.a" ] || { echo "build.sh: libopus.a is not in $OPUS/lib, see $O/opus-build.log" >&2; exit 1; }
  fi
fi

# td_api.h and td_api.hpp are generated, into third_party/td/td/generate/auto by TDLib's own build (tdhost's tdapi target; the
# libtdapi.a is made from the same files). The BB10 build's copy in build/prefix/include (scripts/build-deps.sh; the same schema) is the
# fallback, and last so that its OpenSSL and Opus headers never win over Homebrew's.
GEN=third_party/td/td/generate/auto
INC="-isystem $H/fake_include -isystem $SSL/include -isystem $OPUS/include -isystem $GEN \
-isystem third_party/td/tddb -isystem third_party/td/tdutils -isystem $TDH/tdutils -isystem third_party/td \
-isystem third_party/td/sqlite -isystem build/prefix/include -I engine -I $H"
CXX="clang++ -std=c++20 -O1 -g $EXTRA"
WARN="-Wall -Wextra -Wno-unused-parameter"
LIBS="$TDH/libtdapi.a $TDH/tddb/libtddb.a $TDH/sqlite/libtdsqlite.a $TDH/tdutils/libtdutils.a -L$SSL/lib -lssl -lcrypto -lz $OPUS/lib/libopus.a"

# Engine sources: every .cpp under engine/ except EXCLUDE, by base name.
find engine -name '*.cpp' | sort >"$O/sources.txt"
for x in $EXCLUDE; do grep -v "/$x\$" "$O/sources.txt" >"$O/sources.tmp" && mv "$O/sources.tmp" "$O/sources.txt"; done

# A list of "source object flags" jobs, rebuilt when stale, compiled in parallel.
: >"$O/jobs.txt"
objname() { echo "$1" | sed 's|^engine/||; s|\.cpp$||; s|/|__|g'; }
job() {  # source object flags...
  src=$1; obj=$2; shift 2
  if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ "$0" -nt "$obj" ] ||
     [ -n "$(find engine "$H" -name '*.h' -newer "$obj" -print -quit)" ]; then
    echo "$src $obj $*" >>"$O/jobs.txt"
  fi
}
ENGINE_OBJS=
while read -r src; do
  obj="$O/obj/$(objname "$src").o"
  ENGINE_OBJS="$ENGINE_OBJS $obj"
  job "$src" "$obj" $WARN -Dpoll=traced_poll
done <"$O/sources.txt"
MODE_SRC=$(grep '/mode\.cpp$' "$O/sources.txt")
HUBLOG_OBJ="$O/obj/$(objname "$(grep '/hub_log\.cpp$' "$O/sources.txt")").o"
MODE_OBJ="$O/obj/$(objname "$MODE_SRC").o"
job "$MODE_SRC" "$O/mode_fast.o" $WARN -Dpoll=traced_poll -DMODE_TEST_FAST
# The fake TDLib (fake_client.cpp and its groups, fake_<group>.cpp) and fake_https.cpp: every fake_*.cpp, or HARNESS_FAKES (names
# without .cpp) while a group is being written.
FAKES=${HARNESS_FAKES:-$(basename -a $H/fake_*.cpp | sed 's/\.cpp$//')}
HARNESS_OBJS="$O/obj/harness_phone_stubs.o $O/obj/harness_poll_trace.o"
for s in $FAKES; do HARNESS_OBJS="$HARNESS_OBJS $O/obj/harness_$s.o"; done
for s in $FAKES phone_stubs poll_trace hub_fail; do job "$H/$s.cpp" "$O/obj/harness_$s.o" $WARN; done

if [ -s "$O/jobs.txt" ]; then
  echo "build.sh: compiling $(wc -l <"$O/jobs.txt" | tr -d ' ') files"
  # shellcheck disable=SC2086
  xargs -P "$(sysctl -n hw.ncpu)" -L 1 sh -c 'src=$0; obj=$1; shift; '"$CXX $INC"' "$@" -c "$src" -o "$obj" || { echo "FAILED: $src" >&2; exit 255; }' <"$O/jobs.txt"
fi

# shellcheck disable=SC2086
{
  clang++ $EXTRA $ENGINE_OBJS $HARNESS_OBJS -o "$O/tengramd_host" $LIBS
  clang++ $EXTRA $(echo $ENGINE_OBJS | tr ' ' '\n' | grep -v "^$MODE_OBJ\$") "$O/mode_fast.o" $HARNESS_OBJS -o "$O/tengramd_fast" $LIBS
  clang++ $EXTRA $(echo $ENGINE_OBJS | tr ' ' '\n' | grep -v "^$HUBLOG_OBJ\$") "$O/obj/harness_hub_fail.o" $HARNESS_OBJS -o "$O/tengramd_nohub" $LIBS
  # dbq is one more program from tests/: its own object, no engine.
  clang++ -std=c++20 -O1 -g $WARN $INC tests/dbq.cpp -o "$O/dbq_host" $LIBS
}
echo "build.sh: built $O/tengramd_host tengramd_fast tengramd_nohub dbq_host"
