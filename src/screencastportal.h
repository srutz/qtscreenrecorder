#ifndef SCREENCASTPORTAL_H
#define SCREENCASTPORTAL_H

#include <QDBusUnixFileDescriptor>
#include <QObject>
#include <QRect>
#include <QSize>
#include <QVariantMap>

// Wraps org.freedesktop.portal.ScreenCast (Wayland-native screen capture).
// Flow: CreateSession -> SelectSources -> Start -> OpenPipeWireRemote.
class ScreenCastPortal : public QObject {
    Q_OBJECT
public:
    explicit ScreenCastPortal(QObject *parent = nullptr);
    ~ScreenCastPortal() override;

    // allowWindows: let the user also pick a window instead of a monitor only.
    void start(bool allowWindows, bool embedCursor);
    void close();
    // Drop the saved grant so the next start() shows the picker again.
    void forgetRestoreToken();

    int pipeWireFd() const { return m_fd.isValid() ? m_fd.fileDescriptor() : -1; }

signals:
    // streamGeometry: position/size in compositor coordinates, null if the portal did not report it
    void ready(uint nodeId, QSize streamSize, QRect streamGeometry);
    void failed(const QString &message);

private slots:
    void onResponse(uint code, const QVariantMap &results);

private:
    enum class Step { Idle, CreateSession, SelectSources, Start };
    bool call(const QString &method, const QVariantList &args, const QString &token);
    void fail(const QString &message);
    void listen(const QString &token);
    void unlisten();
    QString tokenKey() const;

    Step m_step = Step::Idle;
    QString m_session;
    QString m_listenPath;
    QString m_senderToken;
    bool m_allowWindows = false;
    bool m_embedCursor = true;
    QDBusUnixFileDescriptor m_fd;
};

#endif // SCREENCASTPORTAL_H
