#!/usr/bin/env bash
set -euo pipefail

build_dir="${1:?build directory is required}"
arch="${2:?architecture is required}"

exe="$(find "$build_dir/install" -type f -iname 'mgba.exe' -print -quit)"
if [ -z "$exe" ]; then
	echo "Could not find the installed Qt executable" >&2
	exit 1
fi
exe_name="$(basename "$exe")"
runtime="$(dirname "$exe")"

rm -rf package
mkdir -p package
cp -a "$runtime"/. package/
rm -rf package/include package/lib
find package -maxdepth 1 -type f -name '*.a' -delete

if [ ! -f package/mgba-sdl.exe ]; then
	echo "The SDL frontend was not installed" >&2
	exit 1
fi

# Older trees name the helper updater-stub; the Windows distribution calls it updater.exe.
if [ ! -f package/updater.exe ]; then
	updater="$(find "$build_dir" -type f -iname 'updater-stub.exe' -print -quit || true)"
	if [ -n "$updater" ]; then
		cp "$updater" package/updater.exe
	fi
fi

touch package/portable.ini

if find package -type f -iname '*.dll' -print -quit | grep -q .; then
	echo "The official build unexpectedly produced bundled DLLs" >&2
	find package -type f -iname '*.dll' >&2
	exit 1
fi

if [ ! -f "package/$exe_name" ]; then
	echo "The Qt executable is missing from the assembled package" >&2
	exit 1
fi
description="$(file -b "package/$exe_name")"
echo "$description"
if [ "$arch" = "win64" ]; then
	if ! grep -Eq 'PE32\+ executable.*x86-64' <<<"$description"; then
		echo "Expected a 64-bit x86-64 executable" >&2
		exit 1
	fi
else
	if ! grep -Eq 'PE32 executable.*(Intel 80386|Intel i386)' <<<"$description"; then
		echo "Expected a 32-bit x86 executable" >&2
		exit 1
	fi
fi

{
	echo "Branch: ${GITHUB_REF_NAME:-unknown}"
	echo "Commit: ${GITHUB_SHA:-unknown}"
	echo "Architecture: $arch"
	echo "Toolchain: official mGBA Windows static build image"
	echo "Built: $(date -u '+%Y-%m-%dT%H:%M:%SZ')"
} > package/BUILD-INFO.txt

find package -maxdepth 2 -type f -printf '%P\n' | sort
