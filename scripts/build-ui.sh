#!/bin/sh
# Builds the Cascades UI, build/ui/app/libtengram.so, in the Native SDK image: fetches what is not in git, checks that
# Qt 4.8 parses every QML and JS file, turns the translations into .qm files, then qmake and make. No engine, no package.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
IMAGE=${BB10_NDK_IMAGE:-yamsergey/bb10-ndk:0.6}
"$ROOT/scripts/fetch-emoji.sh"
"$ROOT/scripts/fetch-qrcodegen.sh"
"$ROOT/scripts/fetch-omxil.sh"
"$ROOT/scripts/fetch-libwebp.sh"
"$ROOT/scripts/fetch-qtsqlcipher.sh"
# build/prefix/lib/libtgs.so, which the UI links.
"$ROOT/scripts/build-tgs.sh" >/dev/null
# Two functions of one name on a page's root object parse, then the phone refuses the whole page ("Duplicate method
# name"); lupdate doesn't see it.
dups=$(for f in "$ROOT"/app/assets/*.qml; do
	sed -n 's/^    function \([A-Za-z0-9_]*\)(.*/\1/p' "$f" | sort | uniq -d | sed "s|^|$(basename "$f"): |"
done)
if [ -n "$dups" ]; then
	echo "build-ui.sh: a function defined twice on a page's root object:" >&2
	echo "$dups" >&2
	exit 1
fi
docker run --rm -v "$ROOT:/src" -w /src "$IMAGE" bash -c '
	source /root/bbndk/bbndk-env_10_3_1_995.sh >/dev/null
	set -eu
	mkdir -p build/ui app/assets/translations
	# lupdate parses QML with Qt 4.8, as the phone does; the Qt 6 lint lets through syntax that fails a whole page there.
	if lupdate app/assets/*.qml app/assets/*.js -ts /tmp/qml-check.ts 2>&1 | grep -A2 "error:"; then
		echo "build-ui.sh: QML that Qt 4.8 cannot parse" >&2
		exit 1
	fi
	for ts in app/translations/tengram_*.ts; do
		lrelease "$ts" -qm "app/assets/translations/$(basename "$ts" .ts).qm" >/dev/null
	done
	(cd build/ui && qmake -spec blackberry-armv7le-qcc CONFIG+=device ../../app/tengram.pro >/dev/null &&
		make -j"$(nproc)")
'
