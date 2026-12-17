#!/bin/sh
# Copyright (C) 2026 Joseph Maloney
# SPDX-License-Identifier: BSD-2-Clause
#
# target.sh: print this system's target (targets/<target>), or nothing if
# it has no plugins of its own.
# PLUGINS_TARGET names one outright (another architecture's, for NextBSD
# Software.app's universal installs).
if [ -n "${PLUGINS_TARGET:-}" ]; then
	[ -f "$(dirname "$0")/../targets/$PLUGINS_TARGET/plugins.list" ] || {
		echo "gstreamer-plugins: no target $PLUGINS_TARGET (see targets/)" >&2; exit 1; }
	echo "$PLUGINS_TARGET"
	exit 0
fi
case $(uname -s) in
NextBSD) os=nextbsd ;;
*) exit 0 ;;
esac
case $(uname -m) in
amd64|x86_64) arch=amd64 ;;
arm64|aarch64) arch=arm64 ;;
*) exit 0 ;;
esac
[ -f "$(dirname "$0")/../targets/$os-$arch/plugins.list" ] && echo "$os-$arch"
exit 0
