/*
 * Copyright (C) 2026 Joseph Maloney
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * load-plugins [plugin.so ...]: load each plugin with the GStreamer this was
 * built against (the engine SDK's), list its elements and device providers,
 * and the devices each provider has now. Exit 0 when every plugin loaded.
 * Run on the target with the SDK's runtime folder on LD_LIBRARY_PATH.
 */

#include <gst/gst.h>
#include <stdio.h>

int
main(int argc, char **argv)
{
	int i, failed = 0;

	gst_init(&argc, &argv);
	for (i = 1; i < argc; i++) {
		GError *error = NULL;
		GstPlugin *plugin = gst_plugin_load_file(argv[i], &error);
		GList *features, *l;

		if (plugin == NULL) {
			printf("load-plugins: %s: %s\n", argv[i], error ? error->message : "?");
			failed = 1;
			continue;
		}
		printf("load-plugins: %s %s\n", gst_plugin_get_name(plugin), gst_plugin_get_version(plugin));
		features = gst_registry_get_feature_list_by_plugin(gst_registry_get(),
		    gst_plugin_get_name(plugin));
		for (l = features; l != NULL; l = l->next) {
			GstPluginFeature *f = l->data;

			printf("load-plugins:   %s %s (rank %u)\n", G_OBJECT_TYPE_NAME(f),
			    gst_plugin_feature_get_name(f), gst_plugin_feature_get_rank(f));
			if (GST_IS_DEVICE_PROVIDER_FACTORY(f)) {
				GstDeviceProvider *p = gst_device_provider_factory_get(GST_DEVICE_PROVIDER_FACTORY(f));
				GList *devices = p ? gst_device_provider_get_devices(p) : NULL, *d;
				gchar **hidden = p ? gst_device_provider_get_hidden_providers(p) : NULL;

				for (d = devices; d != NULL; d = d->next) {
					GstDevice *dev = d->data;
					GstStructure *props = gst_device_get_properties(dev);
					gchar *s = props ? gst_structure_to_string(props) : NULL;

					printf("load-plugins:     device \"%s\" %s %s\n", gst_device_get_display_name(dev),
					    gst_device_get_device_class(dev), s ? s : "");
					g_free(s);
					if (props)
						gst_structure_free(props);
				}
				if (hidden != NULL && hidden[0] != NULL) {
					gchar *h = g_strjoinv(" ", hidden);
					printf("load-plugins:     hides %s\n", h);
					g_free(h);
				}
				g_strfreev(hidden);
				g_list_free_full(devices, gst_object_unref);
				if (p)
					gst_object_unref(p);
			}
		}
		gst_plugin_feature_list_free(features);
		gst_object_unref(plugin);
	}
	printf("load-plugins: %s\n", failed ? "FAILED" : "ok");
	return failed;
}
