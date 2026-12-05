#ifndef RECORDERTAB_H
#define RECORDERTAB_H

#include <QProcess>
#include <QRect>
#include <QSize>
#include <QWidget>

class QButtonGroup;
class QCheckBox;
class QByteArray;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTimer;
class ScreenCastPortal;

// One self-contained screencast recorder (own portal session + own encoder process).
class RecorderTab : public QWidget {
    Q_OBJECT
public:
    explicit RecorderTab(QWidget *parent = nullptr);
    ~RecorderTab() override;

    bool isBusy() const { return m_state != State::Idle; }
    void stopRecording();

signals:
    void titleChanged(const QString &title);

private slots:
    void onRecordClicked();
    void chooseRegion();
    void browseFolder();
    void refreshSuggestions();
    void onPortalReady(uint nodeId, QSize streamSize);
    void onPortalFailed(const QString &message);
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);

private:
    enum class State { Idle, Starting, Recording, Stopping };

    void setState(State s);
    void updateUi();
    void setStatus(const QString &text);
    void setStatusLink(const QString &prefix, const QString &path);
    void consumePreview();
    void clearPreview();
    QString extension() const;
    QString uniqueOutputPath() const;
    QStringList buildPipeline(uint nodeId, QSize streamSize, const QString &outPath);

    State m_state = State::Idle;
    ScreenCastPortal *m_portal = nullptr;
    QProcess *m_proc = nullptr;
    QString m_outPath;
    QRect m_region;
    QSize m_regionScreen;
    qint64 m_elapsedStart = 0;
    QTimer *m_clock = nullptr;

    QLineEdit *m_name = nullptr;
    QLineEdit *m_folder = nullptr;
    QPushButton *m_fullBtn = nullptr;
    QPushButton *m_regionBtn = nullptr;
    QLabel *m_regionLabel = nullptr;
    QComboBox *m_format = nullptr;
    QComboBox *m_quality = nullptr;
    QSpinBox *m_fps = nullptr;
    QCheckBox *m_cursor = nullptr;
    QPushButton *m_record = nullptr;
    QLabel *m_status = nullptr;
    QWidget *m_settings = nullptr;
    QLabel *m_preview = nullptr;
    QString m_savedPath;
    QSize m_previewSize;
    QByteArray m_previewBuf;
};

#endif // RECORDERTAB_H
