# -*- Mode: makefile-gmake; tab-width: 4; indent-tabs-mode: t -*-
#
# This file is part of the Collabora Office project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

# This is de facto just for Windows for now. It is a DLL, so that cairo and the engine share
# one copy of fontconfig, with one configuration and one table of object names.

$(eval $(call gb_Library_Library,fontconfig))

$(eval $(call gb_Library_use_unpacked,fontconfig,fontconfig))

$(eval $(call gb_Library_set_include,fontconfig,\
	-I$(gb_UnpackedTarball_workdir)/fontconfig \
	-I$(gb_UnpackedTarball_workdir)/fontconfig/fc-lang \
	-I$(gb_UnpackedTarball_workdir)/freetype/include \
	-I$(gb_UnpackedTarball_workdir)/expat/lib \
	$$(INCLUDE) \
))

# Ignore warnings, warnings in this code is not our problem, or is it?

$(eval $(call gb_Library_set_warnings_disabled,fontconfig))

$(eval $(call gb_Library_add_defs,fontconfig,\
	-DHAVE_CONFIG_H \
	-DFC_CACHEDIR='"C:/Windows/Temp"' \
	-DCONFIGDIR='"Whatever"' \
	-DFONTCONFIG_PATH='"Whatever"' \
	-DFC_TEMPLATEDIR='"Whatever"' \
	-DFcPublic='__declspec(dllexport)' \
))

$(eval $(call gb_Library_use_externals,fontconfig,\
	freetype \
))

$(eval $(call gb_Library_use_static_libraries,fontconfig,\
	expat \
))

# for the SBOM, which knows of static links only from externals
$(eval $(call gb_Helper_LinkTarget_use_external,$(call gb_Library_get_linktarget,fontconfig),libexpat))

$(eval $(call gb_Library_use_system_win32_libs,fontconfig,\
	dwrite \
	ole32 \
	shell32 \
))

$(eval $(call gb_Library_add_generated_cobjects,fontconfig,\
	$(addprefix UnpackedTarball/fontconfig/src/, \
		fcatomic \
		fccache \
		fccfg \
		fccharset \
		fccompat \
		fcdbg \
		fcdefault \
		fcdir \
		fcformat \
		fcfreetype \
		fcfs \
		fcptrlist \
		fchash \
		fcinit \
		fclang \
		fclist \
		fcmatch \
		fcmatrix \
		fcname \
		fcobjs \
		fcpat \
		fcrange \
		fcserialize \
		fcstat \
		fcstr \
		fcweight \
		fcxml \
		ftglue \
	) \
))

$(eval $(call gb_Library_add_generated_exception_objects,fontconfig,\
	$(addprefix UnpackedTarball/fontconfig/src/, \
		fcdwrite \
	) \
))

# vim: set noet sw=4 ts=4:
