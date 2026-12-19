/*
 * Copyright (C) 2026 Joseph Maloney
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * audiod: NextBSD's sound for WebKit, through audiod, NextBSD's sound
 * server. audiod plays /dev/dsp (its mixer) through the output chosen in
 * Sound and records it from the input chosen there, and says which those
 * are in /var/run/audiod.plist.
 *
 * audioddeviceprovider lists audiod's /dev/dsp first, as the default, under
 * the name of the device it plays to or records from, and every other sound
 * device under the name audiod and Sound give it (" #2" and on when several
 * share one, as a graphics card's HDMI outputs do). Each has a node.name,
 * which WebKit makes its device id from. It hides GStreamer's own OSS
 * providers, which would list the same devices again under other names.
 *
 * audiodsink plays to an OSS device (audiod's /dev/dsp by default):
 *   - its device can change while it plays, so a page's choice of speaker
 *     takes effect in the middle of a call;
 *   - it keeps live sound in step with audiod's mixer: virtual_oss takes
 *     about three times the buffer it reports before a write blocks, so the
 *     ring buffer would run that far ahead of the clock and a call's samples
 *     land where it has already been (silence). Before a write that would
 *     put more in the device than it reported, the sink waits until the
 *     moment it fits, worked out from the device's delay and rate; a flush
 *     or stop ends the wait at once.
 *
 * Recording uses GStreamer's own osssrc, which needs nothing of this.
 *
 *   gst-launch-1.0 audiotestsrc ! audiodsink
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif
#ifndef PACKAGE
#define PACKAGE "gst-audiod"
#endif

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <gst/gst.h>
#include <gst/audio/audio.h>
#include <gst/audio/gstaudiosink.h>

#define AUDIOD_STATE "/var/run/audiod.plist"
#define AUDIOD_DSP "/dev/dsp"

GST_DEBUG_CATEGORY_STATIC (audiod_debug);
#define GST_CAT_DEFAULT audiod_debug

#define AUDIOD_CAPS \
  "audio/x-raw, format = (string) { S32LE, S16LE }, " \
  "layout = (string) interleaved, rate = (int) [ 8000, 192000 ], " \
  "channels = (int) [ 1, 8 ]"

/* ---- audiod's state ----------------------------------------------------- */

/* The string for key in audiod's state (an XML property list of strings, as
 * audiod writes it), or NULL. */
static gchar *
audiod_string (const gchar * state, const gchar * key)
{
  static const gchar *escapes[][2] = {
    {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"},
    {"&amp;", "&"}
  };
  gchar *tag, *value, **parts;
  const gchar *p, *end;
  guint i;

  if (state == NULL)
    return NULL;
  tag = g_strdup_printf ("<key>%s</key>", key);
  p = strstr (state, tag);
  if (p != NULL)
    p += strlen (tag);
  g_free (tag);
  if (p == NULL)
    return NULL;
  while (g_ascii_isspace (*p))
    p++;
  if (!g_str_has_prefix (p, "<string>"))
    return NULL;
  p += strlen ("<string>");
  if ((end = strstr (p, "</string>")) == NULL || end == p)
    return NULL;
  value = g_strndup (p, end - p);
  for (i = 0; i < G_N_ELEMENTS (escapes); i++) {
    parts = g_strsplit (value, escapes[i][0], -1);
    g_free (value);
    value = g_strjoinv (escapes[i][1], parts);
    g_strfreev (parts);
  }
  return value;
}

/* ---- the device --------------------------------------------------------- */

#define GST_TYPE_AUDIOD_DEVICE (gst_audiod_device_get_type ())
G_DECLARE_FINAL_TYPE (GstAudiodDevice, gst_audiod_device, GST, AUDIOD_DEVICE,
    GstDevice);

struct _GstAudiodDevice
{
  GstDevice parent;
  gchar *path;
  gboolean sink;
};

G_DEFINE_TYPE (GstAudiodDevice, gst_audiod_device, GST_TYPE_DEVICE);

static GstElement *
gst_audiod_device_create_element (GstDevice * device, const gchar * name)
{
  GstAudiodDevice *self = GST_AUDIOD_DEVICE (device);
  GstElement *element;

  element = gst_element_factory_make (self->sink ? "audiodsink" : "osssrc", name);
  if (element != NULL)
    g_object_set (element, "device", self->path, NULL);
  return element;
}

static gboolean
gst_audiod_device_reconfigure_element (GstDevice * device, GstElement * element)
{
  g_object_set (element, "device", GST_AUDIOD_DEVICE (device)->path, NULL);
  return TRUE;
}

static void
gst_audiod_device_finalize (GObject * object)
{
  g_free (GST_AUDIOD_DEVICE (object)->path);
  G_OBJECT_CLASS (gst_audiod_device_parent_class)->finalize (object);
}

static void
gst_audiod_device_class_init (GstAudiodDeviceClass * klass)
{
  GstDeviceClass *dev_class = GST_DEVICE_CLASS (klass);

  dev_class->create_element = gst_audiod_device_create_element;
  dev_class->reconfigure_element = gst_audiod_device_reconfigure_element;
  G_OBJECT_CLASS (klass)->finalize = gst_audiod_device_finalize;
}

static void
gst_audiod_device_init (GstAudiodDevice * self)
{
}

static GstDevice *
audiod_device_new (const gchar * name, const gchar * path, gboolean sink,
    const gchar * node_name, gboolean is_default)
{
  GstAudiodDevice *device;
  GstCaps *caps = gst_caps_from_string (AUDIOD_CAPS);
  GstStructure *props;

  /* What tells a device from another with the same display name, and which
   * is the default: the names other providers use for these. */
  props = gst_structure_new ("audiod-proplist",
      "device.path", G_TYPE_STRING, path,
      "node.name", G_TYPE_STRING, node_name,
      "is-default", G_TYPE_BOOLEAN, is_default, NULL);
  device = g_object_new (GST_TYPE_AUDIOD_DEVICE, "display-name", name,
      "caps", caps, "device-class", sink ? "Audio/Sink" : "Audio/Source",
      "properties", props, NULL);
  device->path = g_strdup (path);
  device->sink = sink;
  gst_structure_free (props);
  gst_caps_unref (caps);
  return GST_DEVICE (device);
}

/* ---- the device provider ------------------------------------------------ */

#define GST_TYPE_AUDIOD_DEVICE_PROVIDER (gst_audiod_device_provider_get_type ())
G_DECLARE_FINAL_TYPE (GstAudiodDeviceProvider, gst_audiod_device_provider,
    GST, AUDIOD_DEVICE_PROVIDER, GstDeviceProvider);

struct _GstAudiodDeviceProvider
{
  GstDeviceProvider parent;
};

G_DEFINE_TYPE (GstAudiodDeviceProvider, gst_audiod_device_provider,
    GST_TYPE_DEVICE_PROVIDER);

/* Whether path can be opened for playing (or recording). */
static gboolean
audiod_can_open (const gchar * path, gboolean sink)
{
  int fd = open (path, (sink ? O_WRONLY : O_RDONLY) | O_NONBLOCK | O_CLOEXEC);

  if (fd == -1)
    return FALSE;
  close (fd);
  return TRUE;
}

static GList *
gst_audiod_device_provider_probe (GstDeviceProvider * provider)
{
  GList *list = NULL;
  gchar *state = NULL, *out_name, *out_path, *in_name, *in_path;
  GHashTable *seen;
  FILE *sndstat;
  char line[512];

  if (!g_file_get_contents (AUDIOD_STATE, &state, NULL, NULL))
    state = NULL;
  out_name = audiod_string (state, "Output");
  out_path = audiod_string (state, "OutputDevice");
  in_name = audiod_string (state, "Input");
  in_path = audiod_string (state, "InputDevice");
  g_free (state);

  /* audiod's /dev/dsp, first and the default, named after the device it
   * is on. */
  if (out_name != NULL && out_path != NULL && strcmp (out_path, "/dev/null") != 0
      && audiod_can_open (AUDIOD_DSP, TRUE))
    list = g_list_append (list, audiod_device_new (out_name, AUDIOD_DSP, TRUE,
            "audiod", TRUE));
  if (in_name != NULL && in_path != NULL && strcmp (in_path, "/dev/null") != 0
      && audiod_can_open (AUDIOD_DSP, FALSE))
    list = g_list_append (list, audiod_device_new (in_name, AUDIOD_DSP, FALSE,
            "audiod", TRUE));

  /* The other devices, from the sound system's list:
   * "pcm0: <Description> (play/rec) default". */
  seen = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  if ((sndstat = fopen ("/dev/sndstat", "r")) != NULL) {
    while (fgets (line, sizeof (line), sndstat) != NULL) {
      unsigned unit;
      char path[64];
      gchar *name = NULL, *node;
      const char *desc, *desc_end;
      gboolean play, rec;
      guint n;

      if (sscanf (line, "pcm%u:", &unit) != 1)
        continue;
      play = strstr (line, "play") != NULL;
      rec = strstr (line, "rec") != NULL;
      if (!play && !rec)
        play = rec = TRUE;
      snprintf (path, sizeof (path), "/dev/dsp%u", unit);
      desc = strchr (line, '<');
      desc_end = strrchr (line, '>');
      if (desc != NULL && desc_end != NULL && desc_end > desc + 1)
        name = g_strndup (desc + 1, desc_end - desc - 1);
      else
        name = g_strdup (path);
      /* Several can share a name; they're told apart as audiod does. */
      n = GPOINTER_TO_UINT (g_hash_table_lookup (seen, name)) + 1;
      g_hash_table_insert (seen, g_strdup (name), GUINT_TO_POINTER (n));
      if (n > 1) {
        gchar *numbered = g_strdup_printf ("%s #%u", name, n);

        g_free (name);
        name = numbered;
      }
      node = g_strdup (name);
      /* The one audiod is on is already there, as /dev/dsp. */
      if (play && g_strcmp0 (out_path, path) != 0 && audiod_can_open (path, TRUE))
        list = g_list_append (list, audiod_device_new (name, path, TRUE, node,
                FALSE));
      if (rec && g_strcmp0 (in_path, path) != 0 && audiod_can_open (path, FALSE))
        list = g_list_append (list, audiod_device_new (name, path, FALSE, node,
                FALSE));
      g_free (node);
      g_free (name);
    }
    fclose (sndstat);
  } else {
    GST_INFO_OBJECT (provider, "no /dev/sndstat: %s", g_strerror (errno));
  }
  g_hash_table_unref (seen);
  g_free (out_name);
  g_free (out_path);
  g_free (in_name);
  g_free (in_path);
  return list;
}

static void
gst_audiod_device_provider_class_init (GstAudiodDeviceProviderClass * klass)
{
  GstDeviceProviderClass *dp_class = GST_DEVICE_PROVIDER_CLASS (klass);

  dp_class->probe = gst_audiod_device_provider_probe;
  gst_device_provider_class_set_static_metadata (dp_class,
      "audiod device provider", "Sink/Source/Audio",
      "NextBSD's sound devices, as audiod and Sound name them",
      "Joseph Maloney");
}

static void
gst_audiod_device_provider_init (GstAudiodDeviceProvider * self)
{
  /* The same devices, under other names. */
  gst_device_provider_hide_provider (GST_DEVICE_PROVIDER (self),
      "ossdeviceprovider");
  gst_device_provider_hide_provider (GST_DEVICE_PROVIDER (self),
      "oss4deviceprovider");
}

/* ---- the sink ----------------------------------------------------------- */

#define GST_TYPE_AUDIOD_SINK (gst_audiod_sink_get_type ())
G_DECLARE_FINAL_TYPE (GstAudiodSink, gst_audiod_sink, GST, AUDIOD_SINK,
    GstAudioSink);

struct _GstAudiodSink
{
  GstAudioSink parent;

  GMutex lock;                  /* the fields below, and the device's switch */
  GCond wake;                   /* a write's wait is over: reset or stop */
  gchar *device;
  int fd;
  gboolean prepared;
  gboolean stopping;            /* reset() or close(): no waiting */
  /* What the device was prepared with, for one chosen while playing. */
  int format, channels, rate, fragment;
  int bytes_per_frame;
  int buffer_bytes;             /* what the device said it holds */
  GstCaps *device_caps;         /* what the open device plays */
  /* A call falling behind; the streaming thread's only. */
  gint64 late_since;            /* since when (us), or 0 */
  GstClockTimeDiff late_by;
};

enum
{
  PROP_0,
  PROP_DEVICE
};

G_DEFINE_TYPE (GstAudiodSink, gst_audiod_sink, GST_TYPE_AUDIO_SINK);

static GstStaticPadTemplate audiod_sink_template =
GST_STATIC_PAD_TEMPLATE ("sink", GST_PAD_SINK, GST_PAD_ALWAYS,
    GST_STATIC_CAPS (AUDIOD_CAPS));

/* How far ahead of the device a call that fell behind is put back. */
#define AUDIOD_CALL_LEAD (30 * GST_MSECOND)
/* How long it has to have been late for (us): one late burst isn't it. */
#define AUDIOD_LATE_FOR (100 * 1000)

/* Set up fd as the sink's device is: FALSE if it can't be. */
static gboolean
audiod_sink_set_up (GstAudiodSink * self, int fd)
{
  int value;

  value = self->format;
  if (ioctl (fd, SNDCTL_DSP_SETFMT, &value) == -1 || value != self->format)
    return FALSE;
  value = self->channels;
  if (ioctl (fd, SNDCTL_DSP_CHANNELS, &value) == -1 || value != self->channels)
    return FALSE;
  value = self->rate;
  if (ioctl (fd, SNDCTL_DSP_SPEED, &value) == -1 || value != self->rate)
    return FALSE;
  value = self->fragment;
  if (ioctl (fd, SNDCTL_DSP_SETFRAGMENT, &value) == -1)
    return FALSE;
  return TRUE;
}

/* Move an open sink to another device: it's set up as this one is and takes
 * over the descriptor, so what is being written carries on there. FALSE,
 * with nothing changed, if it can't. Called with the lock held. */
static gboolean
audiod_sink_switch_device (GstAudiodSink * self, const gchar * device)
{
  int fd, mode;

  fd = open (device, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
  if (fd == -1)
    goto failed;
  if (self->prepared && !audiod_sink_set_up (self, fd))
    goto failed;
  mode = fcntl (fd, F_GETFL);
  if (mode == -1 || fcntl (fd, F_SETFL, mode & ~O_NONBLOCK) == -1)
    goto failed;
  if (dup2 (fd, self->fd) == -1)
    goto failed;
  close (fd);
  GST_INFO_OBJECT (self, "now playing to %s", device);
  return TRUE;

failed:
  GST_WARNING_OBJECT (self, "can't play to %s instead: %s", device,
      g_strerror (errno));
  if (fd != -1)
    close (fd);
  return FALSE;
}

static void
gst_audiod_sink_set_property (GObject * object, guint prop_id,
    const GValue * value, GParamSpec * pspec)
{
  GstAudiodSink *self = GST_AUDIOD_SINK (object);
  const gchar *device;

  switch (prop_id) {
    case PROP_DEVICE:
      device = g_value_get_string (value);
      if (device == NULL)
        device = AUDIOD_DSP;
      g_mutex_lock (&self->lock);
      if (g_strcmp0 (device, self->device) != 0
          && (self->fd == -1 || audiod_sink_switch_device (self, device))) {
        g_free (self->device);
        self->device = g_strdup (device);
      }
      g_mutex_unlock (&self->lock);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
      break;
  }
}

static void
gst_audiod_sink_get_property (GObject * object, guint prop_id, GValue * value,
    GParamSpec * pspec)
{
  GstAudiodSink *self = GST_AUDIOD_SINK (object);

  switch (prop_id) {
    case PROP_DEVICE:
      g_mutex_lock (&self->lock);
      g_value_set_string (value, self->device);
      g_mutex_unlock (&self->lock);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
      break;
  }
}

/* What the device plays: its formats of those this sink takes, at the rate
 * and channel count it gives when asked for 48 kHz stereo. audiod's mixer
 * (virtual_oss) plays only its own; what comes in is converted to them
 * upstream (WebKit's pipeline converts and resamples). */
static GstCaps *
audiod_sink_probe_caps (int fd)
{
  GValue formats = G_VALUE_INIT, format = G_VALUE_INIT;
  GstStructure *s;
  GstCaps *caps;
  int mask = 0, rate = 48000, channels = 2;

  if (ioctl (fd, SNDCTL_DSP_GETFMTS, &mask) == -1)
    mask = AFMT_S16_LE;
  if (ioctl (fd, SNDCTL_DSP_CHANNELS, &channels) == -1 || channels < 1)
    channels = 2;
  if (ioctl (fd, SNDCTL_DSP_SPEED, &rate) == -1 || rate < 8000)
    rate = 48000;
  g_value_init (&formats, GST_TYPE_LIST);
  g_value_init (&format, G_TYPE_STRING);
  if (mask & AFMT_S32_LE) {
    g_value_set_static_string (&format, "S32LE");
    gst_value_list_append_value (&formats, &format);
  }
  if ((mask & AFMT_S16_LE) || gst_value_list_get_size (&formats) == 0) {
    g_value_set_static_string (&format, "S16LE");
    gst_value_list_append_value (&formats, &format);
  }
  s = gst_structure_new ("audio/x-raw", "layout", G_TYPE_STRING, "interleaved",
      "rate", G_TYPE_INT, rate, "channels", G_TYPE_INT, MIN (channels, 8), NULL);
  gst_structure_set_value (s, "format", &formats);
  g_value_unset (&format);
  g_value_unset (&formats);
  caps = gst_caps_new_empty ();
  gst_caps_append_structure (caps, s);
  return caps;
}

static GstCaps *
gst_audiod_sink_get_caps (GstBaseSink * bsink, GstCaps * filter)
{
  GstAudiodSink *self = GST_AUDIOD_SINK (bsink);
  GstCaps *caps;

  g_mutex_lock (&self->lock);
  caps = self->device_caps ? gst_caps_ref (self->device_caps) :
      gst_pad_get_pad_template_caps (GST_BASE_SINK_PAD (bsink));
  g_mutex_unlock (&self->lock);
  if (filter != NULL) {
    GstCaps *both = gst_caps_intersect_full (filter, caps, GST_CAPS_INTERSECT_FIRST);

    gst_caps_unref (caps);
    caps = both;
  }
  return caps;
}

static gboolean
gst_audiod_sink_open (GstAudioSink * asink)
{
  GstAudiodSink *self = GST_AUDIOD_SINK (asink);
  gchar *device;

  g_mutex_lock (&self->lock);
  device = g_strdup (self->device);
  self->fd = open (device, O_WRONLY | O_CLOEXEC);
  self->prepared = FALSE;
  self->stopping = FALSE;
  g_mutex_unlock (&self->lock);
  if (self->fd == -1) {
    GST_ELEMENT_ERROR (self, RESOURCE, OPEN_WRITE,
        ("Could not open audio device for playback."),
        ("open %s: %s", device, g_strerror (errno)));
    g_free (device);
    return FALSE;
  }
  g_free (device);
  g_mutex_lock (&self->lock);
  gst_caps_replace (&self->device_caps, NULL);
  self->device_caps = audiod_sink_probe_caps (self->fd);
  GST_INFO_OBJECT (self, "the device plays %" GST_PTR_FORMAT, self->device_caps);
  g_mutex_unlock (&self->lock);
  return TRUE;
}

static gboolean
gst_audiod_sink_prepare (GstAudioSink * asink, GstAudioRingBufferSpec * spec)
{
  GstAudiodSink *self = GST_AUDIOD_SINK (asink);
  audio_buf_info info;
  int segsize_log2 = 0, segtotal, bpf;

  switch (GST_AUDIO_INFO_FORMAT (&spec->info)) {
    case GST_AUDIO_FORMAT_S16LE:
      self->format = AFMT_S16_LE;
      break;
    case GST_AUDIO_FORMAT_S32LE:
      self->format = AFMT_S32_LE;
      break;
    default:
      GST_ELEMENT_ERROR (self, RESOURCE, SETTINGS, (NULL),
          ("format %s isn't supported",
              gst_audio_format_to_string (GST_AUDIO_INFO_FORMAT (&spec->info))));
      return FALSE;
  }
  self->channels = GST_AUDIO_INFO_CHANNELS (&spec->info);
  self->rate = GST_AUDIO_INFO_RATE (&spec->info);
  bpf = GST_AUDIO_INFO_BPF (&spec->info);
  while ((1 << (segsize_log2 + 1)) <= spec->segsize && segsize_log2 < 16)
    segsize_log2++;
  segtotal = CLAMP (spec->segtotal, 2, 0x7fff);
  self->fragment = (segtotal << 16) | segsize_log2;

  g_mutex_lock (&self->lock);
  if (!audiod_sink_set_up (self, self->fd)
      || ioctl (self->fd, SNDCTL_DSP_GETOSPACE, &info) == -1) {
    g_mutex_unlock (&self->lock);
    GST_ELEMENT_ERROR (self, RESOURCE, SETTINGS, (NULL),
        ("can't play %d channels of %d Hz: %s", self->channels, self->rate,
            g_strerror (errno)));
    return FALSE;
  }
  spec->segsize = info.fragsize;
  spec->segtotal = info.fragstotal;
  self->bytes_per_frame = bpf;
  self->buffer_bytes = info.fragsize * info.fragstotal;
  self->prepared = TRUE;
  g_mutex_unlock (&self->lock);

  gst_audio_ring_buffer_set_channel_positions (GST_AUDIO_BASE_SINK
      (self)->ringbuffer, spec->info.position);
  GST_INFO_OBJECT (self, "%d Hz, %d channels, %d bytes of %d-byte segments",
      self->rate, self->channels, self->buffer_bytes, spec->segsize);
  return TRUE;
}

static gboolean
gst_audiod_sink_unprepare (GstAudioSink * asink)
{
  GstAudiodSink *self = GST_AUDIOD_SINK (asink);

  g_mutex_lock (&self->lock);
  self->prepared = FALSE;
  g_mutex_unlock (&self->lock);
  return TRUE;
}

static gboolean
gst_audiod_sink_close (GstAudioSink * asink)
{
  GstAudiodSink *self = GST_AUDIOD_SINK (asink);

  g_mutex_lock (&self->lock);
  if (self->fd != -1)
    close (self->fd);
  self->fd = -1;
  self->prepared = FALSE;
  gst_caps_replace (&self->device_caps, NULL);
  g_mutex_unlock (&self->lock);
  return TRUE;
}

/* The device's delay in bytes, or -1. Called with the lock held. */
static int
audiod_sink_delay_bytes (GstAudiodSink * self)
{
  int delay;

  if (self->fd == -1 || ioctl (self->fd, SNDCTL_DSP_GETODELAY, &delay) == -1)
    return -1;
  return delay;
}

static gint
gst_audiod_sink_write (GstAudioSink * asink, gpointer data, guint length)
{
  GstAudiodSink *self = GST_AUDIOD_SINK (asink);
  int delay, excess, bytes_per_second, fd;
  gint64 until;

  g_mutex_lock (&self->lock);
  self->stopping = FALSE;
  /* Keep the device holding no more than it said it would: wait until the
   * moment this fits, from its delay and rate. A reset or close ends the
   * wait (stopping); a spurious wake-up waits on to the same moment. */
  bytes_per_second = self->rate * self->bytes_per_frame;
  if (self->prepared && bytes_per_second > 0 && self->buffer_bytes > (int) length
      && (delay = audiod_sink_delay_bytes (self)) >= 0
      && (excess = delay + (int) length - self->buffer_bytes) > 0) {
    until = g_get_monotonic_time () +
        MIN ((gint64) excess * G_USEC_PER_SEC / bytes_per_second, G_USEC_PER_SEC);
    while (!self->stopping && g_cond_wait_until (&self->wake, &self->lock, until));
  }
  fd = self->fd;
  g_mutex_unlock (&self->lock);
  return write (fd, data, length);
}

/* WebKit stamps a call's sound by counting the samples it has pulled, and
 * loses count whenever its timer is late, so each stall leaves the stream
 * that much further behind the clock for good. Once it has used up the time
 * there is before the device reads a buffer, each buffer is partly, then
 * wholly, too late: static, then silence, until the stream is opened again.
 * So when a call's sound has kept reaching the ring buffer (nearly) too late
 * to be read, play it that much later from here on: one short gap, and it
 * carries on.
 *
 * Only for a call: WebKit runs those pipelines on the system clock with a
 * base time of 0. A file, or a page's Web Audio, which the sink itself
 * paces, has the usual base time. */
static GstFlowReturn
gst_audiod_sink_render (GstBaseSink * bsink, GstBuffer * buffer)
{
  GstAudiodSink *self = GST_AUDIOD_SINK (bsink);
  GstBaseSinkClass *parent = GST_BASE_SINK_CLASS (gst_audiod_sink_parent_class);
  GstAudioBaseSink *sink = GST_AUDIO_BASE_SINK (bsink);
  GstAudioRingBuffer *ring = sink->ringbuffer;
  GstBuffer *moved = NULL;
  GstFlowReturn ret;
  gint64 lead, now;
  gint rate, per_segment;

  if (gst_element_get_base_time (GST_ELEMENT (bsink)) != 0
      || !gst_base_sink_get_sync (bsink) || ring == NULL)
    return parent->render (bsink, buffer);

  now = g_get_monotonic_time ();
  if (self->late_since != 0 && now - self->late_since >= AUDIOD_LATE_FOR) {
    GstClockTimeDiff offset = gst_base_sink_get_ts_offset (bsink)
        + AUDIOD_CALL_LEAD + self->late_by;

    GST_INFO_OBJECT (self, "the call's sound is %" GST_STIME_FORMAT
        " late; now playing it %" GST_STIME_FORMAT " later than stamped",
        GST_STIME_ARGS (self->late_by), GST_STIME_ARGS (offset));
    gst_base_sink_set_ts_offset (bsink, offset);
    self->late_since = 0;
    /* Not lined up with the samples before it, as a continuous stream is. */
    buffer = moved = gst_buffer_copy (buffer);
    GST_BUFFER_FLAG_SET (moved, GST_BUFFER_FLAG_DISCONT);
  }
  ret = parent->render (bsink, buffer);

  rate = GST_AUDIO_INFO_RATE (&ring->spec.info);
  per_segment = ring->samples_per_seg;
  if (ret == GST_FLOW_OK && rate > 0 && sink->next_sample != (guint64) - 1) {
    /* From what the device reads next to where this buffer began. */
    lead = (gint64) sink->next_sample
        - (gint64) (gst_buffer_get_size (buffer) / GST_AUDIO_INFO_BPF (&ring->spec.info))
        - (gint64) gst_audio_ring_buffer_samples_done (ring);
    if (lead >= 2 * per_segment) {
      self->late_since = 0;
    } else {
      if (self->late_since == 0)
        self->late_since = now;
      self->late_by = -lead * (gint64) GST_SECOND / rate;
    }
  }
  if (moved != NULL)
    gst_buffer_unref (moved);
  return ret;
}

static guint
gst_audiod_sink_delay (GstAudioSink * asink)
{
  GstAudiodSink *self = GST_AUDIOD_SINK (asink);
  int delay;

  g_mutex_lock (&self->lock);
  delay = self->bytes_per_frame > 0 ? audiod_sink_delay_bytes (self) : -1;
  g_mutex_unlock (&self->lock);
  return delay > 0 ? (guint) (delay / self->bytes_per_frame) : 0;
}

static void
gst_audiod_sink_reset (GstAudioSink * asink)
{
  GstAudiodSink *self = GST_AUDIOD_SINK (asink);

  g_mutex_lock (&self->lock);
  self->stopping = TRUE;
  g_cond_broadcast (&self->wake);
  if (self->fd != -1)
    (void) ioctl (self->fd, SNDCTL_DSP_HALT_OUTPUT, NULL);
  g_mutex_unlock (&self->lock);
}

static void
gst_audiod_sink_finalize (GObject * object)
{
  GstAudiodSink *self = GST_AUDIOD_SINK (object);

  g_free (self->device);
  gst_caps_replace (&self->device_caps, NULL);
  g_mutex_clear (&self->lock);
  g_cond_clear (&self->wake);
  G_OBJECT_CLASS (gst_audiod_sink_parent_class)->finalize (object);
}

static void
gst_audiod_sink_class_init (GstAudiodSinkClass * klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GstElementClass *element_class = GST_ELEMENT_CLASS (klass);
  GstAudioSinkClass *sink_class = GST_AUDIO_SINK_CLASS (klass);
  GstBaseSinkClass *basesink_class = GST_BASE_SINK_CLASS (klass);

  gobject_class->set_property = gst_audiod_sink_set_property;
  gobject_class->get_property = gst_audiod_sink_get_property;
  gobject_class->finalize = gst_audiod_sink_finalize;
  g_object_class_install_property (gobject_class, PROP_DEVICE,
      g_param_spec_string ("device", "Device",
          "OSS device to play to; can change while playing", AUDIOD_DSP,
          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  basesink_class->get_caps = gst_audiod_sink_get_caps;
  basesink_class->render = gst_audiod_sink_render;
  sink_class->open = gst_audiod_sink_open;
  sink_class->prepare = gst_audiod_sink_prepare;
  sink_class->unprepare = gst_audiod_sink_unprepare;
  sink_class->close = gst_audiod_sink_close;
  sink_class->write = gst_audiod_sink_write;
  sink_class->delay = gst_audiod_sink_delay;
  sink_class->reset = gst_audiod_sink_reset;

  gst_element_class_add_static_pad_template (element_class,
      &audiod_sink_template);
  gst_element_class_set_static_metadata (element_class, "audiod sink",
      "Sink/Audio", "Plays sound through NextBSD's audiod (OSS), changing "
      "device while playing", "Joseph Maloney");
}

static void
gst_audiod_sink_init (GstAudiodSink * self)
{
  g_mutex_init (&self->lock);
  g_cond_init (&self->wake);
  self->device = g_strdup (AUDIOD_DSP);
  self->fd = -1;
}

/* ---- the plugin --------------------------------------------------------- */

static gboolean
plugin_init (GstPlugin * plugin)
{
  GST_DEBUG_CATEGORY_INIT (audiod_debug, "audiod", 0, "NextBSD's audiod");
  /* Above GStreamer's own OSS sink and providers, which they stand in for. */
  return gst_element_register (plugin, "audiodsink", GST_RANK_PRIMARY + 1,
      GST_TYPE_AUDIOD_SINK)
      && gst_device_provider_register (plugin, "audioddeviceprovider",
      GST_RANK_PRIMARY + 1, GST_TYPE_AUDIOD_DEVICE_PROVIDER);
}

GST_PLUGIN_DEFINE (GST_VERSION_MAJOR, GST_VERSION_MINOR, audiod,
    "NextBSD's sound devices and output through audiod",
    plugin_init, "1.0", "BSD", PACKAGE, "https://github.com/webkit-on-gnustep/gstreamer-plugins")
