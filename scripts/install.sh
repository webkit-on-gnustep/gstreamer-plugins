#!/bin/sh
# Copyright (C) 2026 Joseph Maloney
# SPDX-License-Identifier: BSD-2-Clause
#
# install.sh <folder> (gmake install): copy the staged plugins into the
# domain's Library/WebKit/GStreamer, and list them in .installed there for
# uninstall.sh.
set -eu
: "${STAGE:?}"
dest=${1:?usage: install.sh <folder>}
set -- "$STAGE"/libgst*.so
[ -f "$1" ] || { echo "gstreamer-plugins: nothing to install for this system" >&2; exit 0; }
mkdir -p "$dest"
for f in "$@"; do
	install -m 0644 "$f" "$dest/$(basename "$f")"
	echo "gstreamer-plugins: installed $dest/$(basename "$f")" >&2
done
install -m 0644 "$STAGE/PLUGINS-INFO" "$dest/PLUGINS-INFO"
