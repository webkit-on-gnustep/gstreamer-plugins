# camerad: NextBSD's cameras as a GStreamer source (camerasrc) and devices
# (cameradeviceprovider), from camerad (nextbsd/nextbsd#657). WebKit finds
# cameras through it for getUserMedia; see gstcamerasrc.c.
#
# libCameraClient, from nextbsd-userland, is in /usr/lib/system. Its .pc
# file adds an rpath for programs; rtld searches /usr/lib/system anyway and a
# plugin carries none, so the library is found here directly.
cameraclient = cc.find_library('CameraClient', required : get_option('camerad'),
  dirs : [sysroot + '/usr/lib/system'],
  has_headers : ['CameraClient/CameraClient.h'])
if cameraclient.found() and gstvideo.found()
  camerad_args = ['-DPACKAGE="gst-camerad"']
  # camera_running_mode() came after the first libCameraClient: without it a
  # camera another program runs in some other mode only shows up as "busy".
  if cc.has_function('camera_running_mode', dependencies : cameraclient,
      prefix : '#include <CameraClient/CameraClient.h>')
    camerad_args += '-DHAVE_CAMERA_RUNNING_MODE'
  endif
  shared_module('gstcamerad', 'gstcamerasrc.c',
    dependencies : [gst, gstbase, gstvideo, cameraclient],
    c_args : camerad_args,
    install : true,
    install_dir : plugindir)
  built += 'camerad'
elif get_option('camerad').enabled()
  error('camerad needs gstreamer-video-1.0')
endif
