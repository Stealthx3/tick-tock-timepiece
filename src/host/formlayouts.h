// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <menuformat.h>

#include <QObject>
#include <QString>

/// Per-form arrangements of the editable pies (System Settings, Pies: Fan and
/// Half-fan): [Layouts] <id>@fan and <id>@corner, put into a menu by the pie
/// engine's applyPieLayouts(); the engine picks the order for the form it
/// opens in. Read each time a pie opens, so an edit applies at once.
class FormLayouts : public QObject
{
    Q_OBJECT
public:
    /// An empty file means the standard ticktockrc (tests name one).
    explicit FormLayouts(const QString &configFile = {}, QObject *parent = nullptr)
        : QObject(parent)
        , m_configFile(configFile)
    {
    }

    /// `json` with the layouts of `pieId`; unchanged if it cannot be read.
    Q_INVOKABLE QString apply(const QString &json, const QString &pieId) const
    {
        auto read = ticktock::pieengine::readMenu(json.toStdString());
        if (!read.menu) {
            return json;
        }
        ticktock::pieengine::applyPieLayouts(*read.menu, pieId.toStdString(), m_configFile.toStdString());
        return QString::fromStdString(ticktock::pieengine::writeMenu(*read.menu, false));
    }

private:
    const QString m_configFile;
};
