# -*- Mode: makefile-gmake; tab-width: 4; indent-tabs-mode: t -*-
#
# This file is part of the Collabora Office project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

ifneq ($(CROSS_COMPILING),)
gb_Module_add_targets_for_build :=
endif

ifeq ($(gb_CAN_EXECUTE_HOST_CODE),$(false))
gb_Module_SKIPTARGETS := check coverage slowcheck screenshot subsequentcheck uicheck
endif

ifeq ($(gb_Side),build)
gb_Module_SKIPTARGETS := check coverage slowcheck screenshot subsequentcheck uicheck
endif

# finish-staged-clean comes with every build
gb_SpeedUpTargets_GOALS := $(filter-out finish-staged-clean,$(MAKECMDGOALS))

ifeq ($(gb_SpeedUpTargets_GOALS),build)
gb_Module_SKIPTARGETS := check coverage slowcheck screenshot subsequentcheck uicheck
endif

ifeq (,$(filter perfcheck,$(gb_SpeedUpTargets_GOALS)))
gb_Module_SKIPTARGETS += perfcheck
else
gb_Module_SKIPTARGETS += check coverage slowcheck screenshot subsequentcheck uicheck
endif

ifneq ($(strip $(gb_SpeedUpTargets_GOALS)),)
# speed up depending on the target
gb_SpeedUpTargets_LEVEL_4 := debugrun help translations install-package-% packageinfo
gb_SpeedUpTargets_LEVEL_3 := showmodules $(gb_SpeedUpTargets_LEVEL_4)
gb_SpeedUpTargets_LEVEL_2 := $(gb_SpeedUpTargets_LEVEL_3)
gb_SpeedUpTargets_LEVEL_1 := clean showdeliverables $(gb_PackageInfo_get_target)/% $(gb_SpeedUpTargets_LEVEL_2)

ifeq (T,$(if $(filter-out $(gb_SpeedUpTargets_LEVEL_1),$(gb_SpeedUpTargets_GOALS)),,T))
gb_FULLDEPS :=

ifeq (T,$(if $(filter-out $(gb_SpeedUpTargets_LEVEL_2),$(gb_SpeedUpTargets_GOALS)),,T))
gb_Module_SKIPTARGETS += check coverage slowcheck screenshot subsequentcheck uicheck

ifeq (T,$(if $(filter-out $(gb_SpeedUpTargets_LEVEL_3),$(gb_SpeedUpTargets_GOALS)),,T))
gb_Module_SKIPTARGETS += build

ifeq (T,$(if $(filter-out $(gb_SpeedUpTargets_LEVEL_4),$(gb_SpeedUpTargets_GOALS)),,T))
gb_Module_SKIPTARGETS += module

endif
endif
endif
endif

endif


ifneq (,$(filter build,$(gb_Module_SKIPTARGETS)))
gb_Module_add_target =
endif

ifneq (,$(filter check,$(gb_Module_SKIPTARGETS)))
gb_Module_add_check_target =
endif

ifneq (,$(filter slowcheck,$(gb_Module_SKIPTARGETS)))
gb_Module_add_slowcheck_target =
endif

ifneq (,$(filter screenshot,$(gb_Module_SKIPTARGETS)))
gb_Module_add_screenshot_target =
endif

ifneq (,$(filter coverage,$(gb_Module_SKIPTARGETS)))
gb_Module_add_coverage_target =
endif

ifneq (,$(filter subsequentcheck,$(gb_Module_SKIPTARGETS)))
gb_Module_add_subsequentcheck_target =
endif

ifneq (,$(filter perfcheck,$(gb_Module_SKIPTARGETS)))
gb_Module_add_perfcheck_target =
endif

ifneq (,$(filter uicheck,$(gb_Module_SKIPTARGETS)))
gb_Module_add_uicheck_target =
endif

ifneq (,$(filter module,$(gb_Module_SKIPTARGETS)))
gb_Module_add_moduledir =
endif

# vim:set shiftwidth=4 softtabstop=4 noexpandtab:
