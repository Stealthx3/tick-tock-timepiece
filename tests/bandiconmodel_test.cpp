// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The bands' icon model: a new list changes only what changed, by key.

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTest>

#include "bandiconmodel.h"

namespace
{
QVariantMap icon(const QString &key, bool live = false)
{
    return {{QStringLiteral("key"), key}, {QStringLiteral("id"), key}, {QStringLiteral("live"), live}};
}

QVariantList icons(const QStringList &keys)
{
    QVariantList list;
    for (const QString &key : keys) {
        list << icon(key);
    }
    return list;
}

QStringList keys(const BandIconModel &model)
{
    QStringList list;
    for (int i = 0; i < model.rowCount(); ++i) {
        list << model.data(model.index(i), BandIconModel::EntryRole).toMap().value(QStringLiteral("key")).toString();
    }
    return list;
}
}

class BandIconModelTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void keepsWhatStays()
    {
        BandIconModel model;
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setItems(icons({QStringLiteral("volume"), QStringLiteral("network"), QStringLiteral("app")}));
        QCOMPARE(keys(model), (QStringList{QStringLiteral("volume"), QStringLiteral("network"), QStringLiteral("app")}));

        QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
        QSignalSpy removed(&model, &QAbstractItemModel::rowsRemoved);
        QSignalSpy moved(&model, &QAbstractItemModel::rowsMoved);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        QSignalSpy items(&model, &BandIconModel::itemsChanged);

        // The same list again (a new array, as QML gives): nothing.
        model.setItems(icons({QStringLiteral("volume"), QStringLiteral("network"), QStringLiteral("app")}));
        QCOMPARE(inserted.size() + removed.size() + moved.size() + changed.size() + reset.size() + items.size(), 0);

        // One icon's state: that row's data, nothing else.
        QVariantList list = icons({QStringLiteral("volume"), QStringLiteral("network"), QStringLiteral("app")});
        list[1] = icon(QStringLiteral("network"), true);
        model.setItems(list);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.first().at(0).toModelIndex().row(), 1);
        QCOMPARE(inserted.size() + removed.size() + moved.size() + reset.size(), 0);
        QVERIFY(model.data(model.index(1), BandIconModel::EntryRole).toMap().value(QStringLiteral("live")).toBool());
        changed.clear();

        // One comes in the middle: one insert there.
        list.insert(1, icon(QStringLiteral("battery")));
        model.setItems(list);
        QCOMPARE(inserted.size(), 1);
        QCOMPARE(inserted.first().at(1).toInt(), 1);
        QCOMPARE(inserted.first().at(2).toInt(), 1);
        QCOMPARE(removed.size() + moved.size() + changed.size() + reset.size(), 0);
        QCOMPARE(model.count(), 4);
        inserted.clear();

        // One goes: one remove of that row only.
        list.removeAt(0);
        model.setItems(list);
        QCOMPARE(keys(model), (QStringList{QStringLiteral("battery"), QStringLiteral("network"), QStringLiteral("app")}));
        QCOMPARE(removed.size(), 1);
        QCOMPARE(removed.first().at(1).toInt(), 0);
        QCOMPARE(inserted.size() + moved.size() + changed.size() + reset.size(), 0);
        removed.clear();

        // Reordered: moves only.
        model.setItems(QVariantList{list.at(2), list.at(0), list.at(1)});
        QCOMPARE(keys(model), (QStringList{QStringLiteral("app"), QStringLiteral("battery"), QStringLiteral("network")}));
        QCOMPARE(moved.size(), 1);
        QCOMPARE(inserted.size() + removed.size() + changed.size() + reset.size(), 0);

        // All gone.
        model.setItems({});
        QCOMPARE(model.count(), 0);
        QCOMPARE(inserted.size() + reset.size(), 0);
    }
};

QTEST_GUILESS_MAIN(BandIconModelTest)
#include "bandiconmodel_test.moc"
