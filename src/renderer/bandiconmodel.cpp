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
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant BandIconModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid) || role != EntryRole) {
        return {};
    }
    return m_items.at(index.row());
}

QHash<int, QByteArray> BandIconModel::roleNames() const
{
    return {{EntryRole, QByteArrayLiteral("entry")}};
}

QVariantList BandIconModel::items() const
{
    return m_items;
}

int BandIconModel::count() const
{
    return int(m_items.size());
}

void BandIconModel::setItems(const QVariantList &items)
{
    const int before = count();
    bool changed = false;
    // First, the icons that have gone, each its own remove (from the end, so
    // the rows above keep their numbers).
    QSet<QString> wanted;
    for (const QVariant &item : items) {
        wanted.insert(keyOf(item));
    }
    for (int j = int(m_items.size()) - 1; j >= 0; --j) {
        if (!wanted.contains(keyOf(m_items.at(j)))) {
            beginRemoveRows({}, j, j);
            m_items.removeAt(j);
            endRemoveRows();
            changed = true;
        }
    }
    // Then row by row: what belongs at i is either already at i, further
    // down (moved up to i), or new (inserted at i). What is left below the
    // new list's end (a key given twice) has gone too.
    for (int i = 0; i < items.size(); ++i) {
        const QString key = keyOf(items.at(i));
        int j = i;
        while (j < m_items.size() && keyOf(m_items.at(j)) != key) {
            ++j;
        }
        if (j == m_items.size()) {
            beginInsertRows({}, i, i);
            m_items.insert(i, items.at(i));
            endInsertRows();
            changed = true;
            continue;
        }
        if (j != i) {
            beginMoveRows({}, j, j, {}, i);
            m_items.move(j, i);
            endMoveRows();
            changed = true;
        }
        if (m_items.at(i) != items.at(i)) {
            m_items[i] = items.at(i);
            const QModelIndex at = index(i);
            Q_EMIT dataChanged(at, at, {EntryRole});
            changed = true;
        }
    }
    if (m_items.size() > items.size()) {
        beginRemoveRows({}, int(items.size()), int(m_items.size()) - 1);
        m_items.erase(m_items.begin() + items.size(), m_items.end());
        endRemoveRows();
        changed = true;
    }
    if (changed) {
        Q_EMIT itemsChanged();
    }
    if (count() != before) {
        Q_EMIT countChanged();
    }
}
