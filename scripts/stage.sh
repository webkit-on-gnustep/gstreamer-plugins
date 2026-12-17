#!/bin/sh
# Copyright (C) 2026 Joseph Maloney
# SPDX-License-Identifier: BSD-2-Clause
#
# stage.sh (gmake): download this system's plugins from the release (or take
# PLUGINS=path.tar.zst), check them against their .sha256, and unpack them
# into STAGE. What's already staged for this system is kept (gmake install
# runs this again); gmake clean starts over. Nothing for a system without
# plugins of its own.
set -eu
die() { echo "gstreamer-plugins: $*" >&2; exit 1; }
say() { echo "gstreamer-plugins: $*" >&2; }

root=$(cd "$(dirname "$0")/.." && pwd)
: "${STAGE:?}"
target=$("$root/scripts/target.sh")
if [ -z "$target" ]; then
	say "$(uname -s) $(uname -m) has no plugins of its own; nothing to do (WebKit works without them)"
	exec mkdir -p "$STAGE"
fi
name=gstreamer-plugins-$target.tar.zst
if [ -z "${PLUGINS:-}" ] && [ -f "$STAGE/PLUGINS-INFO" ] &&
    [ "$(sed -n 's/^TARGET=//p' "$STAGE/PLUGINS-INFO")" = "$target" ]; then
	say "already staged for $target: $(sed -n 's/^PLUGINS=//p' "$STAGE/PLUGINS-INFO")"
	exit 0
fi
dl=$root/obj/downloads
mkdir -p "$dl"
if [ -n "${PLUGINS:-}" ]; then
	archive=$PLUGINS
	[ -f "$archive" ] || die "no $archive"
else
	base=https://github.com/webkit-on-gnustep/gstreamer-plugins/releases/download/${PLUGINS_RELEASE:-continuous}
	download() {
		if command -v fetch >/dev/null 2>&1; then fetch -q -o "$2" "$1"; else curl -fsSL -o "$2" "$1"; fi
	}
	download "$base/$name.sha256" "$dl/$name.sha256" || die "can't download $base/$name.sha256"
	download "$base/$name" "$dl/$name" || die "can't download $base/$name"
	want=$(cut -d' ' -f1 <"$dl/$name.sha256")
	have=$(sha256 -q "$dl/$name" 2>/dev/null || sha256sum "$dl/$name" | cut -d' ' -f1)
	[ "$want" = "$have" ] || die "$name doesn't match its .sha256"
	archive=$dl/$name
fi
[ ! -e "$STAGE" ] || mv "$STAGE" "$STAGE.old.$$"
mkdir -p "$STAGE"
zstd -dc <"$archive" | tar -C "$STAGE" -xf -
for p in $(sed -n 's/^PLUGINS=//p' "$STAGE/PLUGINS-INFO"); do
	[ -f "$STAGE/libgst$p.so" ] || die "$name lacks libgst$p.so"
done
say "staged for $target: $(sed -n 's/^PLUGINS=//p' "$STAGE/PLUGINS-INFO")"
