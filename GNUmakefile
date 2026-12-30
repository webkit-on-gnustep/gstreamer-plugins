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
#   PLUGINS_RELEASE=name  the release to download from (default: continuous;
#                         beta-27.0 on NextBSD 27.0, see scripts/stage.sh)
#   PLUGINS_TARGET=t      stage target t's plugins (nextbsd-amd64...) instead
#                         of this system's
#   PLUGINS_ARCH_DIR=dir  install into Library/WebKit/GStreamer/<dir> (e.g.
#                         x86_64-freebsd), so a domain can hold plugins for
#                         each architecture; WebKit.framework then uses this
#                         computer's. Unset (the default): GStreamer itself.
#                         NextBSD's Software.app sets both for its universal
#                         installs; nothing else needs them.

ifeq ($(GNUSTEP_MAKEFILES),)
  GNUSTEP_MAKEFILES := $(shell gnustep-config --variable=GNUSTEP_MAKEFILES 2>/dev/null)
endif
ifeq ($(GNUSTEP_MAKEFILES),)
  $(error GNUstep isn't set up in this shell: source GNUstep.sh first, for example ". /System/Library/Makefiles/GNUstep.sh")
endif

PACKAGE_NAME = webkit-gstreamer-plugins
PLUGINS_RELEASE ?=

include $(GNUSTEP_MAKEFILES)/empty.make

PLUGINS_STAGE = $(CURDIR)/obj/plugins
PLUGINS_DEST = $(MAYBE_DESTDIR)$(GNUSTEP_$(GNUSTEP_INSTALLATION_DOMAIN)_LIBRARY)/WebKit/GStreamer$(if $(PLUGINS_ARCH_DIR),/$(PLUGINS_ARCH_DIR))

after-all::
	@PLUGINS="$(PLUGINS)" PLUGINS_RELEASE="$(PLUGINS_RELEASE)" PLUGINS_TARGET="$(PLUGINS_TARGET)" \
	  STAGE="$(PLUGINS_STAGE)" ./scripts/stage.sh

after-install::
	@STAGE="$(PLUGINS_STAGE)" ./scripts/install.sh "$(PLUGINS_DEST)"

after-uninstall::
	@./scripts/uninstall.sh "$(PLUGINS_DEST)"
