# Copyright (C) 2026 Joseph Maloney
# SPDX-License-Identifier: BSD-2-Clause
#
# GStreamer plugins a system adds for WebKit: each talks to one service of
# that system (its display server, camera service or sound server) and is a
# feature option, on where that service's client library is found. They
# install into one folder (Library/WebKit/GStreamer in a GNUstep domain),
# which WebKit.framework puts on GStreamer's plugin path. See README.md.
project('gstreamer-plugins', 'c', version : '1.0', license : 'BSD-2-Clause',
  meson_version : '>= 0.60')

gst = dependency('gstreamer-1.0', version : '>= 1.20')
gstbase = dependency('gstreamer-base-1.0')
gstvideo = dependency('gstreamer-video-1.0', required : false)
gstaudio = dependency('gstreamer-audio-1.0', required : false)
cc = meson.get_compiler('c')
sysroot = meson.get_external_property('sys_root', '')
plugindir = get_option('plugindir')

built = []
subdir('plugins/wsdisplay')
subdir('plugins/camerad')
subdir('plugins/audiod')
summary('plugins', built.length() > 0 ? built : ['none'])

# A tool to check the plugins on the target (not installed): tests/load-plugins.c.
executable('load-plugins', 'tests/load-plugins.c', dependencies : [gst], install : false)
executable('play-check', 'tests/play-check.c', dependencies : [gst], install : false)
