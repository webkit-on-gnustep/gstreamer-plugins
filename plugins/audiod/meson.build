# audiod: NextBSD's sound devices for WebKit (audioddeviceprovider) and an
# output that can change device mid-call (audiodsink), through audiod's OSS
# mixer and its /var/run/audiod.plist; see gstaudiod.c.
audiod_ok = get_option('audiod').allowed() and gstaudio.found() and \
  cc.has_header('sys/soundcard.h')
if audiod_ok
  shared_module('gstaudiod', 'gstaudiod.c',
    dependencies : [gst, gstbase, gstaudio],
    c_args : ['-DPACKAGE="gst-audiod"'],
    install : true,
    install_dir : plugindir)
  built += 'audiod'
elif get_option('audiod').enabled()
  error('audiod needs gstreamer-audio-1.0 and sys/soundcard.h (OSS)')
endif
