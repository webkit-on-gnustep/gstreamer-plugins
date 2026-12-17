# gstreamer-plugins

GStreamer plugins a system adds for WebKit, so pages can share the screen,
use cameras and choose sound devices through that system's own services.
The [engine SDK](https://github.com/webkit-on-gnustep/webkit-engine) stays
the same everywhere; these live beside it.

Each plugin talks to one service and is built only where that service's
client library is:

| Plugin | Service | Gives WebKit | Targets |
|---|---|---|---|
| [`wsdisplay`](plugins/wsdisplay) | NextBSD's WindowServer (`libWindowServerClient`) | screen sharing (`getDisplayMedia`): `wsdisplaysrc`, `wsdisplaydeviceprovider` | nextbsd |
| [`camerad`](plugins/camerad) | NextBSD's camerad (`libCameraClient`) | cameras (`getUserMedia`): `camerasrc`, `cameradeviceprovider` | nextbsd |
| [`audiod`](plugins/audiod) | NextBSD's audiod (OSS, `/var/run/audiod.plist`) | sound devices named as in Sound, the default first; an output that can change mid-call and keeps live sound in step with audiod's mixer: `audioddeviceprovider`, `audiodsink` | nextbsd |

`wsdisplay` and `camerad` came from
[nextbsd-webkit-support](https://github.com/nextbsd/nextbsd-webkit-support)
with their history; `audiod` does what that repository's gst-plugins-good
patch did, as a plugin of its own.

Systems without plugins here (stock FreeBSD, Linux) need none: WebKit uses
GStreamer's own (OSS or ALSA sound, V4L2 cameras, and the desktop portal for
screen sharing on Linux).

## Installing

Like any GNUstep package, into a domain, next to the engine SDK and
WebKit.framework:

```sh
. /System/Library/Makefiles/GNUstep.sh   # where your layout puts it
gmake                                    # downloads this system's plugins and checks them
gmake install                            # into <domain>/Library/WebKit/GStreamer (LOCAL by default)
```

`GNUSTEP_INSTALLATION_DOMAIN=USER` (or `NETWORK`, `SYSTEM`) picks another
domain; `gmake uninstall` takes them out again. WebKit.framework puts each
domain's `Library/WebKit/GStreamer` on GStreamer's plugin path, so the
plugins are found whichever domain they're in, and an SDK update never
removes them. On a system with no plugins of its own, `gmake` says so and
installs nothing.

## Building

[`scripts/build.sh <target>`](scripts/build.sh) cross-builds on Linux
(clang, lld, meson, ninja) against
[webkit-runtime](https://github.com/webkit-on-gnustep/webkit-runtime)'s
sysroot and runtime for the target, the GStreamer the engine SDK carries, so
a plugin always matches the GStreamer that loads it. A NextBSD target also
takes WindowServer's and camerad's client libraries from NextBSD's releases.

`targets/<target>/plugins.list` is the contract: the build enables exactly
those plugins and fails if one doesn't build, or needs anything but the
runtime's GStreamer and GLib, the OS and its service. CI builds every
target on pull requests and publishes `gstreamer-plugins-<target>.tar.zst`
to the `continuous` release from `main`.

`tests/load-plugins` and `tests/play-check` (built with the plugins, not
installed) check them on the target with the SDK's GStreamer: what each
plugin registers and the devices it finds, and live playback through
`audiodsink` with a change of device mid-stream.

## License

BSD 2-Clause. See [LICENSE](LICENSE).
