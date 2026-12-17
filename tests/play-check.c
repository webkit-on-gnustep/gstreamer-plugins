/*
 * Copyright (C) 2026 Joseph Maloney
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * play-check PIPELINE [DEVICE]: run a playing pipeline to its end (a sink
 * named "sink"), and after a second move that sink to DEVICE while it plays.
 * Prints how long it took and the sink's device at the end, to check
 * audiodsink keeps live sound in step with the device and can change device
 * mid-stream. Exit 0 at end of stream with the device changed (if asked).
 */

#include <gst/gst.h>
#include <stdio.h>
#include <string.h>

static GMainLoop *loop;
static GstElement *pipeline;
static const char *next_device;
static int ended, failed;

static gboolean
move(gpointer data)
{
	GstElement *sink = gst_bin_get_by_name(GST_BIN(pipeline), "sink");

	(void)data;
	if (sink != NULL) {
		printf("play-check: moving to %s\n", next_device);
		g_object_set(sink, "device", next_device, NULL);
		gst_object_unref(sink);
	}
	return G_SOURCE_REMOVE;
}

static gboolean
on_message(GstBus *bus, GstMessage *msg, gpointer data)
{
	GError *error = NULL;

	(void)bus; (void)data;
	switch (GST_MESSAGE_TYPE(msg)) {
	case GST_MESSAGE_EOS:
		ended = 1;
		g_main_loop_quit(loop);
		break;
	case GST_MESSAGE_ERROR:
		gst_message_parse_error(msg, &error, NULL);
		printf("play-check: error: %s\n", error->message);
		g_error_free(error);
		failed = 1;
		g_main_loop_quit(loop);
		break;
	default:
		break;
	}
	return TRUE;
}

int
main(int argc, char **argv)
{
	GError *error = NULL;
	GstElement *sink;
	gchar *device = NULL;
	gint64 start;

	gst_init(&argc, &argv);
	if (argc < 2) {
		fprintf(stderr, "usage: play-check PIPELINE [DEVICE]\n");
		return 2;
	}
	next_device = argc > 2 ? argv[2] : NULL;
	pipeline = gst_parse_launch(argv[1], &error);
	if (pipeline == NULL) {
		printf("play-check: %s\n", error->message);
		return 1;
	}
	loop = g_main_loop_new(NULL, FALSE);
	gst_bus_add_watch(gst_element_get_bus(pipeline), on_message, NULL);
	if (next_device != NULL)
		g_timeout_add_seconds(1, move, NULL);
	start = g_get_monotonic_time();
	gst_element_set_state(pipeline, GST_STATE_PLAYING);
	g_main_loop_run(loop);
	printf("play-check: %.2f s\n", (g_get_monotonic_time() - start) / 1e6);
	if ((sink = gst_bin_get_by_name(GST_BIN(pipeline), "sink")) != NULL) {
		g_object_get(sink, "device", &device, NULL);
		printf("play-check: the sink's device at the end: %s\n", device ? device : "?");
		gst_object_unref(sink);
	}
	gst_element_set_state(pipeline, GST_STATE_NULL);
	if (next_device != NULL && g_strcmp0(device, next_device) != 0)
		failed = 1;
	g_free(device);
	printf("play-check: %s\n", ended && !failed ? "ok" : "FAILED");
	return ended && !failed ? 0 : 1;
}
