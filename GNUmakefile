# Copyright (C) 2026 Joseph Maloney
# SPDX-License-Identifier: BSD-2-Clause
#
# Install this system's GStreamer plugins for WebKit into a GNUstep domain,
# like any GNUstep package: they go in Library/WebKit/GStreamer, where
# WebKit.framework looks. Building them is scripts/build.sh's job (CI); this
# installs a published build. See README.md.
#
#   . GNUstep.sh          (where your layout puts it)
#   gmake                 find this system's target, download its plugins,
#                         verify them and stage them in obj/
#   gmake install         install them into the domain GNUstep.sh selects
#                         (LOCAL unless GNUSTEP_INSTALLATION_DOMAIN says)
#   gmake uninstall       remove what install put there
#
# On a system with no plugins of its own (stock FreeBSD, Linux), gmake and
# gmake install say so and do nothing: WebKit works without them.
#
# Variables:
#   PLUGINS=path.tar.zst  use this build instead of downloading one
#   PLUGINS_RELEASE=name  the release to download from (default: continuous)

ifeq ($(GNUSTEP_MAKEFILES),)
  GNUSTEP_MAKEFILES := $(shell gnustep-config --variable=GNUSTEP_MAKEFILES 2>/dev/null)
endif
ifeq ($(GNUSTEP_MAKEFILES),)
  $(error GNUstep isn't set up in this shell: source GNUstep.sh first, for example ". /System/Library/Makefiles/GNUstep.sh")
endif

PACKAGE_NAME = webkit-gstreamer-plugins
PLUGINS_RELEASE ?= continuous

include $(GNUSTEP_MAKEFILES)/empty.make

PLUGINS_STAGE = $(CURDIR)/obj/plugins

after-all::
	@PLUGINS="$(PLUGINS)" PLUGINS_RELEASE="$(PLUGINS_RELEASE)" \
	  STAGE="$(PLUGINS_STAGE)" ./scripts/stage.sh

after-install::
	@STAGE="$(PLUGINS_STAGE)" ./scripts/install.sh \
	  "$(MAYBE_DESTDIR)$(GNUSTEP_$(GNUSTEP_INSTALLATION_DOMAIN)_LIBRARY)/WebKit/GStreamer"

after-uninstall::
	@./scripts/uninstall.sh \
	  "$(MAYBE_DESTDIR)$(GNUSTEP_$(GNUSTEP_INSTALLATION_DOMAIN)_LIBRARY)/WebKit/GStreamer"
