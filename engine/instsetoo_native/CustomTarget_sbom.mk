# -*- Mode: makefile-gmake; tab-width: 4; indent-tabs-mode: t -*-
#
# Copyright the Collabora Office contributors.
#
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

$(eval $(call gb_CustomTarget_CustomTarget,instsetoo_native/sbom))

$(eval $(call gb_CustomTarget_register_targets,instsetoo_native/sbom,\
	installed-files.json \
	instdir.list \
))

instsetoo_create_SBOM := $(SRCDIR)/solenv/bin/create-sbom.py

ifneq ($(OS),MACOSX)
instsetoo_SBOM_DIR := $(INSTDIR)/sbom/
else
instsetoo_SBOM_DIR := $(INSTROOT)/Resources/sbom/
endif

# leaves out the documents' copies, bytecode caches and the files every build rewrites
instsetoo_list_installed := cd $(INSTDIR) && $(FIND) . -type f ! -path '*/sbom/*' \
	! -path '*/__pycache__/*' \
	! -name $(call gb_Helper_get_rcfile,setup) ! -name $(call gb_Helper_get_rcfile,version)

# rewritten only when a file was installed, removed or rebuilt
$(gb_CustomTarget_workdir)/instsetoo_native/sbom/instdir.list : $(gb_Helper_PHONY) \
		| $(call gb_Postprocess_get_target,AllModulesButInstsetNative) \
		  $(call gb_Package_get_target,instsetoo_native_setup) \
		  $(call gb_Package_get_target,instsetoo_native_setup_ure) \
		  $(if $(ENABLE_OOENV),$(call gb_Package_get_target,instsetoo_native_ooenv))
	$(instsetoo_list_installed) | LC_ALL=C $(SORT) > $@.tmp
	if [ -f $@ ] && cmp -s $@.tmp $@ \
			&& [ -z "$$($(instsetoo_list_installed) -newer $@ | head -n 1)" ]; \
		then rm $@.tmp; else mv $@.tmp $@; fi

# invoke git here as Python is invoked with PATH that doesn't have git on WNT
$(gb_CustomTarget_workdir)/instsetoo_native/sbom/installed-files.json : $(instsetoo_create_SBOM) \
		$(SRCDIR)/Makefile.fetch \
		$(gb_CustomTarget_workdir)/readlicense_oo/license/LICENSE.html \
		$(BUILDDIR)/instsetoo_native/util/openoffice.lst \
		$(SRCDIR)/setup_native/source/packinfo/packinfo_brand.txt \
		$(SRCDIR)/setup_native/source/packinfo/packinfo_office.txt \
		$(SRCDIR)/setup_native/source/packinfo/packinfo_office_help.txt \
		$(SRCDIR)/setup_native/source/packinfo/packinfo_office_lang.txt \
		$(SRCDIR)/setup_native/source/packinfo/packinfo_ure.txt \
		$(call gb_InstallScript_get_target,setup_osl) \
		$(call gb_ExternalExecutable_get_dependencies,python) \
		$(gb_CustomTarget_workdir)/instsetoo_native/sbom/instdir.list \
		| $(call gb_Postprocess_get_target,AllModulesButInstsetNative) \
		  $(call gb_CustomTarget_get_target,instsetoo_native/setup) \
		  $(gb_CustomTarget_workdir)/instsetoo_native/sbom/.dir
	$(if $(gb_External_StaticLink),,$(error can only be invoked on top-level))
	$(call gb_Output_announce,$(subst $(WORKDIR)/,,$@),$(true),PY ,1)
	$(call gb_Trace_StartRange,$(subst $(WORKDIR)/,,$@),PY )
# documents of packages that no longer exist would otherwise linger forever
	rm -f $(gb_CustomTarget_workdir)/instsetoo_native/sbom/*.json
	$(foreach v, \
		$(filter MPL_SUBSET PRODUCTNAME_WITHOUT_SPACES LIBO_VERSION% %TARBALL %SHA256SUM, $(.VARIABLES)), \
		$(eval export $(v)=$($v)) \
	)
	EXTERNALSFILE=$(call gb_var2file,$(shell $(gb_MKTEMP)),$(gb_Externals)) \
	EXTERNALSTATICFILE=$(call gb_var2file,$(shell $(gb_MKTEMP)),$(gb_External_StaticLink)) \
	EXTERNALPACKAGESTATICFILE=$(call gb_var2file,$(shell $(gb_MKTEMP)),$(gb_ExternalPackage_StaticLink)) \
	EXTERNALFILESLIST=$(shell $(gb_MKTEMP)) \
	&& { git -C $(SRCDIR) ls-files -z -- external 2>/dev/null \
		|| (cd $(SRCDIR) && find external ! -type d -print0) ; } > $${EXTERNALFILESLIST} \
	&& $(if $(and $(filter LINUX,$(OS_FOR_BUILD)),$(filter PYTHON,$(BUILD_TYPE))),$(gb_Python_PRECOMMAND) $(INSTROOT_FOR_BUILD)/program/python.bin,$(call gb_ExternalExecutable_get_command,python)) \
		$(instsetoo_create_SBOM) \
		$(gb_CustomTarget_workdir)/instsetoo_native/sbom \
		$(gb_CustomTarget_workdir)/readlicense_oo/license/LICENSE.html \
		$(BUILDDIR)/instsetoo_native/util/openoffice.lst \
		$(SRCDIR)/setup_native/source/packinfo/packinfo_ure.txt \
		$(SRCDIR)/setup_native/source/packinfo/packinfo_office.txt \
		$(SRCDIR)/setup_native/source/packinfo/packinfo_office_help.txt \
		$(SRCDIR)/setup_native/source/packinfo/packinfo_office_lang.txt \
		$(SRCDIR)/setup_native/source/packinfo/packinfo_brand.txt \
		$(call gb_InstallScript_get_target,setup_osl) \
		"$(if $(filter en-US,$(gb_WITH_LANG)),,en-US) $(gb_WITH_LANG)" \
		$${EXTERNALSFILE} \
		$${EXTERNALSTATICFILE} \
		$${EXTERNALPACKAGESTATICFILE} \
		$${EXTERNALFILESLIST} \
	&& rm -f $${EXTERNALSFILE} $${EXTERNALSTATICFILE} $${EXTERNALPACKAGESTATICFILE} $${EXTERNALFILESLIST}
	rm -rf $(instsetoo_SBOM_DIR)
	mkdir -p $(instsetoo_SBOM_DIR)
	cp $(gb_CustomTarget_workdir)/instsetoo_native/sbom/*sbom.spdx.json $(instsetoo_SBOM_DIR)
	$(call gb_Trace_EndRange,$(subst $(WORKDIR)/,,$@),PY )

# vim:set shiftwidth=4 tabstop=4 noexpandtab:
