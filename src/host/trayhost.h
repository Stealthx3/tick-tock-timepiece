// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The tray: StatusNotifierItems (rule 4.14). The Timepiece replaces Plasma's
// System Tray widget rather than reusing it, and leaves out XEmbed (rule
// 4.16; case study p. 48). It is a StatusNotifierHost; when no
// StatusNotifierWatcher runs on the session bus (in a full Plasma session
// kded provides one), it becomes the watcher itself, so items can register.
//
// Timepiece.qml reads it as its `tray` object: `items`, `menuJson(id)`,
// `activate(id, x, y)`, `menuEvent(id, menuItemId)`, and, for an app that
// changes its menu while its pie is open, `followMenu(id)`.

#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusContext>
#include <QImage>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

class QDBusServiceWatcher;

/// org.kde.StatusNotifierWatcher, served when no one else does.
class StatusNotifierWatcher : public QObject, protected QDBusContext
{
    Q_OBJECT
public:
    explicit StatusNotifierWatcher(QObject *parent = nullptr);
    bool start(); ///< Registers the service; false if another watcher has it.
    QStringList items() const
    {
        return m_items;
    }
    void registerItem(const QString &serviceOrPath);
    void registerHost(const QString &service);

Q_SIGNALS:
    void itemRegistered(const QString &item);
    void itemUnregistered(const QString &item);
    void hostRegistered();

private:
    QStringList m_items;
    QStringList m_hosts;
    QDBusServiceWatcher *m_watch = nullptr;
    friend class StatusNotifierWatcherAdaptor;
};

class StatusNotifierWatcherAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ registeredItems)
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ isHostRegistered)
    Q_PROPERTY(int ProtocolVersion READ protocolVersion)
public:
    explicit StatusNotifierWatcherAdaptor(StatusNotifierWatcher *watcher);
    QStringList registeredItems() const;
    bool isHostRegistered() const;
    int protocolVersion() const
    {
        return 0;
    }
public Q_SLOTS:
    void RegisterStatusNotifierItem(const QString &service);
    void RegisterStatusNotifierHost(const QString &service);
Q_SIGNALS:
    void StatusNotifierItemRegistered(const QString &item);
    void StatusNotifierItemUnregistered(const QString &item);
    void StatusNotifierHostRegistered();

private:
    StatusNotifierWatcher *m_watcher;
};

/// Another program's pie opening (tick-tock-pie-engine#35, docs/one-pie.md):
/// while any pie is open, its process owns org.ticktock.ActivePie on the
/// session bus. Counts the times the name went to another process, so a
/// caller can ask whether one opened since a mark. Our own pies are not
/// counted. Nothing blocks.
class ActivePieWatch : public QObject
{
    Q_OBJECT
public:
    explicit ActivePieWatch(const QDBusConnection &bus, QObject *parent = nullptr);
    int mark() const
    {
        return m_opened;
    }
    bool otherOpenedSince(int mark) const
    {
        return m_opened != mark;
    }

private:
    void ownerIs(const QString &owner);
    QString m_own;
    int m_opened = 0;
};

class TrayHost : public QObject, protected QDBusContext
{
    Q_OBJECT
    /// One map per tray app: id (its "service/path", which changes when the
    /// app restarts), appId (the item's own Id, stable: settings are kept by
    /// it), title, icon, status ("Passive", "Active", "NeedsAttention"),
    /// itemIsMenu, category.
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    /// Whether this process serves the StatusNotifierWatcher.
    Q_PROPERTY(bool ownWatcher READ ownWatcher CONSTANT)

public:
    explicit TrayHost(QObject *parent = nullptr);
    ~TrayHost() override;

    QVariantList items() const;
    bool ownWatcher() const
    {
        return m_ownWatcher != nullptr;
    }

    /// The app's menu as a menu document, or "". With tick-tock-context-pies'
    /// readers in the build, translated by them (stable ids, slot memory);
    /// otherwise by this project's DBusMenu reader. Either way every leaf's
    /// action is "tray.menu" with the item and the DBusMenu id (`id`, or
    /// `ref` from the translator).
    Q_INVOKABLE QString menuJson(const QString &id);
    /// The same without blocking (open point 23): menuReady(id, json)
    /// follows, always later, with "" when the app has no menu or does not
    /// answer (0.5 s per call). The renderer opens the app's pie then.
    Q_INVOKABLE void requestMenu(const QString &id);
    /// A click on the icon (global coordinates): the item's Activate.
    Q_INVOKABLE void activate(const QString &id, int x, int y);
    /// A menu item was chosen in the app's pie.
    Q_INVOKABLE void menuEvent(const QString &id, int menuItemId);

    /// The pie of the app `id` is open, with the menu menuReady() just gave:
    /// called while that signal is sent. What the app changes in its menu from
    /// then on comes as menuChanged(), a few times a second at most (rule
    /// 2.23), until unfollowMenu(). With tick-tock-context-pies' readers in the
    /// build only (MenuWatch, followMenu()); else the three do nothing.
    Q_INVOKABLE void followMenu(const QString &id);
    /// That pie closed: the app's menu is not read any more.
    Q_INVOKABLE void unfollowMenu();
    /// The person flipped the switch that runs `args` there: what the app says
    /// next is compared with that.
    Q_INVOKABLE void menuSwitched(const QVariantMap &args, bool checked);

    /// "title status [appId]" per item, for logs and tests.
    QStringList describe() const;

    /// The image behind an item's `icon` "tray-pixmap/<n>" (an app that sends
    /// only pixmaps, IconPixmap), or a null image. For "image://icon/".
    static QImage pixmap(const QString &icon);
    /// An icon the app ships itself (IconName as a file, or by name under
    /// its IconThemePath), or a null image. Bounded and cached (TP-03).
    static QImage appIcon(const QString &themePath, const QString &name);
    /// An icon theme name for the app by its title or Id, or "" (LW-36).
    static QString themeIconFor(const QString &title, const QString &appId);

Q_SIGNALS:
    void itemsChanged();
    /// "" too when another program's pie opened while the menu was read
    /// (one pie at a time): the person has moved on.
    void menuReady(const QString &id, const QString &json);
    /// The followed menu says something else now. `slices` are the ones to
    /// replace in its pie, in this order, each { path (ids from the root down),
    /// item (its JSON) } for the pie engine's setItem(); no slice moves, comes
    /// or goes. `json` is the whole menu as the pie then shows it.
    void menuChanged(const QString &id, const QString &json, const QVariantList &slices);

private Q_SLOTS:
    void onItemChanged();
    void addItem(const QString &registered);
    void removeItem(const QString &registered);

private:
    ActivePieWatch *m_activePie = nullptr;
    struct Item {
        QString id; ///< "service/path"
        QString appId; ///< The item's Id property.
        QString service;
        QString owner; ///< The service's unique bus name (signals come from it); "" until known.
        QString path;
        QString title;
        QString icon;
        QString themeIcon; ///< An icon theme name for pies, or "".
        QString status;
        QString category;
        QString menuPath;
        bool itemIsMenu = false;
        QImage pixmap; ///< Shown when the icon theme has no `icon` name.
    };
    void readItem(const QString &id);
    /// Tells the external watcher about this host and reads its items again:
    /// the ones it no longer lists go, the new ones come. At start, and
    /// whenever the watcher gets a new owner (kded restarted).
    void registerWithWatcher();
    /// Looks up an item's unique bus name once, without blocking.
    void resolveOwner(const QString &id, const QString &service);
    Item *find(const QString &id);
    /// An app's menu that a pie opens with, or has open, and what hears its
    /// changes (trayhost.cpp).
    struct Followed;
    /// Hears what `service` changes in its menu, from now until the result is
    /// gone. Nullptr without tick-tock-context-pies' readers.
    std::shared_ptr<Followed> watchMenu(const QString &id, const QString &service, const QString &menuPath);
    /// menuJson()'s document from a fetched layout (fetchDBusMenuLayout).
    /// `followed` gets what following it takes.
    QString menuDocument(const Item &i, const QVariant &layout, Followed *followed = nullptr) const;
    std::shared_ptr<Followed> m_opening; ///< While menuReady() is sent.
    std::shared_ptr<Followed> m_followed; ///< Its pie is open.

    StatusNotifierWatcher *m_ownWatcher = nullptr;
    QDBusServiceWatcher *m_watcherWatch = nullptr; ///< Owner changes of org.kde.StatusNotifierWatcher.
    QDBusServiceWatcher *m_ownerWatch = nullptr; ///< Owner changes of the items' well-known names.
    QString m_hostName;
    QList<Item> m_items;
};
