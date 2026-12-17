#!/bin/sh
# Copyright (C) 2026 Joseph Maloney
# SPDX-License-Identifier: BSD-2-Clause
#
# uninstall.sh <folder> (gmake uninstall): remove the plugins PLUGINS-INFO
# there names, and the folder if that empties it.
set -eu
dest=${1:?usage: uninstall.sh <folder>}
[ -f "$dest/PLUGINS-INFO" ] || { echo "gstreamer-plugins: none installed in $dest" >&2; exit 0; }
for p in $(sed -n 's/^PLUGINS=//p' "$dest/PLUGINS-INFO"); do
	rm -f "$dest/libgst$p.so"
done
rm -f "$dest/PLUGINS-INFO"
rmdir "$dest" 2>/dev/null || :
