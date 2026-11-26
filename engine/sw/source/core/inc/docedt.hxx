/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#ifndef INCLUDED_SW_SOURCE_CORE_INC_DOCEDT_HXX
#define INCLUDED_SW_SOURCE_CORE_INC_DOCEDT_HXX

class SwPaM;

bool sw_JoinText(SwPaM& rPam, bool bJoinPrev);

/// bKeepEndParagraph: when rPam starts at the start of a paragraph, the paragraph at its end
/// keeps its attributes, even when it is empty.
void sw_GetJoinFlags(SwPaM& rPam, bool& rJoinText, bool& rJoinPrev,
                     bool bKeepEndParagraph = false);

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
