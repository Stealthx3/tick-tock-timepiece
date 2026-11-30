// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Feature checks on other components' D-Bus interfaces (HomeLink,
// WindowsLink): what an object offers, read from its introspection XML.

#pragma once

#include <QString>
#include <QXmlStreamReader>

// The in-arguments' types of `name` in `interface`, from introspection XML.
inline QString inSignature(const QString &xml, const QString &interface, const QString &name, bool *found)
{
    *found = false;
    QXmlStreamReader r(xml);
    QString currentInterface;
    bool inMethod = false;
    QString sig;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            const auto attr = r.attributes();
            if (r.name() == u"interface") {
                currentInterface = attr.value(u"name").toString();
            } else if (r.name() == u"method" && currentInterface == interface && attr.value(u"name") == name) {
                inMethod = true;
                *found = true;
            } else if (r.name() == u"arg" && inMethod) {
                const QString direction = attr.hasAttribute(u"direction") ? attr.value(u"direction").toString() : QStringLiteral("in");
                if (direction == QStringLiteral("in")) {
                    sig += attr.value(u"type").toString();
                }
            }
        } else if (r.isEndElement() && r.name() == u"method" && inMethod) {
            return sig;
        }
    }
    return sig;
}

// Whether `interface` has a property `name` of D-Bus type `type`.
inline bool hasProperty(const QString &xml, const QString &interface, const QString &name, const QString &type)
{
    QXmlStreamReader r(xml);
    QString currentInterface;
    while (!r.atEnd()) {
        r.readNext();
        if (!r.isStartElement()) {
            continue;
        }
        const auto attr = r.attributes();
        if (r.name() == u"interface") {
            currentInterface = attr.value(u"name").toString();
        } else if (r.name() == u"property" && currentInterface == interface && attr.value(u"name") == name) {
            return attr.value(u"type") == type;
        }
    }
    return false;
}
