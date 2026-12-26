#!/bin/sh
# Builds the unsigned build/tengram.bar: engine, UI, the root addons (../rlimit-patch, ../camlog-patch,
# ../contacts-patch) and the tg-install-patcher helper.
# Each package takes the next id from build/buildid.txt: the installer keeps the old app when Package-Version is the same.
# TG_API_ID and TG_API_HASH come from the environment, else from .tg-keys at the repo's root.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
IMAGE=${BB10_NDK_IMAGE:-yamsergey/bb10-ndk:0.6}
if [ -f "$ROOT/.tg-keys" ]; then
	: "${TG_API_ID:=$(sed -n 's/^TG_API_ID=//p' "$ROOT/.tg-keys")}"
	: "${TG_API_HASH:=$(sed -n 's/^TG_API_HASH=//p' "$ROOT/.tg-keys")}"
	export TG_API_ID TG_API_HASH
fi
if [ -z "${TG_API_ID-}" ] || [ -z "${TG_API_HASH-}" ]; then
	echo "build-app.sh: set TG_API_ID and TG_API_HASH (my.telegram.org)" >&2
	exit 2
fi
"$ROOT/engine/build.sh" >/dev/null
"$ROOT/scripts/build-ui.sh" >/dev/null
# The docker mount below covers only this project, so the root addons' zips have to be real copies.
for addon in rlimit-patch/build/headless-mem.zip camlog-patch/build/camera-log.zip contacts-patch/build/contact-rows.zip; do
	patch=$ROOT/../${addon%%/*}
	if [ ! -x "$patch/build.sh" ]; then
		echo "build-app.sh: ../${addon%%/*} is missing: the package bundles its ${addon##*/}" >&2
		exit 2
	fi
	"$patch/build.sh" >/dev/null
	cp "$ROOT/../$addon" "$ROOT/build/${addon##*/}"
done
[ -f "$ROOT/build/buildid.txt" ] || echo 1 >"$ROOT/build/buildid.txt"
docker run --rm -v "$ROOT:/src" -w /src "$IMAGE" bash -c '
	source /root/bbndk/bbndk-env_10_3_1_995.sh >/dev/null
	set -eu
	mkdir -p build/ui
	qcc -Vgcc_ntoarmv7le -O2 -o build/ui/tg-install-patcher app/helper/tg-install-patcher.c
	cd app && blackberry-nativepackager -package ../build/tengram.bar -buildIdFile ../build/buildid.txt \
		bar-descriptor.xml -configuration Device-Release
	rm -f assets/.assets.index
'
unzip -p "$ROOT/build/tengram.bar" META-INF/MANIFEST.MF | grep -E '^Package-(Id|Version):'
