# wsdisplay: NextBSD's screen as a GStreamer source (wsdisplaysrc) and a
# device (wsdisplaydeviceprovider), from WindowServer's capture streams. WebKit
# uses it for screen sharing (getDisplayMedia); see gstwsdisplaysrc.c.
wsclient = cc.find_library('WindowServerClient', required : get_option('wsdisplay'),
  has_headers : ['WindowServer/WSClient.h'])
if wsclient.found() and gstvideo.found()
  shared_module('gstwsdisplay', 'gstwsdisplaysrc.c',
    dependencies : [gst, gstbase, gstvideo, wsclient],
    c_args : ['-DPACKAGE="gst-wsdisplay"'],
    install : true,
    install_dir : plugindir)
  built += 'wsdisplay'
elif get_option('wsdisplay').enabled()
  error('wsdisplay needs gstreamer-video-1.0')
endif
