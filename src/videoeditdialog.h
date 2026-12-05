#ifndef VIDEOEDITDIALOG_H
#define VIDEOEDITDIALOG_H

#include <QDialog>
#include <QElapsedTimer>
#include <QImage>
#include <QList>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QtGlobal>

class QButtonGroup;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QProcess;
class QProgressBar;
class QSpinBox;
class QPushButton;
class QTimer;
class QWidget;

struct TimeRange {
    double start = 0;
    double end = 0;
};

// Shows the current frame, rotated, with an optional draggable crop rectangle.
class CropView : public QWidget {
    Q_OBJECT
public:
    explicit CropView(QWidget *parent = nullptr);

    void setFrame(const QImage &img);
    void setFullSize(QSize s); // size of the unrotated video frame in pixels
    void setRotation(int degrees);
    int rotation() const { return m_rot; }
    QSize displaySize() const; // rotated size in video pixels
    void setCropMode(bool on);
    bool cropMode() const { return m_cropMode; }
    void setAspect(double ratio); // 0 = free
    void resetCrop();
    bool isCropped() const;
    QRect cropRect() const; // even-sized, in displayed video pixels

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    enum Handle : quint8 { None = 0, L = 1, R = 2, T = 4, B = 8, Move = 16 };
    QRectF target() const; // where the displayed frame is painted
    QRectF cropOnWidget() const;
    int hitTest(const QPointF &p) const;
    QRectF resized(const QRectF &start, int handle, QPointF delta) const;

    QImage m_frame;
    QSize m_full;
    int m_rot = 0;
    bool m_cropMode = false;
    double m_aspect = 0;
    QRectF m_crop; // displayed video pixels
    int m_handle = None;
    QPointF m_pressPos;
    QRectF m_pressCrop;
};

class TimelineBar : public QWidget {
    Q_OBJECT
public:
    explicit TimelineBar(QWidget *parent = nullptr);

    void setDuration(double d);
    void setTime(double t);
    void setCuts(const QList<TimeRange> &c);
    void setSelection(bool has, TimeRange r);

signals:
    void seekRequested(double t);
    void selectionDragged(double start, double end);
    void selectionCleared();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    double timeAt(double x) const;

    double m_duration = 0;
    double m_time = 0;
    QList<TimeRange> m_cuts;
    bool m_hasSel = false;
    TimeRange m_sel;
    bool m_pressed = false;
    bool m_moved = false;
    double m_t0 = 0;
    double m_x0 = 0;
};

// Trim / cut / rotate / crop a finished recording. Export is done with ffmpeg.
class VideoEditDialog : public QDialog {
    Q_OBJECT
public:
    explicit VideoEditDialog(const QString &path, QWidget *parent = nullptr);
    ~VideoEditDialog() override;

    // external programs the editor needs that are not on PATH
    static QStringList missingTools();

signals:
    void exported(const QString &path);

private:
    void probe();
    void requestFrame(double t, bool full = false);
    void startFrame(double t, bool full);
    void setTime(double t, bool request = true);
    void togglePlay();
    void tickPlay();
    void commitCuts(const QList<TimeRange> &next);
    void undo();
    void cutSelection();
    void keepSelection();
    void rotate(int delta);
    void refreshUi();
    void rebuildCutChips();
    QList<TimeRange> keptRanges() const;
    double keptLength() const;
    bool hasEdits() const;
    bool isGif() const;
    QString outputPath() const;
    QStringList buildArgs(const QString &out) const;
    void startExport();
    void cancelExport();

    QString m_path;
    QString m_ext;
    double m_duration = 0;
    bool m_hasAudio = false;
    double m_time = 0;
    bool m_hasSel = false;
    TimeRange m_sel;
    QList<TimeRange> m_cuts;
    QList<QList<TimeRange>> m_history;

    // frame loading: one ffmpeg at a time, newest request wins
    QProcess *m_frameProc = nullptr;
    bool m_frameBusy = false;
    bool m_framePending = false;
    double m_pendingT = 0;
    bool m_pendingFull = false;
    bool m_frameFull = false;

    QTimer *m_playTimer = nullptr;
    QElapsedTimer m_playClock;
    double m_playBase = 0;
    bool m_playing = false;

    QProcess *m_export = nullptr;
    QString m_exportOut;
    QString m_exportLog;
    bool m_exportCancelled = false;

    CropView *m_view = nullptr;
    TimelineBar *m_bar = nullptr;
    QLabel *m_timeLabel = nullptr;
    QPushButton *m_play = nullptr;
    QPushButton *m_in = nullptr;
    QPushButton *m_out = nullptr;
    QPushButton *m_cut = nullptr;
    QPushButton *m_keep = nullptr;
    QPushButton *m_undo = nullptr;
    QPushButton *m_rotL = nullptr;
    QPushButton *m_rotR = nullptr;
    QPushButton *m_cropBtn = nullptr;
    QWidget *m_aspectRow = nullptr;
    QButtonGroup *m_aspectGroup = nullptr;
    QWidget *m_chips = nullptr;
    QHBoxLayout *m_chipLay = nullptr;
    QComboBox *m_quality = nullptr;
    QComboBox *m_format = nullptr;
    QComboBox *m_gifWidth = nullptr;
    QSpinBox *m_gifFps = nullptr;
    QWidget *m_gifOpts = nullptr;
    QPushButton *m_exportBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_status = nullptr;
};

#endif // VIDEOEDITDIALOG_H
