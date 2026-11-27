/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <QList>
#include <QString>
#include <QVariant>

#include <utility>

// A QVariantMap is a std::map inside, whose layout follows _GLIBCXX_DEBUG, so it is only safe to
// hand to the system Qt in builds without that flag. A QDBusArgument has the same layout in
// every build.
QVariant writeDBusDictionary(const QList<std::pair<QString, QVariant>>& entries);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
