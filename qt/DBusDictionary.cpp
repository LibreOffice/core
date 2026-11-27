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

#include <config.h>

#include "DBusDictionary.hpp"

#include <QDBusArgument>
#include <QDBusVariant>
#include <QMetaType>

QVariant writeDBusDictionary(const QList<std::pair<QString, QVariant>>& entries)
{
    QDBusArgument dictionary;
    dictionary.beginMap(QMetaType::fromType<QString>(), QMetaType::fromType<QDBusVariant>());
    for (const auto& [key, value] : entries)
    {
        dictionary.beginMapEntry();
        dictionary << key << QDBusVariant(value);
        dictionary.endMapEntry();
    }
    dictionary.endMap();
    return QVariant::fromValue(dictionary);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
