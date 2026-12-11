// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The icons of one band, as a list model kept by key. Timepiece.qml sets
// `items` to the band's icon list whenever any status, tray app or rule
// changes; the model inserts, removes and moves only the icons whose keys
// came, went or moved, and updates the others in place. So an icon's
// delegate lives as long as the icon does: its hover, its animations and
// any reference to it survive every other change.

#pragma once

#include <QAbstractListModel>
#include <QVariantList>
#include <qqmlregistration.h>

class BandIconModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    /// The icons, in order: maps with a unique "key" (status id or tray key).
    Q_PROPERTY(QVariantList items READ items WRITE setItems NOTIFY itemsChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role { EntryRole = Qt::UserRole + 1 };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QVariantList items() const;
    void setItems(const QVariantList &items);
    int count() const;

Q_SIGNALS:
    void itemsChanged();
    void countChanged();

private:
    QVariantList m_items;
};
