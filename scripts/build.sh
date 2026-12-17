#!/bin/sh
# Copyright (C) 2026 Joseph Maloney
# SPDX-License-Identifier: BSD-2-Clause
#
# build.sh <target>: cross-build the plugins targets/<target>/plugins.list
# names, check them, and pack out/gstreamer-plugins-<target>.tar.zst (the
# plugins, flat, as they go in Library/WebKit/GStreamer) with its .sha256.
#
# The GStreamer they build against is webkit-runtime's for the target's
# preset, in its sysroot: the one the engine SDK carries, so a plugin always
# matches the GStreamer that loads it. A NextBSD target also stages NextBSD's
# client libraries (WindowServer's, camerad's) from NextBSD's releases.
#
# Needs: clang and lld (19), meson, ninja, pkg-config, curl, zstd, tar.
# Variables: OUTROOT (default out/), RUNTIME_RELEASES, NEXTBSD_RELEASES.

set -eu

die() { echo "build: $*" >&2; exit 1; }
say() { echo "build: $*" >&2; }

root=$(cd "$(dirname "$0")/.." && pwd)
target=${1:?usage: build.sh <target>}
tdir=$root/targets/$target
[ -f "$tdir/target.env" ] || die "no target $target (see targets/)"
# shellcheck disable=SC1091
. "$tdir/target.env"
: "${ARCH:?} ${TRIPLE:?} ${SYSROOT_NAME:?} ${RUNTIME_PRESET:?}"
for t in clang ld.lld meson ninja pkg-config curl zstd tar sha256sum; do
	command -v "$t" >/dev/null 2>&1 || die "needs $t"
done

out=${OUTROOT:-$root/out}
dl=$out/downloads
mkdir -p "$dl"
rbase=${RUNTIME_RELEASES:-https://github.com/webkit-on-gnustep/webkit-runtime/releases/download}
nbase=${NEXTBSD_RELEASES:-https://github.com/nextbsd}

# fetch <url-dir> <file>: download <file> and its .sha256 and check them;
# prints the checksum.
fetch() {
	curl -fsSL -o "$dl/$2.sha256.new" "$1/$2.sha256" || die "download failed: $1/$2.sha256"
	want=$(cut -d' ' -f1 <"$dl/$2.sha256.new")
	if [ ! -f "$dl/$2" ] || [ "$(sha256sum "$dl/$2" | cut -d' ' -f1)" != "$want" ]; then
		say "downloading $2"
		curl -fsSL -o "$dl/$2.part" "$1/$2" || die "download failed: $1/$2"
		[ "$(sha256sum "$dl/$2.part" | cut -d' ' -f1)" = "$want" ] || die "$2 doesn't match its .sha256"
		mv "$dl/$2.part" "$dl/$2"
	fi
	mv "$dl/$2.sha256.new" "$dl/$2.sha256"
	echo "$want"
}

# The build root: the sysroot, with the runtime at /opt/webkit-runtime.
ssum=$(fetch "$rbase/sysroots" "sysroot-$SYSROOT_NAME.tar.zst")
rsum=$(fetch "$rbase/runtime" "runtime-$RUNTIME_PRESET.tar.zst")
prefix=/opt/webkit-runtime
sysroot=$out/roots/$target-$(echo "$ssum" | cut -c1-12)-$(echo "$rsum" | cut -c1-12)
if [ ! -d "$sysroot$prefix/lib" ]; then
	say "unpacking the sysroot and runtime"
	tmp=$out/roots/.unpack-$$
	mkdir -p "$tmp/sysroot" "$tmp/runtime"
	zstd -dc <"$dl/sysroot-$SYSROOT_NAME.tar.zst" | tar -C "$tmp/sysroot" -xf -
	zstd -dc <"$dl/runtime-$RUNTIME_PRESET.tar.zst" | tar -C "$tmp/runtime" -xf -
	[ -d "$tmp/runtime$prefix/lib/pkgconfig" ] || die "the runtime archive has no $prefix/lib/pkgconfig"
	mkdir -p "$tmp/sysroot/opt"
	mv "$tmp/runtime$prefix" "$tmp/sysroot$prefix"
	mv "$tmp/sysroot" "$sysroot"
	mv "$tmp/runtime" "$out/roots/.runtime-rest-$$"
fi

# NextBSD's client libraries, only their headers and libraries (no .pc
# files, which name NextBSD's own folders).
if [ "${OS:-}" = nextbsd ]; then
	for spec in nextbsd-desktop:./usr/include/WindowServer:./usr/lib/libWindowServerClient.so:./usr/lib/libWindowServerClient.so.1 \
	    nextbsd-userland:./usr/include/CameraClient:./usr/lib/system/libCameraClient.so:./usr/lib/system/libCameraClient.so.1; do
		repo=${spec%%:*} members=$(echo "${spec#*:}" | tr ':' ' ')
		f=$repo-$NEXTBSD_ARCH.tar.gz
		if [ ! -f "$dl/$f" ]; then
			say "downloading $f"
			curl -fsSL -o "$dl/$f.part" "$nbase/$repo/releases/download/continuous/$f" || die "download failed: $f"
			mv "$dl/$f.part" "$dl/$f"
		fi
		# shellcheck disable=SC2086
		tar -C "$sysroot" -xzf "$dl/$f" $members || die "$f lacks $members"
		say "staged from $repo: $members"
	done
fi

# Meson's cross file.
b=$out/build/$target
[ ! -e "$b" ] || mv "$b" "$out/build/.old-$target-$$"
mkdir -p "$b"
# The runtime's .pc files, then FreeBSD's (libdata), as the runtime's own builds use.
# Where the plugins find the runtime's GStreamer and GLib when GStreamer loads
# them (its plugin scanner has nothing else on its search path): installed in
# <domain>/Library/WebKit/GStreamer, the engine's runtime is in the same
# domain's Library/Libraries/wpe-webkit-2.0/runtime; then the target's other
# domains (RUNTIME_DOMAINS: their Libraries folders), for an engine installed
# in another domain.
# With RUNTIME_ARCH_DIR (the target's <cpu>-<os>/<combo>), the same again
# for plugins and an engine installed per architecture (NextBSD Software.app's
# universal installs): plugins in Library/WebKit/GStreamer/<cpu>-<os>, the
# engine in Library/Libraries/<RUNTIME_ARCH_DIR>.
runpath='$ORIGIN/../../Libraries/wpe-webkit-2.0/runtime'
[ -z "${RUNTIME_ARCH_DIR:-}" ] || runpath="$runpath:\$ORIGIN/../../../Libraries/$RUNTIME_ARCH_DIR/wpe-webkit-2.0/runtime"
for d in ${RUNTIME_DOMAINS:-}; do
	runpath="$runpath:$d/wpe-webkit-2.0/runtime"
	[ -z "${RUNTIME_ARCH_DIR:-}" ] || runpath="$runpath:$d/$RUNTIME_ARCH_DIR/wpe-webkit-2.0/runtime"
done

pc=$sysroot$prefix/lib/pkgconfig:$sysroot$prefix/share/pkgconfig:$sysroot/usr/libdata/pkgconfig:$sysroot/usr/local/libdata/pkgconfig
cat >"$b/cross.ini" <<EOC
[binaries]
c = ['clang', '--target=$TRIPLE', '--sysroot=$sysroot']
ar = 'llvm-ar'
strip = 'llvm-strip'
pkg-config = 'pkg-config'

[built-in options]
c_args = ['-fPIC', '-fvisibility=hidden', '-idirafter', '$sysroot/usr/local/include']
# NextBSD's client libraries need system libraries the FreeBSD sysroot doesn't
# have; they're there on NextBSD.
c_link_args = ['-fuse-ld=lld', '-L$sysroot/usr/local/lib', '-Wl,-rpath-link,$sysroot/usr/local/lib', '-Wl,--allow-shlib-undefined', '-Wl,-rpath,$runpath']

[properties]
sys_root = '$sysroot'
pkg_config_libdir = '$pc'

[host_machine]
system = 'freebsd'
cpu_family = '$(case $ARCH in amd64) echo x86_64 ;; arm64) echo aarch64 ;; esac)'
cpu = '$(case $ARCH in amd64) echo x86_64 ;; arm64) echo aarch64 ;; esac)'
endian = 'little'
EOC

# Exactly the listed plugins.
want=$(sed 's/#.*//' "$tdir/plugins.list" | awk 'NF { print $1 }')
opts=
for p in wsdisplay camerad audiod; do
	if echo "$want" | grep -qx "$p"; then opts="$opts -D$p=enabled"; else opts="$opts -D$p=disabled"; fi
done
stage=$b/stage
# shellcheck disable=SC2086
PKG_CONFIG_SYSROOT_DIR=$sysroot PKG_CONFIG_LIBDIR=$pc \
	meson setup "$b/obj" "$root" --cross-file "$b/cross.ini" --prefix / --buildtype release $opts
ninja -C "$b/obj"
DESTDIR=$stage meson install -C "$b/obj" --no-rebuild

# Checks: each listed plugin is there, for this machine, with its plugin
# description exported, finding the runtime (its RUNPATH), needing only the runtime's GStreamer and GLib, the
# OS and the service library it's for.
case $ARCH in amd64) machine='X86-64' ;; arm64) machine='AArch64' ;; esac
readelf=$(command -v llvm-readelf || command -v readelf)
failed=0
for p in $want; do
	so=$stage/gstreamer-1.0/libgst$p.so
	[ -f "$so" ] || { echo "build: FAIL: $p wasn't built"; failed=1; continue; }
	"$readelf" -h "$so" | grep -q "Machine:.*$machine" || { echo "build: FAIL: libgst$p.so isn't for $machine"; failed=1; }
	"$readelf" --dyn-syms -W "$so" | grep -q " gst_plugin_${p}_get_desc$" ||
		{ echo "build: FAIL: libgst$p.so doesn't export gst_plugin_${p}_get_desc"; failed=1; }
	rp=$("$readelf" -d "$so" | sed -n 's/.*(RUNPATH).*\[\(.*\)\]/\1/p')
	[ "$rp" = "$runpath" ] || { echo "build: FAIL: libgst$p.so's RUNPATH is '$rp', not '$runpath'"; failed=1; }
	for n in $("$readelf" -d "$so" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p'); do
		case $n in
		libgst*-1.0.so.0|libglib-2.0.so.0|libgobject-2.0.so.0|libgio-2.0.so.0|libgmodule-2.0.so.0) ;;	# the runtime's
		libc.so.7|libm.so.5|libthr.so.3) ;;	# the OS
		libWindowServerClient.so.1|libCameraClient.so.1) ;;	# NextBSD's services
		*) echo "build: FAIL: libgst$p.so needs $n"; failed=1 ;;
		esac
	done
	echo "build: libgst$p.so: $("$readelf" -d "$so" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | tr '\n' ' ')"
done
[ "$failed" = 0 ] || die "checks failed"

# The archive: the plugins, flat, and what they were built from.
mkdir -p "$out/archives"
{
	echo "TARGET=$target"
	echo "PLUGINS=$(echo $want)"
	echo "RUNTIME=runtime-$RUNTIME_PRESET $rsum"
	echo "SYSROOT=sysroot-$SYSROOT_NAME $ssum"
	echo "COMMIT=$(git -c safe.directory="$root" -C "$root" rev-parse HEAD 2>/dev/null || echo "${GITHUB_SHA:-unknown}")"
} >"$stage/gstreamer-1.0/PLUGINS-INFO"
name=gstreamer-plugins-$target.tar.zst
tar -C "$stage/gstreamer-1.0" -cf - . | zstd -q -19 >"$out/archives/$name"
(cd "$out/archives" && sha256sum "$name" >"$name.sha256")
say "packed $out/archives/$name: $(echo $want)"
