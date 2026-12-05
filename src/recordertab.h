#ifndef RECORDERTAB_H
#define RECORDERTAB_H

#include <QProcess>
#include <QPixmap>
#include <QRect>
#include <QSize>
#include <QVariantMap>
#include <QWidget>

class QButtonGroup;
class QCheckBox;
class QByteArray;
class QComboBox;
class QLabel;
class QProgressBar;
class QSlider;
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

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

signals:
    void titleChanged(const QString &title);

private slots:
    void onRecordClicked();
    void chooseRegion();
    void browseFolder();
    void onScreenshotResponse(uint code, const QVariantMap &results);
    void refreshSuggestions();
    void onPortalReady(uint nodeId, QSize streamSize, QRect streamGeometry);
    void onPortalFailed(const QString &message);
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);
    void editLastCapture();
    void placeEditButton();
    void showEditButton();

private:
    enum class State { Idle, Starting, Recording, Stopping };

    void loadSettings();
    void showSelector(const QPixmap &background);
    void beginEncoding(uint nodeId, QSize streamSize);
    void startCountdown(uint nodeId, QSize streamSize);
    void cancelCountdown();
    void setState(State s);
    void updateUi();
    void setStatus(const QString &text);
    void setStatusLink(const QString &prefix, const QString &path);
    void consumePreview();
    void clearPreview();
    QString extension() const;
    QString plannedPath() const;
    QString uniqueOutputPath() const;
    void populateAudioSources();
    void restartMeter();
    void stopMeter();
    void consumeMeter();
    double audioGain() const;
    QStringList buildPipeline(uint nodeId, QSize streamSize, const QString &outPath);

    State m_state = State::Idle;
    ScreenCastPortal *m_portal = nullptr;
    QProcess *m_proc = nullptr;
    QString m_outPath;
    QRect m_region;
    QSize m_regionScreen;
    QRect m_regionScreenGeometry; // logical geometry of the screen the region was drawn on
    qreal m_regionDpr = 1.0;
    bool m_selecting = false;
    QString m_shotPath;
    QPixmap m_shot;        // desktop screenshot taken for region selection
    QPixmap m_regionShot;  // cropped static preview of the chosen region
    QSpinBox *m_delay = nullptr;
    QTimer *m_countTimer = nullptr;
    QLabel *m_countOverlay = nullptr;
    int m_countLeft = 0;
    qint64 m_elapsedStart = 0;
    QTimer *m_clock = nullptr;

    QCheckBox *m_audio = nullptr;
    QComboBox *m_audioSrc = nullptr;
    QSlider *m_volume = nullptr;
    QLabel *m_volumeLabel = nullptr;
    QProgressBar *m_meter = nullptr;
    QProcess *m_meterProc = nullptr;
    QByteArray m_meterBuf;
    QString m_pendingPath;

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
    QString m_lastCapture; // most recent finished recording, editable via the Edit button
    QPushButton *m_edit = nullptr;
    QSize m_previewSize;
    QByteArray m_previewBuf;
};

#endif // RECORDERTAB_H
