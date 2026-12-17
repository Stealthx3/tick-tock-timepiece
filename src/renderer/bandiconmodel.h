// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The icons of one band, as a list model kept by key. Timepiece.qml sets
// `items` to the band's icon list whenever any status, tray app or rule
// changes; the model inserts, removes and moves only the icons whose keys
// came, went or moved, and updates the others in place. So an icon's
// delegate lives as long as the icon does: its hover, its animations and
// any reference to it survive every other change.
//
// With `keepsLeaving`, an icon that has gone keeps its row, marked `leaving`,
// for its delegate to fade, until drop(). Given again before that, it is the
// same row as before and no longer leaving.

#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QVariantList>
#include <qqmlregistration.h>

class BandIconModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    /// The icons, in order: maps with a unique "key" (status id or tray key).
    Q_PROPERTY(QVariantList items READ items WRITE setItems NOTIFY itemsChanged)
    /// The rows, with those that are leaving.
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    /// Icons that go stay as leaving rows until drop(); else they go at once.
    Q_PROPERTY(bool keepsLeaving MEMBER m_keepsLeaving NOTIFY keepsLeavingChanged)

public:
    enum Role { EntryRole = Qt::UserRole + 1, LeavingRole };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /// The icons that are there, without those that are leaving.
    QVariantList items() const;
    void setItems(const QVariantList &items);
    int count() const;

    /// Removes the row of an icon that has left. Nothing when it is back.
    Q_INVOKABLE void drop(const QString &key);

Q_SIGNALS:
    void itemsChanged();
    void countChanged();
    void keepsLeavingChanged();

private:
    struct Row {
        QString key;
        QVariant item;
        bool leaving = false;
    };
    void removeRowAt(int row);

    QList<Row> m_rows;
    bool m_keepsLeaving = false;
};
