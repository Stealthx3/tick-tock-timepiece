// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "bandiconmodel.h"

#include <QSet>
#include <QVariantMap>

namespace
{
QString keyOf(const QVariant &item)
{
    return item.toMap().value(QStringLiteral("key")).toString();
}
}

int BandIconModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant BandIconModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
        return {};
    }
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case EntryRole:
        return row.item;
    case LeavingRole:
        return row.leaving;
    }
    return {};
}

QHash<int, QByteArray> BandIconModel::roleNames() const
{
    return {{EntryRole, QByteArrayLiteral("entry")}, {LeavingRole, QByteArrayLiteral("leaving")}};
}

QVariantList BandIconModel::items() const
{
    QVariantList list;
    for (const Row &row : m_rows) {
        if (!row.leaving) {
            list << row.item;
        }
    }
    return list;
}

int BandIconModel::count() const
{
    return int(m_rows.size());
}

void BandIconModel::removeRowAt(int row)
{
    beginRemoveRows({}, row, row);
    m_rows.removeAt(row);
    endRemoveRows();
}

void BandIconModel::drop(const QString &key)
{
    for (int j = 0; j < m_rows.size(); ++j) {
        if (m_rows.at(j).leaving && m_rows.at(j).key == key) {
            removeRowAt(j);
            Q_EMIT countChanged();
            return;
        }
    }
}

void BandIconModel::setItems(const QVariantList &items)
{
    const int before = count();
    bool changed = false;
    // First, the icons that have gone, each on its own (from the end, so the
    // rows above keep their numbers): marked as leaving, or removed.
    QSet<QString> wanted;
    for (const QVariant &item : items) {
        wanted.insert(keyOf(item));
    }
    for (int j = int(m_rows.size()) - 1; j >= 0; --j) {
        Row &row = m_rows[j];
        if (row.leaving || wanted.contains(row.key)) {
            continue;
        }
        if (m_keepsLeaving) {
            row.leaving = true;
            const QModelIndex at = index(j);
            Q_EMIT dataChanged(at, at, {LeavingRole});
        } else {
            removeRowAt(j);
        }
        changed = true;
    }
    // Then row by row, past the leaving ones, which keep their place: what
    // belongs at i is either already at i, further down (moved up to i), or
    // new (inserted at i).
    const auto passLeaving = [&](int i) {
        while (i < m_rows.size() && !wanted.contains(m_rows.at(i).key)) {
            ++i;
        }
        return i;
    };
    int i = 0;
    for (const QVariant &item : items) {
        const QString key = keyOf(item);
        i = passLeaving(i);
        int j = i;
        while (j < m_rows.size() && m_rows.at(j).key != key) {
            ++j;
        }
        if (j == m_rows.size()) {
            beginInsertRows({}, i, i);
            m_rows.insert(i, {key, item});
            endInsertRows();
            changed = true;
            ++i;
            continue;
        }
        if (j != i) {
            beginMoveRows({}, j, j, {}, i);
            m_rows.move(j, i);
            endMoveRows();
            changed = true;
        }
        Row &row = m_rows[i];
        QList<int> roles;
        if (row.item != item) {
            row.item = item;
            roles << EntryRole;
        }
        if (row.leaving) { // it came back before it was gone
            row.leaving = false;
            roles << LeavingRole;
        }
        if (!roles.isEmpty()) {
            const QModelIndex at = index(i);
            Q_EMIT dataChanged(at, at, roles);
            changed = true;
        }
        ++i;
    }
    // What is left below the new list's end (a key given twice) has gone too.
    for (int j = int(m_rows.size()) - 1; j >= i; --j) {
        if (wanted.contains(m_rows.at(j).key)) {
            removeRowAt(j);
            changed = true;
        }
    }
    if (changed) {
        Q_EMIT itemsChanged();
    }
    if (count() != before) {
        Q_EMIT countChanged();
    }
}
