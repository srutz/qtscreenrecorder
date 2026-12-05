#include "screencastportal.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDBusPendingReply>
#include <QRandomGenerator>
#include <QSettings>

namespace {
const char *kService = "org.freedesktop.portal.Desktop";
const char *kPath = "/org/freedesktop/portal/desktop";
const char *kScreenCast = "org.freedesktop.portal.ScreenCast";
const char *kRequest = "org.freedesktop.portal.Request";

struct PortalStream {
    uint nodeId = 0;
    QVariantMap props;
};

const QDBusArgument &operator>>(const QDBusArgument &arg, PortalStream &s)
{
    arg.beginStructure();
    arg >> s.nodeId >> s.props;
    arg.endStructure();
    return arg;
}

QString newToken()
{
    return QStringLiteral("qsr%1").arg(QRandomGenerator::global()->generate(), 0, 16);
}
} // namespace

ScreenCastPortal::ScreenCastPortal(QObject *parent)
    : QObject(parent)
{
    QString sender = QDBusConnection::sessionBus().baseService();
    sender.remove(':');
    sender.replace('.', '_');
    m_senderToken = sender;
}

ScreenCastPortal::~ScreenCastPortal()
{
    close();
}

void ScreenCastPortal::listen(const QString &token)
{
    unlisten();
    m_listenPath = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(m_senderToken, token);
    QDBusConnection::sessionBus().connect(kService, m_listenPath, kRequest, "Response", this,
                                          SLOT(onResponse(uint, QVariantMap)));
}

void ScreenCastPortal::unlisten()
{
    if (m_listenPath.isEmpty())
        return;
    QDBusConnection::sessionBus().disconnect(kService, m_listenPath, kRequest, "Response", this,
                                             SLOT(onResponse(uint, QVariantMap)));
    m_listenPath.clear();
}

bool ScreenCastPortal::call(const QString &method, const QVariantList &args, const QString &token)
{
    listen(token); // subscribe before calling to avoid missing the response
    QDBusMessage msg = QDBusMessage::createMethodCall(kService, kPath, kScreenCast, method);
    msg.setArguments(args);
    const QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 5000);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        fail(tr("Portal call %1 failed: %2").arg(method, reply.errorMessage()));
        return false;
    }
    return true;
}

void ScreenCastPortal::start(bool allowWindows, bool embedCursor)
{
    close();
    m_allowWindows = allowWindows;
    m_embedCursor = embedCursor;

    if (!QDBusConnection::sessionBus().interface()->isServiceRegistered(kService)) {
        fail(tr("xdg-desktop-portal is not running; cannot capture the screen on Wayland."));
        return;
    }
    m_step = Step::CreateSession;
    const QString token = newToken();
    QVariantMap opts;
    opts["handle_token"] = token;
    opts["session_handle_token"] = newToken();
    call("CreateSession", {opts}, token);
}

void ScreenCastPortal::onResponse(uint code, const QVariantMap &results)
{
    unlisten();
    if (code != 0) {
        const bool cancelled = (code == 1);
        fail(cancelled ? tr("Screen selection was cancelled.") : tr("The portal request failed."));
        return;
    }

    switch (m_step) {
    case Step::CreateSession: {
        m_session = results.value("session_handle").toString();
        m_step = Step::SelectSources;
        const QString token = newToken();
        QVariantMap opts;
        opts["handle_token"] = token;
        opts["types"] = uint(m_allowWindows ? 3 : 1); // 1 = monitor, 2 = window
        opts["multiple"] = false;
        opts["cursor_mode"] = uint(m_embedCursor ? 2 : 1); // 2 = embedded, 1 = hidden
        // Remember the user's choice so the picker only appears once (portal ScreenCast v4+).
        opts["persist_mode"] = uint(2); // persist until explicitly revoked
        const QString saved = QSettings().value(tokenKey()).toString();
        if (!saved.isEmpty())
            opts["restore_token"] = saved;
        call("SelectSources", {QVariant::fromValue(QDBusObjectPath(m_session)), opts}, token);
        break;
    }
    case Step::SelectSources: {
        m_step = Step::Start;
        const QString token = newToken();
        QVariantMap opts;
        opts["handle_token"] = token;
        call("Start", {QVariant::fromValue(QDBusObjectPath(m_session)), QString(), opts}, token);
        break;
    }
    case Step::Start: {
        m_step = Step::Idle;
        const QDBusArgument arg = results.value("streams").value<QDBusArgument>();
        QList<PortalStream> streams;
        arg.beginArray();
        while (!arg.atEnd()) {
            PortalStream s;
            arg >> s;
            streams << s;
        }
        arg.endArray();
        if (streams.isEmpty()) {
            fail(tr("The portal returned no stream."));
            return;
        }

        const QString newToken = results.value("restore_token").toString();
        if (!newToken.isEmpty())
            QSettings().setValue(tokenKey(), newToken); // tokens are single-use; keep the fresh one

        auto readPair = [](const QVariant &v, int &a, int &b) {
            if (!v.canConvert<QDBusArgument>())
                return false;
            const QDBusArgument da = v.value<QDBusArgument>();
            da.beginStructure();
            da >> a >> b;
            da.endStructure();
            return true;
        };
        int w = 0, h = 0, x = 0, y = 0;
        const bool hasSize = readPair(streams.first().props.value("size"), w, h);
        const bool hasPos = readPair(streams.first().props.value("position"), x, y);
        const QSize size = hasSize ? QSize(w, h) : QSize();
        const QRect geometry = (hasSize && hasPos) ? QRect(QPoint(x, y), size) : QRect();

        QDBusMessage msg = QDBusMessage::createMethodCall(kService, kPath, kScreenCast, "OpenPipeWireRemote");
        msg.setArguments({QVariant::fromValue(QDBusObjectPath(m_session)), QVariantMap()});
        const QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 5000);
        if (reply.type() == QDBusMessage::ErrorMessage || reply.arguments().isEmpty()) {
            fail(tr("OpenPipeWireRemote failed: %1").arg(reply.errorMessage()));
            return;
        }
        m_fd = reply.arguments().first().value<QDBusUnixFileDescriptor>();
        emit ready(streams.first().nodeId, size, geometry);
        break;
    }
    case Step::Idle:
        break;
    }
}

QString ScreenCastPortal::tokenKey() const
{
    // a monitor-only grant and a monitor-or-window grant are separate permissions
    return m_allowWindows ? QStringLiteral("portal/restoreToken/any") : QStringLiteral("portal/restoreToken/monitor");
}

void ScreenCastPortal::forgetRestoreToken()
{
    QSettings().remove(tokenKey());
}

void ScreenCastPortal::fail(const QString &message)
{
    close();
    emit failed(message);
}

void ScreenCastPortal::close()
{
    unlisten();
    if (!m_session.isEmpty()) {
        QDBusMessage msg = QDBusMessage::createMethodCall(kService, m_session, "org.freedesktop.portal.Session", "Close");
        QDBusConnection::sessionBus().asyncCall(msg);
        m_session.clear();
    }
    m_fd = QDBusUnixFileDescriptor();
    m_step = Step::Idle;
}
