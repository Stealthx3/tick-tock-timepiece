// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "trayhost.h"
#include "dbusmenu.h"

#ifdef TICKTOCK_TIMEPIECE_HAVE_CONTEXTPIES
#include <contextmenu.h>
#include <latecontent.h>
#include <menureaders.h>
#include <menuwatch.h>
#include <slotmemory.h>

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTimer>
#endif

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDateTime>
#include <QDirIterator>
#include <QFile>
#include <QHash>
#include <QStandardPaths>
#include <QLoggingCategory>
#include <QSet>
#include <QFileInfo>
#include <QIcon>
#include <QImageReader>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
TrayHost *s_host = nullptr;
int s_pixmapSerial = 0;
const QString pixmapPrefix = u"tray-pixmap/"_s;

/// The largest of a StatusNotifierItem's pixmaps (IconPixmap,
/// AttentionIconPixmap: a(iiay), each ARGB32 in network byte order), or a
/// null image.
QImage largestPixmap(const QVariant &value)
{
    if (!value.canConvert<QDBusArgument>()) {
        return {};
    }
    const QDBusArgument arg = value.value<QDBusArgument>();
    if (arg.currentType() != QDBusArgument::ArrayType) {
        return {};
    }
    QImage best;
    arg.beginArray();
    while (!arg.atEnd()) {
        int w = 0;
        int h = 0;
        QByteArray data;
        arg.beginStructure();
        arg >> w >> h >> data;
        arg.endStructure();
        // Bounded: an app's bytes are not trusted with any size.
        if (w <= 0 || h <= 0 || w > 1024 || h > 1024 || data.size() < qsizetype(w) * h * 4 || qint64(w) * h <= qint64(best.width()) * best.height()) {
            continue;
        }
        QImage image(w, h, QImage::Format_ARGB32);
        const auto *src = reinterpret_cast<const uchar *>(data.constData());
        for (int y = 0; y < h; ++y) {
            auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < w; ++x) {
                const uchar *px = src + 4 * (qsizetype(y) * w + x);
                line[x] = qRgba(px[1], px[2], px[3], px[0]);
            }
        }
        best = image;
    }
    arg.endArray();
    return best;
}

/// Where `name` (.svg first, then the largest .png or .xpm) is under an
/// app's IconThemePath, laid out as an icon theme; "" when it is not.
/// Bounded (TP-03): every entry visited counts, folders too, so an app that
/// names /usr or $HOME cannot make the GUI thread walk the whole tree.
QString findAppIconFile(const QString &themePath, const QString &name)
{
    constexpr int maxEntries = 4000;
    static const QStringList vector{u"svg"_s, u"svgz"_s};
    static const QStringList raster{u"png"_s, u"xpm"_s};
    QString best;
    QSize bestSize;
    // No name filter: with one, QDirIterator skips what does not match inside
    // hasNext(), which the bound would not count.
    QDirIterator it(themePath, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    for (int n = 0; it.hasNext() && n < maxEntries; ++n) {
        const QString file = it.next();
        const QFileInfo info = it.fileInfo();
        if (!info.isFile() || info.completeBaseName() != name) {
            continue;
        }
        const QString suffix = info.suffix();
        if (vector.contains(suffix)) {
            return file;
        }
        if (!raster.contains(suffix)) {
            continue;
        }
        const QSize size = QImageReader(file).size();
        if (best.isEmpty() || size.width() * size.height() > bestSize.width() * bestSize.height()) {
            best = file;
            bestSize = size;
        }
    }
    return best;
}
} // namespace

/// An icon the app ships itself: `name` as an absolute file, or a file
/// named `name` under its IconThemePath (findAppIconFile). A null image
/// otherwise. Where it was found is kept by folder and name, so a NewIcon
/// does not search again; the file is read each time, as an app may write
/// its new icon over the same file. A miss is kept for 30 s.
QImage TrayHost::appIcon(const QString &themePath, const QString &name)
{
    constexpr qint64 maxBytes = 4 * 1024 * 1024;
    const QSize svgSize(64, 64);
    const auto load = [&](const QString &file) {
        const QFileInfo info(file);
        if (!info.isFile() || info.size() > maxBytes) {
            return QImage();
        }
        QImageReader reader(file);
        if (file.endsWith(u".svg"_s) || file.endsWith(u".svgz"_s)) {
            reader.setScaledSize(svgSize);
        }
        const QSize size = reader.size();
        if (size.isValid() && (size.width() > 1024 || size.height() > 1024)) {
            reader.setScaledSize(size.scaled(1024, 1024, Qt::KeepAspectRatio));
        }
        return reader.read();
    };
    if (name.isEmpty()) {
        return {};
    }
    if (QFileInfo(name).isAbsolute()) {
        return load(name);
    }
    // A name, not a path: nothing outside the app's folder.
    if (themePath.isEmpty() || name.contains(u'/') || name.startsWith(u'.')) {
        return {};
    }
    struct Found {
        QString file;
        qint64 at = 0;
    };
    static QHash<QString, Found> found;
    const QString key = themePath + u'\n' + name;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    auto hit = found.constFind(key);
    if (hit == found.cend() || (hit->file.isEmpty() && now - hit->at > 30000)) {
        if (found.size() >= 256) {
            found.clear();
        }
        hit = found.insert(key, Found{findAppIconFile(themePath, name), now});
    }
    return hit->file.isEmpty() ? QImage() : load(hit->file);
}

/// A name from the icon theme for an app whose own icon is a picture it
/// sends or ships (LW-36): its title or Id, as they are or in lower case, or
/// the Icon of a desktop entry by that name. "" when the theme has none.
QString TrayHost::themeIconFor(const QString &title, const QString &appId)
{
    QStringList names;
    for (const QString &n : {title, appId, title.toLower(), appId.toLower()}) {
        if (!n.isEmpty() && !n.contains(u'/') && !n.startsWith(u'.') && !names.contains(n)) {
            names << n;
        }
    }
    for (const QString &n : std::as_const(names)) {
        if (QIcon::hasThemeIcon(n)) {
            return n;
        }
    }
    for (const QString &n : std::as_const(names)) {
        QFile entry(QStandardPaths::locate(QStandardPaths::ApplicationsLocation, n + u".desktop"_s));
        if (!entry.open(QIODevice::ReadOnly | QIODevice::Text)) {
            continue;
        }
        bool main = false;
        for (int lines = 0; !entry.atEnd() && lines < 400; ++lines) {
            const QString line = QString::fromUtf8(entry.readLine()).trimmed();
            if (line.startsWith(u'[')) {
                main = line == u"[Desktop Entry]"_s;
            } else if (main && line.startsWith(u"Icon="_s)) {
                const QString icon = line.mid(5).trimmed();
                if (!icon.isEmpty() && !QFileInfo(icon).isAbsolute() && QIcon::hasThemeIcon(icon)) {
                    return icon;
                }
                break;
            }
        }
    }
    return {};
}

namespace
{
const QString watcherService = u"org.kde.StatusNotifierWatcher"_s;
const QString watcherPath = u"/StatusNotifierWatcher"_s;
const QString itemInterface = u"org.kde.StatusNotifierItem"_s;

/// Hooks (or unhooks) every signal TrayHost listens to on an item: the same
/// list for connect and disconnect, so nothing stays behind.
void hookItemSignals(bool on, QObject *host, const QString &service, const QString &path)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    for (const char *signal : {"NewTitle", "NewIcon", "NewAttentionIcon", "NewOverlayIcon", "NewToolTip", "NewStatus", "NewMenu"}) {
        // Any of them (NewStatus carries the status, which is read again anyway).
        if (on) {
            bus.connect(service, path, itemInterface, QString::fromLatin1(signal), host, SLOT(onItemChanged()));
        } else {
            bus.disconnect(service, path, itemInterface, QString::fromLatin1(signal), host, SLOT(onItemChanged()));
        }
    }
}

// "service", "service/path" or "/path" (from `sender`) as service and path.
std::pair<QString, QString> split(const QString &registered, const QString &sender = {})
{
    if (registered.startsWith(u'/')) {
        return {sender, registered};
    }
    const qsizetype slash = registered.indexOf(u'/');
    if (slash < 0) {
        return {registered, u"/StatusNotifierItem"_s};
    }
    return {registered.left(slash), registered.mid(slash)};
}
} // namespace

// ---- The watcher ------------------------------------------------------------

StatusNotifierWatcher::StatusNotifierWatcher(QObject *parent)
    : QObject(parent)
{
    new StatusNotifierWatcherAdaptor(this);
    m_watch = new QDBusServiceWatcher(this);
    m_watch->setConnection(QDBusConnection::sessionBus());
    m_watch->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_watch, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &service) {
        for (const QString &item : QStringList(m_items)) {
            if (item.section(u'/', 0, 0) == service) {
                m_items.removeAll(item);
                Q_EMIT itemUnregistered(item);
            }
        }
        m_hosts.removeAll(service);
        m_watch->removeWatchedService(service);
    });
}

bool StatusNotifierWatcher::start()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    return bus.registerObject(watcherPath, this) && bus.registerService(watcherService);
}

void StatusNotifierWatcher::registerItem(const QString &serviceOrPath)
{
    const QString sender = calledFromDBus() ? message().service() : QString();
    const auto [service, path] = split(serviceOrPath, sender);
    const QString item = service + path;
    if (service.isEmpty() || m_items.contains(item)) {
        return;
    }
    m_items << item;
    m_watch->addWatchedService(service);
    Q_EMIT itemRegistered(item);
}

void StatusNotifierWatcher::registerHost(const QString &service)
{
    if (!m_hosts.contains(service)) {
        m_hosts << service;
        m_watch->addWatchedService(service);
    }
    Q_EMIT hostRegistered();
}

StatusNotifierWatcherAdaptor::StatusNotifierWatcherAdaptor(StatusNotifierWatcher *watcher)
    : QDBusAbstractAdaptor(watcher)
    , m_watcher(watcher)
{
    connect(watcher, &StatusNotifierWatcher::itemRegistered, this, &StatusNotifierWatcherAdaptor::StatusNotifierItemRegistered);
    connect(watcher, &StatusNotifierWatcher::itemUnregistered, this, &StatusNotifierWatcherAdaptor::StatusNotifierItemUnregistered);
    connect(watcher, &StatusNotifierWatcher::hostRegistered, this, &StatusNotifierWatcherAdaptor::StatusNotifierHostRegistered);
}
QStringList StatusNotifierWatcherAdaptor::registeredItems() const
{
    return m_watcher->m_items;
}
bool StatusNotifierWatcherAdaptor::isHostRegistered() const
{
    return true; // this process is a host
}
void StatusNotifierWatcherAdaptor::RegisterStatusNotifierItem(const QString &service)
{
    m_watcher->registerItem(service);
}
void StatusNotifierWatcherAdaptor::RegisterStatusNotifierHost(const QString &service)
{
    m_watcher->registerHost(service);
}

// ---- The host ---------------------------------------------------------------

Q_LOGGING_CATEGORY(lcTray, "ticktock.timepiece.tray")

ActivePieWatch::ActivePieWatch(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_own(bus.baseService())
{
    const QString name = u"org.ticktock.ActivePie"_s;
    auto *w = new QDBusServiceWatcher(name, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) {
        ownerIs(owner);
    });
}

void ActivePieWatch::ownerIs(const QString &owner)
{
    if (!owner.isEmpty() && owner != m_own) {
        ++m_opened;
    }
}

TrayHost::TrayHost(QObject *parent)
    : QObject(parent)
{
    s_host = this;
    m_activePie = new ActivePieWatch(QDBusConnection::sessionBus(), this);
    QDBusConnection bus = QDBusConnection::sessionBus();
    const bool someoneWatches = bus.interface() && bus.interface()->isServiceRegistered(watcherService).value();
    if (!someoneWatches) {
        auto *w = new StatusNotifierWatcher(this);
        if (w->start()) {
            m_ownWatcher = w;
            connect(w, &StatusNotifierWatcher::itemRegistered, this, &TrayHost::addItem);
            connect(w, &StatusNotifierWatcher::itemUnregistered, this, &TrayHost::removeItem);
        } else {
            delete w;
        }
    }
    m_ownerWatch = new QDBusServiceWatcher(this);
    m_ownerWatch->setConnection(bus);
    m_ownerWatch->setWatchMode(QDBusServiceWatcher::WatchForOwnerChange);
    connect(m_ownerWatch, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &service, const QString &, const QString &newOwner) {
        for (Item &i : m_items) {
            if (i.service == service) {
                i.owner = newOwner;
            }
        }
    });
    // Announce this host, so items register (the specification's handshake).
    m_hostName = u"org.kde.StatusNotifierHost-%1"_s.arg(QCoreApplication::applicationPid());
    bus.registerService(m_hostName);
    if (m_ownWatcher) {
        m_ownWatcher->registerHost(m_hostName);
    } else {
        bus.connect(watcherService, watcherPath, watcherService, u"StatusNotifierItemRegistered"_s, this, SLOT(addItem(QString)));
        bus.connect(watcherService, watcherPath, watcherService, u"StatusNotifierItemUnregistered"_s, this, SLOT(removeItem(QString)));
        // kded may restart: a new owner of the watcher's name knows neither
        // this host nor our items, so register again and read its list.
        m_watcherWatch = new QDBusServiceWatcher(watcherService, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(m_watcherWatch, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &newOwner) {
            if (!newOwner.isEmpty()) {
                registerWithWatcher();
            }
        });
        registerWithWatcher();
    }
}

void TrayHost::registerWithWatcher()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    QDBusMessage get = QDBusMessage::createMethodCall(watcherService, watcherPath, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    get << watcherService << u"RegisteredStatusNotifierItems"_s;
    // Without blocking: a slow watcher (kded) never holds up The
    // Timepiece's start. An item that registers meanwhile arrives by
    // its signal; addItem() ignores one it already has. Replies and signals
    // of one watcher arrive in order, so the list is never older than an item
    // already added by a signal.
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(get, 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *pending) {
        pending->deleteLater();
        const QDBusMessage reply = pending->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
            return;
        }
        const QStringList listed = reply.arguments().first().value<QDBusVariant>().variant().toStringList();
        QSet<QString> present;
        for (const QString &item : listed) {
            const auto [service, path] = split(item);
            present.insert(service + path);
            addItem(item);
        }
        // Items the (new) watcher no longer lists are gone.
        QStringList gone;
        for (const Item &i : std::as_const(m_items)) {
            if (!present.contains(i.id)) {
                gone << i.id;
            }
        }
        for (const QString &id : gone) {
            removeItem(id);
        }
    });
    QDBusMessage reg = QDBusMessage::createMethodCall(watcherService, watcherPath, watcherService, u"RegisterStatusNotifierHost"_s);
    reg << m_hostName;
    bus.asyncCall(reg);
}

QVariantList TrayHost::items() const
{
    QVariantList out;
    for (const Item &i : m_items) {
        out << QVariantMap{{u"id"_s, i.id},
                           {u"appId"_s, i.appId},
                           {u"title"_s, i.title},
                           {u"icon"_s, i.icon},
                           {u"themeIcon"_s, i.themeIcon},
                           {u"status"_s, i.status},
                           {u"itemIsMenu"_s, i.itemIsMenu},
                           {u"category"_s, i.category}};
    }
    return out;
}

TrayHost::~TrayHost()
{
    if (s_host == this) {
        s_host = nullptr;
    }
}

QImage TrayHost::pixmap(const QString &icon)
{
    if (!s_host || !icon.startsWith(pixmapPrefix)) {
        return {};
    }
    for (const Item &i : std::as_const(s_host->m_items)) {
        if (i.icon == icon) {
            return i.pixmap;
        }
    }
    return {};
}

QStringList TrayHost::describe() const
{
    QStringList out;
    for (const Item &i : m_items) {
        out << u"%1 %2 [%3]"_s.arg(i.title.isEmpty() ? i.id : i.title, i.status, i.appId);
    }
    return out;
}

TrayHost::Item *TrayHost::find(const QString &id)
{
    for (Item &i : m_items) {
        if (i.id == id) {
            return &i;
        }
    }
    return nullptr;
}

void TrayHost::addItem(const QString &registered)
{
    const auto [service, path] = split(registered);
    const QString id = service + path;
    if (find(id)) {
        return;
    }
    Item item;
    item.id = id;
    item.service = service;
    item.path = path;
    // Signals come from the unique name: known at once for one, looked up
    // once (and followed) for a well-known name.
    const bool unique = service.startsWith(u':');
    if (unique) {
        item.owner = service;
    }
    m_items << item;
    hookItemSignals(true, this, service, path);
    if (!unique) {
        m_ownerWatch->addWatchedService(service);
        resolveOwner(id, service);
    }
    readItem(id);
}

void TrayHost::resolveOwner(const QString &id, const QString &service)
{
    QDBusMessage ask = QDBusMessage::createMethodCall(u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s, u"org.freedesktop.DBus"_s, u"GetNameOwner"_s);
    ask << service;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(ask), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, id](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        QDBusPendingReply<QString> reply = *call;
        Item *i = find(id);
        // Not when an owner change already told us (it is the newer news).
        if (i && !reply.isError() && i->owner.isEmpty()) {
            i->owner = reply.value();
        }
    });
}

void TrayHost::removeItem(const QString &registered)
{
    const auto [service, path] = split(registered);
    const QString id = service + path;
    const Item *item = find(id);
    if (!item) {
        return;
    }
    // Unhook the signals (each connect() adds a match rule to the bus
    // connection, and the daemon caps them), and stop following the name
    // unless another item of the same service remains.
    hookItemSignals(false, this, item->service, item->path);
    const QString itemService = item->service;
    m_items.removeIf([&](const Item &i) {
        return i.id == id;
    });
    const bool stillUsed = std::any_of(m_items.cbegin(), m_items.cend(), [&](const Item &i) {
        return i.service == itemService;
    });
    if (!stillUsed) {
        m_ownerWatch->removeWatchedService(itemService);
    }
    Q_EMIT itemsChanged();
}

void TrayHost::onItemChanged()
{
    const QString sender = message().service();
    // Signals arrive from the unique name (stored when the item was added,
    // so no bus call here); re-read every item of that owner.
    for (const Item &i : std::as_const(m_items)) {
        if (i.service == sender || (!i.owner.isEmpty() && i.owner == sender)) {
            readItem(i.id);
        }
    }
}

void TrayHost::readItem(const QString &id)
{
    Item *item = find(id);
    if (!item) {
        return;
    }
    QDBusMessage get = QDBusMessage::createMethodCall(item->service, item->path, u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
    get << itemInterface;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(get), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, id](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        QDBusPendingReply<QVariantMap> reply = *call;
        Item *i = find(id);
        if (!i || reply.isError()) {
            return;
        }
        const QVariantMap p = reply.value();
        i->appId = p.value(u"Id"_s).toString();
        i->title = p.value(u"Title"_s).toString();
        if (i->title.isEmpty()) {
            i->title = p.value(u"Id"_s).toString();
        }
        i->status = p.value(u"Status"_s).toString();
        i->category = p.value(u"Category"_s).toString();
        // The icon theme's icon by name, else the app's own icon (an
        // absolute file, or one in its IconThemePath), else its pixmap (open
        // point 17, formerly the title's first letter), else the name as it
        // is. Asking for attention, the attention icon first.
        const bool attention = i->status == u"NeedsAttention"_s;
        const QString name = p.value(u"IconName"_s).toString();
        const QString attentionName = attention ? p.value(u"AttentionIconName"_s).toString() : QString();
        const QString themePath = p.value(u"IconThemePath"_s).toString();
        const auto themed = [](const QString &n) {
            return !n.isEmpty() && QIcon::hasThemeIcon(n) && !QFileInfo(n).isAbsolute();
        };
        i->pixmap = QImage();
        i->icon.clear();
        const auto pick = [&](const QString &iconName, const QVariant &pixmaps) {
            if (themed(iconName)) {
                i->icon = iconName;
                return true;
            }
            i->pixmap = appIcon(themePath, iconName);
            if (i->pixmap.isNull()) {
                i->pixmap = largestPixmap(pixmaps);
            }
            return !i->pixmap.isNull();
        };
        if (!(attention && pick(attentionName, p.value(u"AttentionIconPixmap"_s))) && !pick(name, p.value(u"IconPixmap"_s))) {
            i->icon = attentionName.isEmpty() ? name : attentionName;
        }
        if (!i->pixmap.isNull()) {
            // A new name each time, so the image is read again.
            i->icon = pixmapPrefix + QString::number(++s_pixmapSerial);
        }
        // For pies, which draw icon theme names only: the icon's own name,
        // else one the theme has for the app (LW-36).
        i->themeIcon = themed(i->icon) ? i->icon : themeIconFor(i->title, i->appId);
        i->itemIsMenu = p.value(u"ItemIsMenu"_s).toBool();
        i->menuPath = p.value(u"Menu"_s).value<QDBusObjectPath>().path();
        Q_EMIT itemsChanged();
    });
}

QString TrayHost::menuJson(const QString &id)
{
    const Item *i = find(id);
    return i ? menuDocument(*i, fetchDBusMenuLayout(i->service, i->menuPath)) : QString();
}

void TrayHost::requestMenu(const QString &id)
{
    const Item *i = find(id);
    if (!i) {
        QMetaObject::invokeMethod(this, [this, id] { Q_EMIT menuReady(id, {}); }, Qt::QueuedConnection);
        return;
    }
    const int mark = m_activePie->mark();
    // Heard from before the menu is read, so no change is missed.
    const std::shared_ptr<Followed> opening = watchMenu(id, i->service, i->menuPath);
    fetchDBusMenuLayoutAsync(i->service, i->menuPath, this, [this, id, mark, opening](const QVariant &layout) {
        // Another program's pie opened meanwhile: the person moved on, and
        // opening this one would close theirs (one pie at a time).
        if (m_activePie->otherOpenedSince(mark)) {
            qCInfo(lcTray) << "tray: another pie opened while" << id << "'s menu was read; not opening it";
            Q_EMIT menuReady(id, QString());
            return;
        }
        // The item may have gone, or changed, while the menu was read.
        const Item *now = find(id);
        const QString json = now ? menuDocument(*now, layout, opening.get()) : QString();
        m_opening = opening;
        Q_EMIT menuReady(id, json);
        m_opening.reset(); // no pie opened with it: nothing to follow
    });
}

#ifdef TICKTOCK_TIMEPIECE_HAVE_CONTEXTPIES
namespace cp = ticktock::contextpies;

struct TrayHost::Followed {
    QString id, service, menuPath;
    cp::TranslateOptions options; ///< As its pie opened, without the memory.
    bool remembered = false; ///< Laid out with the slot memory.
    cp::SourceMenu opened; ///< The menu as its pie opened with it.
    QString document; ///< What the pie shows.
    std::unique_ptr<cp::MenuWatch> watch;
};

namespace
{
/// PLACEHOLDER location, tick-tock-context-pies' own (its docs/dbus-api.md).
QString slotMemoryPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/tick-tock/context-pie-slots"_s;
}

/// The app's menu for the translator. Every leaf is "tray.menu", with the
/// DBusMenu id as its ref.
cp::SourceMenu sourceMenu(const cp::DBusMenuNode &node, const QString &service, const QString &menuPath, const QString &id)
{
    cp::SourceMenu menu = cp::dbusMenuSource(node, service, menuPath);
    menu.actionType = "tray.menu";
    menu.actionArgs = {{"item", id.toStdString()}};
    return menu;
}

QVariantList slicesOf(const QList<cp::LateChange> &changes)
{
    QVariantList out;
    for (const cp::LateChange &change : changes) {
        out << QVariantMap{{u"path"_s, change.path}, {u"item"_s, QString::fromUtf8(QJsonDocument(change.item).toJson(QJsonDocument::Compact))}};
    }
    return out;
}
}
#else
struct TrayHost::Followed {
};
#endif

std::shared_ptr<TrayHost::Followed> TrayHost::watchMenu(const QString &id, const QString &service, const QString &menuPath)
{
#ifdef TICKTOCK_TIMEPIECE_HAVE_CONTEXTPIES
    auto followed = std::make_shared<Followed>();
    followed->id = id;
    followed->service = service;
    followed->menuPath = menuPath;
    // The watch is the Followed's own, and goes with it.
    followed->watch = std::make_unique<cp::MenuWatch>(service, menuPath, [this, f = followed.get()](const cp::DBusMenuNode &node) {
        const auto changes = cp::followMenu(f->document, sourceMenu(node, f->service, f->menuPath, f->id), f->opened, [f](const cp::SourceMenu &menu) {
            // The same places again, and nothing written.
            cp::TranslateOptions options = f->options;
            cp::SlotMemory memory;
            if (f->remembered) {
                if (QFile in(slotMemoryPath()); in.open(QIODevice::ReadOnly)) {
                    memory.load(in.readAll().toStdString());
                }
                options.memory = &memory;
            }
            return QString::fromStdString(cp::toMenuDocument(cp::translate(menu, options)));
        });
        if (changes.isEmpty()) {
            return;
        }
        QList<QStringList> paths;
        for (const cp::LateChange &change : changes) {
            paths << change.path;
        }
        qCDebug(lcTray) << "tray:" << f->id << "changed" << paths;
        Q_EMIT menuChanged(f->id, f->document, slicesOf(changes + cp::around(f->document, paths)));
    });
    return followed;
#else
    Q_UNUSED(id)
    Q_UNUSED(service)
    Q_UNUSED(menuPath)
    return nullptr;
#endif
}

void TrayHost::followMenu(const QString &id)
{
#ifdef TICKTOCK_TIMEPIECE_HAVE_CONTEXTPIES
    m_followed.reset();
    if (m_opening && m_opening->id == id && !m_opening->document.isEmpty()) {
        m_followed = m_opening;
        m_followed->watch->start();
    }
#else
    Q_UNUSED(id)
#endif
}

void TrayHost::unfollowMenu()
{
    m_followed.reset();
}

void TrayHost::menuSwitched(const QVariantMap &args, bool checked)
{
#ifdef TICKTOCK_TIMEPIECE_HAVE_CONTEXTPIES
    if (!m_followed) {
        return;
    }
    const QList<QStringList> paths = cp::setSwitches(m_followed->document, args, checked);
    m_followed->watch->chosen();
    // Later: the pie is still at the flip itself.
    QTimer::singleShot(0, this, [this, paths, document = m_followed->document, flipped = std::weak_ptr(m_followed)] {
        const auto f = flipped.lock();
        if (f && f == m_followed && f->document == document) {
            Q_EMIT menuChanged(f->id, document, slicesOf(cp::around(document, paths)));
        }
    });
#else
    Q_UNUSED(args)
    Q_UNUSED(checked)
#endif
}

QString TrayHost::menuDocument(const Item &item, const QVariant &layout, Followed *followed) const
{
    if (!layout.isValid()) {
        return {};
    }
    const Item *i = &item;
    // PLACEHOLDER status line under the app's name in the hub (rule 4.14).
    const QString status = i->status == u"NeedsAttention"_s ? u"Needs attention"_s : i->status == u"Active"_s ? u"Active"_s : QString();
#ifdef TICKTOCK_TIMEPIECE_HAVE_CONTEXTPIES
    // tick-tock-context-pies' reader and translator (rules 2.29, 2.30, 2.37):
    // stable slice ids from the labels, the default first and destructive
    // items at the fan's far end, and slot memory by the item's own Id, shared
    // with tick-tock-context-pies' ShowTrayMenu (same file, same key). Every
    // leaf stays "tray.menu", with the DBusMenu id as its ref.
    const cp::DBusMenuNode node = cp::readDBusMenuLayout(layout.value<QDBusArgument>());
    cp::SourceMenu menu = sourceMenu(node, i->service, i->menuPath, i->id);
    if (menu.items.empty()) {
        return {};
    }
    menu.title = (i->title.isEmpty() ? i->appId : i->title).toStdString();
    menu.description = status.toStdString();
    const QString memoryPath = slotMemoryPath();
    QDir().mkpath(QFileInfo(memoryPath).absolutePath());
    cp::TranslateOptions options;
    options.app = (i->appId.isEmpty() ? i->id : i->appId).toStdString();
    options.targetKind = "tray";
    options.shape = cp::Shape::Fan;
    std::string document;
    // Locked read-modify-write, shared with tick-tock-context-pies (both
    // processes write the file).
    const bool remembered = cp::updateSlotMemory(memoryPath, [&](cp::SlotMemory &memory) {
        options.memory = &memory;
        document = cp::toMenuDocument(cp::translate(menu, options));
    });
    if (!remembered) {
        // The file stayed locked: the pie opens all the same, without memory.
        qWarning("tick-tock-timepiece: the tray slot memory stayed locked; the pie opens without it");
        options.memory = nullptr;
        document = cp::toMenuDocument(cp::translate(menu, options));
    }
    if (followed && followed->service == i->service && followed->menuPath == i->menuPath) {
        options.memory = nullptr; // it was this function's
        followed->options = options;
        followed->remembered = remembered;
        followed->opened = menu;
        followed->document = QString::fromStdString(document);
    }
    return QString::fromStdString(document);
#else
    Q_UNUSED(followed)
    return dbusMenuDocument(readDBusMenuLayout(layout.value<QDBusArgument>()), i->id, i->title, status);
#endif
}

void TrayHost::activate(const QString &id, int x, int y)
{
    Item *i = find(id);
    if (!i) {
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(i->service, i->path, itemInterface, u"Activate"_s);
    call << x << y;
    QDBusConnection::sessionBus().asyncCall(call);
}

void TrayHost::menuEvent(const QString &id, int menuItemId)
{
    if (Item *i = find(id)) {
        sendDBusMenuClicked(i->service, i->menuPath, menuItemId);
    }
}
