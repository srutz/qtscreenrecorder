#include "videoeditdialog.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {
constexpr double kMinLen = 0.05;
constexpr double kMinCrop = 16;

QString fmt(double t)
{
    const int m = int(t / 60);
    const double s = t - m * 60;
    return QStringLiteral("%1:%2").arg(m).arg(s, 5, 'f', 2, QLatin1Char('0'));
}

// sorted, non-overlapping
QList<TimeRange> addCut(QList<TimeRange> cuts, TimeRange r)
{
    cuts.append(r);
    std::sort(cuts.begin(), cuts.end(), [](const TimeRange &a, const TimeRange &b) { return a.start < b.start; });
    QList<TimeRange> out;
    for (const TimeRange &c : std::as_const(cuts)) {
        if (!out.isEmpty() && c.start <= out.last().end)
            out.last().end = std::max(out.last().end, c.end);
        else
            out.append(c);
    }
    return out;
}

QString num(double v)
{
    return QString::number(v, 'f', 3);
}
} // namespace

// ───────────────────────────── CropView ─────────────────────────────

CropView::CropView(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(480, 270);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMouseTracking(true);
}

QSize CropView::displaySize() const
{
    return m_rot % 180 == 0 ? m_full : QSize(m_full.height(), m_full.width());
}

void CropView::setFrame(const QImage &img)
{
    m_frame = img;
    update();
}

void CropView::setFullSize(QSize s)
{
    m_full = s;
    resetCrop();
}

void CropView::setRotation(int degrees)
{
    m_rot = ((degrees % 360) + 360) % 360;
    m_aspect = 0;
    resetCrop();
}

void CropView::setCropMode(bool on)
{
    m_cropMode = on;
    update();
}

void CropView::setAspect(double ratio)
{
    m_aspect = ratio;
    if (ratio <= 0 || m_crop.isEmpty())
        return;
    const QSizeF d = displaySize();
    const QPointF c = m_crop.center();
    double w = m_crop.width();
    double h = w / ratio;
    if (h > m_crop.height()) {
        h = m_crop.height();
        w = h * ratio;
    }
    QRectF r(c.x() - w / 2, c.y() - h / 2, w, h);
    r.moveLeft(std::clamp(r.left(), 0.0, d.width() - w));
    r.moveTop(std::clamp(r.top(), 0.0, d.height() - h));
    m_crop = r;
    update();
}

void CropView::resetCrop()
{
    m_crop = QRectF(QPointF(0, 0), QSizeF(displaySize()));
    update();
}

QRect CropView::cropRect() const
{
    const QSize d = displaySize();
    auto even = [](double n) { return std::max(2, int(std::floor(n / 2)) * 2); };
    int w = std::min(even(m_crop.width()), d.width() & ~1);
    int h = std::min(even(m_crop.height()), d.height() & ~1);
    int x = std::clamp(int(std::lround(m_crop.x())), 0, std::max(0, d.width() - w));
    int y = std::clamp(int(std::lround(m_crop.y())), 0, std::max(0, d.height() - h));
    return QRect(x, y, w, h);
}

bool CropView::isCropped() const
{
    if (m_crop.isEmpty())
        return false;
    const QSize d = displaySize();
    return std::lround(m_crop.x()) != 0 || std::lround(m_crop.y()) != 0 || std::lround(m_crop.width()) != d.width()
           || std::lround(m_crop.height()) != d.height();
}

QRectF CropView::target() const
{
    const QSizeF d = displaySize();
    if (d.isEmpty())
        return QRectF();
    const QRectF avail = QRectF(rect()).adjusted(12, 12, -12, -12);
    const double s = std::min(avail.width() / d.width(), avail.height() / d.height());
    const QSizeF sz(d.width() * s, d.height() * s);
    return QRectF(avail.center().x() - sz.width() / 2, avail.center().y() - sz.height() / 2, sz.width(), sz.height());
}

QRectF CropView::cropOnWidget() const
{
    const QRectF t = target();
    const QSizeF d = displaySize();
    if (t.isEmpty() || d.isEmpty())
        return QRectF();
    const double s = t.width() / d.width();
    return QRectF(t.x() + m_crop.x() * s, t.y() + m_crop.y() * s, m_crop.width() * s, m_crop.height() * s);
}

void CropView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(24, 24, 27));
    const QRectF t = target();
    if (t.isEmpty()) {
        p.setPen(QColor(160, 160, 165));
        p.drawText(rect(), Qt::AlignCenter, tr("Loading…"));
        return;
    }
    if (!m_frame.isNull()) {
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.save();
        p.translate(t.center());
        p.rotate(m_rot);
        const bool upright = m_rot % 180 == 0;
        const double w = upright ? t.width() : t.height();
        const double h = upright ? t.height() : t.width();
        p.drawImage(QRectF(-w / 2, -h / 2, w, h), m_frame);
        p.restore();
    }
    if (m_cropMode || isCropped()) {
        const QRectF c = cropOnWidget();
        QPainterPath dim;
        dim.addRect(t);
        QPainterPath hole;
        hole.addRect(c);
        p.fillPath(dim.subtracted(hole), QColor(0, 0, 0, 150));
        p.setPen(QPen(Qt::white, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(c);
        if (m_cropMode) {
            p.setPen(QPen(Qt::black, 1));
            p.setBrush(Qt::white);
            const QPointF pts[] = {c.topLeft(), {c.center().x(), c.top()}, c.topRight(), {c.left(), c.center().y()},
                                   {c.right(), c.center().y()}, c.bottomLeft(), {c.center().x(), c.bottom()}, c.bottomRight()};
            for (const QPointF &pt : pts)
                p.drawRect(QRectF(pt.x() - 5, pt.y() - 5, 10, 10));
        }
    }
}

int CropView::hitTest(const QPointF &pos) const
{
    const QRectF c = cropOnWidget();
    if (c.isEmpty())
        return None;
    constexpr double tol = 9;
    int h = None;
    if (pos.y() >= c.top() - tol && pos.y() <= c.bottom() + tol && pos.x() >= c.left() - tol && pos.x() <= c.right() + tol) {
        if (std::abs(pos.x() - c.left()) <= tol)
            h |= L;
        else if (std::abs(pos.x() - c.right()) <= tol)
            h |= R;
        if (std::abs(pos.y() - c.top()) <= tol)
            h |= T;
        else if (std::abs(pos.y() - c.bottom()) <= tol)
            h |= B;
    }
    if (h != None)
        return h;
    return c.contains(pos) ? Move : None;
}

QRectF CropView::resized(const QRectF &start, int handle, QPointF d) const
{
    const QSizeF dim = displaySize();
    const double W = dim.width();
    const double H = dim.height();
    if (handle == Move) {
        QRectF r = start.translated(d);
        r.moveLeft(std::clamp(r.left(), 0.0, W - r.width()));
        r.moveTop(std::clamp(r.top(), 0.0, H - r.height()));
        return r;
    }
    double l = start.left(), t = start.top(), r = start.right(), b = start.bottom();
    if (handle & L)
        l = std::clamp(l + d.x(), 0.0, r - kMinCrop);
    if (handle & R)
        r = std::clamp(r + d.x(), l + kMinCrop, W);
    if (handle & T)
        t = std::clamp(t + d.y(), 0.0, b - kMinCrop);
    if (handle & B)
        b = std::clamp(b + d.y(), t + kMinCrop, H);
    if (m_aspect <= 0)
        return QRectF(QPointF(l, t), QPointF(r, b));

    double w = r - l, h = b - t;
    if (handle & (L | R))
        h = w / m_aspect;
    else
        w = h * m_aspect;
    const QPointF c = start.center();
    const double maxW = (handle & L) ? start.right() : (handle & R) ? W - start.left() : 2 * std::min(c.x(), W - c.x());
    const double maxH = (handle & T) ? start.bottom() : (handle & B) ? H - start.top() : 2 * std::min(c.y(), H - c.y());
    if (w > maxW) {
        w = maxW;
        h = w / m_aspect;
    }
    if (h > maxH) {
        h = maxH;
        w = h * m_aspect;
    }
    if (w < kMinCrop) {
        w = kMinCrop;
        h = w / m_aspect;
    }
    const double x = (handle & L) ? start.right() - w : (handle & R) ? start.left() : c.x() - w / 2;
    const double y = (handle & T) ? start.bottom() - h : (handle & B) ? start.top() : c.y() - h / 2;
    return QRectF(x, y, w, h);
}

void CropView::mousePressEvent(QMouseEvent *e)
{
    if (!m_cropMode || e->button() != Qt::LeftButton)
        return;
    m_handle = hitTest(e->position());
    m_pressPos = e->position();
    m_pressCrop = m_crop;
}

void CropView::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_cropMode)
        return;
    if (m_handle != None) {
        const QRectF t = target();
        const QSizeF d = displaySize();
        const double s = d.width() / t.width();
        m_crop = resized(m_pressCrop, m_handle, (e->position() - m_pressPos) * s);
        update();
        return;
    }
    const int h = hitTest(e->position());
    if (h == Move)
        setCursor(Qt::SizeAllCursor);
    else if (h == (L | T) || h == (R | B))
        setCursor(Qt::SizeFDiagCursor);
    else if (h == (R | T) || h == (L | B))
        setCursor(Qt::SizeBDiagCursor);
    else if (h & (L | R))
        setCursor(Qt::SizeHorCursor);
    else if (h & (T | B))
        setCursor(Qt::SizeVerCursor);
    else
        unsetCursor();
}

void CropView::mouseReleaseEvent(QMouseEvent *)
{
    m_handle = None;
}

// ──────────────────────────── TimelineBar ────────────────────────────

TimelineBar::TimelineBar(QWidget *parent) : QWidget(parent)
{
    setFixedHeight(52);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void TimelineBar::setDuration(double d)
{
    m_duration = d;
    update();
}

void TimelineBar::setTime(double t)
{
    m_time = t;
    update();
}

void TimelineBar::setCuts(const QList<TimeRange> &c)
{
    m_cuts = c;
    update();
}

void TimelineBar::setSelection(bool has, TimeRange r)
{
    m_hasSel = has;
    m_sel = r;
    update();
}

double TimelineBar::timeAt(double x) const
{
    const double w = std::max(1, width() - 2);
    return std::clamp((x - 1) / w * m_duration, 0.0, m_duration);
}

void TimelineBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor fg = palette().color(QPalette::WindowText);
    const QRectF box = QRectF(rect()).adjusted(1, 4, -1, -4);
    QColor bg = fg;
    bg.setAlpha(30);
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawRoundedRect(box, 4, 4);
    if (m_duration > 0) {
        auto xOf = [&](double t) { return box.left() + t / m_duration * box.width(); };
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(box, 4, 4);
        p.setClipPath(clip);
        for (const TimeRange &c : std::as_const(m_cuts)) {
            const QRectF r(xOf(c.start), box.top(), xOf(c.end) - xOf(c.start), box.height());
            p.fillRect(r, QColor(220, 38, 38, 170));
            p.fillRect(r, QBrush(QColor(0, 0, 0, 60), Qt::BDiagPattern));
        }
        if (m_hasSel) {
            const QRectF r(xOf(m_sel.start), box.top(), xOf(m_sel.end) - xOf(m_sel.start), box.height());
            QColor s = palette().color(QPalette::Highlight);
            s.setAlpha(110);
            p.fillRect(r, s);
            p.setPen(QPen(palette().color(QPalette::Highlight), 2));
            p.drawLine(QPointF(r.left(), box.top()), QPointF(r.left(), box.bottom()));
            p.drawLine(QPointF(r.right(), box.top()), QPointF(r.right(), box.bottom()));
        }
        p.restore();
        const double x = xOf(m_time);
        p.setPen(QPen(fg, 2));
        p.drawLine(QPointF(x, 1), QPointF(x, height() - 1));
        p.setPen(Qt::NoPen);
        p.setBrush(fg);
        p.drawEllipse(QPointF(x, 3), 3.5, 3.5);
    }
    p.setPen(QPen(fg, 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(box, 4, 4);
}

void TimelineBar::mousePressEvent(QMouseEvent *e)
{
    if (m_duration <= 0 || e->button() != Qt::LeftButton)
        return;
    m_pressed = true;
    m_moved = false;
    m_t0 = timeAt(e->position().x());
    m_x0 = e->position().x();
}

void TimelineBar::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_pressed)
        return;
    if (!m_moved && std::abs(e->position().x() - m_x0) < 4)
        return;
    m_moved = true;
    const double t = timeAt(e->position().x());
    emit selectionDragged(std::min(m_t0, t), std::max(m_t0, t));
}

void TimelineBar::mouseReleaseEvent(QMouseEvent *e)
{
    if (!m_pressed)
        return;
    m_pressed = false;
    if (!m_moved) {
        emit selectionCleared();
        emit seekRequested(timeAt(e->position().x()));
    }
}

// ─────────────────────────── VideoEditDialog ───────────────────────────

VideoEditDialog::VideoEditDialog(const QString &path, QWidget *parent) : QDialog(parent), m_path(path)
{
    setWindowTitle(tr("Edit – %1").arg(QFileInfo(path).fileName()));
    m_ext = QFileInfo(path).suffix().toLower();
    resize(980, 720);

    m_view = new CropView;
    m_bar = new TimelineBar;
    m_timeLabel = new QLabel;
    m_timeLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_status = new QLabel;
    m_status->setWordWrap(true);
    m_status->setStyleSheet("color:#dc2626;");

    m_play = new QPushButton(tr("Play"));
    m_in = new QPushButton(tr("In"));
    m_out = new QPushButton(tr("Out"));
    m_cut = new QPushButton(tr("Cut selection"));
    m_keep = new QPushButton(tr("Keep selection"));
    m_undo = new QPushButton(tr("Undo"));
    m_rotL = new QPushButton(QStringLiteral("⟲"));
    m_rotR = new QPushButton(QStringLiteral("⟳"));
    m_rotL->setToolTip(tr("Rotate 90° counter-clockwise"));
    m_rotR->setToolTip(tr("Rotate 90° clockwise"));
    m_cropBtn = new QPushButton(tr("Crop"));
    m_cropBtn->setCheckable(true);
    m_cropBtn->setToolTip(tr("Crop frame"));

    auto *tools = new QHBoxLayout;
    tools->addWidget(m_play);
    tools->addSpacing(12);
    for (auto *b : {m_in, m_out, m_cut, m_keep, m_undo})
        tools->addWidget(b);
    tools->addSpacing(12);
    tools->addWidget(m_rotL);
    tools->addWidget(m_rotR);
    tools->addSpacing(12);
    tools->addWidget(m_cropBtn);

    // aspect ratio presets, shown while cropping
    m_aspectRow = new QWidget;
    auto *aspLay = new QHBoxLayout(m_aspectRow);
    aspLay->setContentsMargins(0, 0, 0, 0);
    aspLay->addWidget(new QLabel(tr("Aspect:")));
    struct Aspect { const char *label; double value; };
    const Aspect aspects[] = {{"Free", 0}, {"16:9", 16.0 / 9}, {"4:3", 4.0 / 3}, {"1:1", 1}, {"9:16", 9.0 / 16}};
    m_aspectGroup = new QButtonGroup(this);
    for (const Aspect &a : aspects) {
        auto *b = new QPushButton(tr(a.label));
        b->setCheckable(true);
        b->setChecked(a.value == 0);
        m_aspectGroup->addButton(b);
        aspLay->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, a] {
            m_view->setAspect(a.value);
            refreshUi();
        });
    }
    auto *resetCrop = new QPushButton(tr("Reset"));
    aspLay->addWidget(resetCrop);
    aspLay->addStretch(1);
    m_aspectRow->hide();
    connect(resetCrop, &QPushButton::clicked, this, [this] {
        m_view->resetCrop();
        m_view->setAspect(0);
        m_aspectGroup->buttons().first()->setChecked(true);
        refreshUi();
    });

    m_chips = new QWidget;
    m_chipLay = new QHBoxLayout(m_chips);
    m_chipLay->setContentsMargins(0, 0, 0, 0);
    auto *chipScroll = new QScrollArea;
    chipScroll->setWidget(m_chips);
    chipScroll->setWidgetResizable(true);
    chipScroll->setFrameShape(QFrame::NoFrame);
    chipScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    chipScroll->setFixedHeight(46);

    m_quality = new QComboBox;
    m_quality->addItems({tr("Low"), tr("Medium"), tr("High"), tr("Very high")});
    m_quality->setCurrentIndex(2);
    m_format = new QComboBox;
    m_format->addItem(tr("Video (%1)").arg(m_ext == QLatin1String("webm") ? "WebM" : "MP4"), QStringLiteral("video"));
    m_format->addItem(tr("Animated GIF"), QStringLiteral("gif"));
    m_gifFps = new QSpinBox;
    m_gifFps->setRange(1, 50);
    m_gifFps->setValue(15);
    m_gifFps->setSuffix(tr(" fps"));
    m_gifWidth = new QComboBox;
    m_gifWidth->addItem(tr("Original width"), 0);
    for (int w : {1024, 800, 640, 480, 320})
        m_gifWidth->addItem(tr("%1 px wide").arg(w), w);
    m_gifWidth->setCurrentIndex(3);
    m_gifOpts = new QWidget;
    auto *gifLay = new QHBoxLayout(m_gifOpts);
    gifLay->setContentsMargins(0, 0, 0, 0);
    gifLay->addWidget(m_gifFps);
    gifLay->addWidget(m_gifWidth);
    m_gifOpts->hide();
    connect(m_format, &QComboBox::currentIndexChanged, this, [this] {
        m_gifOpts->setVisible(isGif());
        refreshUi();
    });
    m_progress = new QProgressBar;
    m_progress->setRange(0, 1000);
    m_progress->hide();
    m_exportBtn = new QPushButton(tr("Export"));
    m_exportBtn->setDefault(true);
    m_cancelBtn = new QPushButton(tr("Close"));

    auto *bottom = new QHBoxLayout;
    bottom->addWidget(new QLabel(tr("Format:")));
    bottom->addWidget(m_format);
    bottom->addWidget(m_gifOpts);
    bottom->addWidget(new QLabel(tr("Quality:")));
    bottom->addWidget(m_quality);
    bottom->addWidget(m_progress, 1);
    bottom->addStretch(0);
    bottom->addWidget(m_cancelBtn);
    bottom->addWidget(m_exportBtn);

    auto *lay = new QVBoxLayout(this);
    lay->addLayout(tools);
    lay->addWidget(m_aspectRow);
    lay->addWidget(m_view, 1);
    lay->addWidget(m_bar);
    lay->addWidget(m_timeLabel);
    lay->addWidget(chipScroll);
    lay->addWidget(m_status);
    lay->addLayout(bottom);

    m_playTimer = new QTimer(this);
    m_playTimer->setInterval(70);
    connect(m_playTimer, &QTimer::timeout, this, &VideoEditDialog::tickPlay);

    connect(m_play, &QPushButton::clicked, this, &VideoEditDialog::togglePlay);
    connect(m_in, &QPushButton::clicked, this, [this] {
        m_sel = {m_time, m_hasSel ? m_sel.end : m_duration};
        m_hasSel = true;
        refreshUi();
    });
    connect(m_out, &QPushButton::clicked, this, [this] {
        m_sel = {m_hasSel ? m_sel.start : 0, m_time};
        m_hasSel = true;
        refreshUi();
    });
    connect(m_cut, &QPushButton::clicked, this, &VideoEditDialog::cutSelection);
    connect(m_keep, &QPushButton::clicked, this, &VideoEditDialog::keepSelection);
    connect(m_undo, &QPushButton::clicked, this, &VideoEditDialog::undo);
    connect(m_rotL, &QPushButton::clicked, this, [this] { rotate(-90); });
    connect(m_rotR, &QPushButton::clicked, this, [this] { rotate(90); });
    connect(m_cropBtn, &QPushButton::toggled, this, [this](bool on) {
        m_view->setCropMode(on);
        m_aspectRow->setVisible(on);
    });
    connect(m_bar, &TimelineBar::seekRequested, this, [this](double t) {
        if (m_playing)
            togglePlay();
        setTime(t);
    });
    connect(m_bar, &TimelineBar::selectionDragged, this, [this](double s, double e) {
        m_sel = {s, e};
        m_hasSel = true;
        refreshUi();
    });
    connect(m_bar, &TimelineBar::selectionCleared, this, [this] {
        m_hasSel = false;
        refreshUi();
    });
    connect(m_exportBtn, &QPushButton::clicked, this, &VideoEditDialog::startExport);
    connect(m_cancelBtn, &QPushButton::clicked, this, [this] {
        if (m_export)
            cancelExport();
        else
            reject();
    });

    rebuildCutChips();
    probe();
    if (m_duration > 0)
        requestFrame(0, true);
    refreshUi();
}

VideoEditDialog::~VideoEditDialog()
{
    if (m_frameProc) {
        m_frameProc->disconnect();
        m_frameProc->kill();
        m_frameProc->waitForFinished(1000);
    }
    if (m_export) {
        m_export->disconnect();
        m_export->kill();
        m_export->waitForFinished(2000);
        QFile::remove(m_exportOut);
    }
}

QStringList VideoEditDialog::missingTools()
{
    QStringList missing;
    for (const QString &tool : {QStringLiteral("ffmpeg"), QStringLiteral("ffprobe")})
        if (QStandardPaths::findExecutable(tool).isEmpty())
            missing << tool;
    return missing;
}

void VideoEditDialog::probe()
{
    QProcess pr;
    if (!missingTools().isEmpty()) {
        m_status->setText(tr("Missing tools: %1. Install ffmpeg to edit recordings.").arg(missingTools().join(", ")));
        return;
    }
    pr.start("ffprobe", {"-v", "error", "-show_entries", "format=duration:stream=codec_type", "-of", "json", m_path});
    if (!pr.waitForFinished(8000) || pr.exitCode() != 0) {
        m_status->setText(tr("Could not read the video (is ffmpeg installed?)."));
        return;
    }
    const QJsonObject o = QJsonDocument::fromJson(pr.readAllStandardOutput()).object();
    m_duration = o["format"].toObject()["duration"].toString().toDouble();
    for (const QJsonValue &s : o["streams"].toArray())
        if (s.toObject()["codec_type"].toString() == QLatin1String("audio"))
            m_hasAudio = true;
    if (m_duration <= 0) {
        m_status->setText(tr("The video has no readable duration."));
        return;
    }
    m_bar->setDuration(m_duration);
}

void VideoEditDialog::requestFrame(double t, bool full)
{
    if (m_frameBusy) {
        m_pendingT = t;
        m_pendingFull = m_pendingFull || full;
        m_framePending = true;
        return;
    }
    startFrame(t, full);
}

void VideoEditDialog::startFrame(double t, bool full)
{
    m_frameBusy = true;
    m_frameFull = full;
    m_frameProc = new QProcess(this);
    connect(m_frameProc, &QProcess::finished, this, [this] {
        const QImage img = QImage::fromData(m_frameProc->readAllStandardOutput(), "BMP");
        m_frameProc->deleteLater();
        m_frameProc = nullptr;
        m_frameBusy = false;
        if (!img.isNull()) {
            if (m_frameFull)
                m_view->setFullSize(img.size());
            m_view->setFrame(img);
            refreshUi();
        }
        if (m_framePending) {
            m_framePending = false;
            const bool f = m_pendingFull;
            m_pendingFull = false;
            startFrame(m_pendingT, f);
        }
    });
    QStringList args = {"-v", "error", "-nostdin", "-ss", num(std::clamp(t, 0.0, std::max(0.0, m_duration - 0.04))), "-i", m_path,
                        "-frames:v", "1"};
    if (!full)
        args << "-vf" << "scale='min(1280,iw)':-2";
    args << "-f" << "image2pipe" << "-c:v" << "bmp" << "-";
    m_frameProc->start("ffmpeg", args);
}

void VideoEditDialog::setTime(double t, bool request)
{
    m_time = std::clamp(t, 0.0, m_duration);
    m_bar->setTime(m_time);
    refreshUi();
    if (request)
        requestFrame(m_time);
}

void VideoEditDialog::togglePlay()
{
    if (m_duration <= 0)
        return;
    if (m_playing) {
        m_playing = false;
        m_playTimer->stop();
        m_play->setText(tr("Play"));
        return;
    }
    if (m_time >= m_duration - kMinLen)
        m_time = 0;
    m_playing = true;
    m_playBase = m_time;
    m_playClock.start();
    m_playTimer->start();
    m_play->setText(tr("Pause"));
}

// preview playback skips the cut regions (frames only, no audio)
void VideoEditDialog::tickPlay()
{
    double t = m_playBase + m_playClock.elapsed() / 1000.0;
    for (const TimeRange &c : std::as_const(m_cuts)) {
        if (t >= c.start && t < c.end) {
            t = c.end;
            m_playBase = t;
            m_playClock.restart();
            break;
        }
    }
    if (t >= m_duration - 0.01) {
        setTime(m_duration);
        togglePlay();
        return;
    }
    setTime(t);
}

void VideoEditDialog::commitCuts(const QList<TimeRange> &next)
{
    m_history.append(m_cuts);
    m_cuts = next;
    m_hasSel = false;
    rebuildCutChips();
    refreshUi();
}

void VideoEditDialog::undo()
{
    if (m_history.isEmpty())
        return;
    m_cuts = m_history.takeLast();
    rebuildCutChips();
    refreshUi();
}

void VideoEditDialog::cutSelection()
{
    if (!m_hasSel || m_sel.end - m_sel.start < kMinLen)
        return;
    commitCuts(addCut(m_cuts, m_sel));
}

// inverted cut: keeps only the selection and cuts everything around it
void VideoEditDialog::keepSelection()
{
    if (!m_hasSel || m_sel.end - m_sel.start < kMinLen)
        return;
    QList<TimeRange> next = m_cuts;
    if (m_sel.start > 0)
        next = addCut(next, {0, m_sel.start});
    if (m_sel.end < m_duration)
        next = addCut(next, {m_sel.end, m_duration});
    commitCuts(next);
}

void VideoEditDialog::rotate(int delta)
{
    m_view->setRotation(m_view->rotation() + delta); // also resets the crop and aspect
    m_aspectGroup->buttons().first()->setChecked(true);
    refreshUi();
}

QList<TimeRange> VideoEditDialog::keptRanges() const
{
    QList<TimeRange> out;
    double pos = 0;
    for (const TimeRange &c : m_cuts) {
        if (c.start - pos > kMinLen)
            out.append({pos, c.start});
        pos = c.end;
    }
    if (m_duration - pos > kMinLen)
        out.append({pos, m_duration});
    return out;
}

double VideoEditDialog::keptLength() const
{
    double s = 0;
    for (const TimeRange &r : keptRanges())
        s += r.end - r.start;
    return s;
}

bool VideoEditDialog::isGif() const
{
    return m_format->currentData().toString() == QLatin1String("gif");
}

bool VideoEditDialog::hasEdits() const
{
    return !m_cuts.isEmpty() || m_view->isCropped() || m_view->rotation() != 0;
}

void VideoEditDialog::rebuildCutChips()
{
    while (QLayoutItem *it = m_chipLay->takeAt(0)) {
        delete it->widget();
        delete it;
    }
    if (m_cuts.isEmpty()) {
        auto *hint = new QLabel(tr("Drag on the timeline to select a region, then cut it."));
        m_chipLay->addWidget(hint);
    }
    for (int i = 0; i < m_cuts.size(); ++i) {
        const TimeRange c = m_cuts[i];
        auto *b = new QPushButton(QStringLiteral("%1 – %2  ✕").arg(fmt(c.start), fmt(c.end)));
        b->setToolTip(tr("Restore region"));
        connect(b, &QPushButton::clicked, this, [this, i] {
            QList<TimeRange> next = m_cuts;
            next.removeAt(i);
            commitCuts(next);
        });
        m_chipLay->addWidget(b);
    }
    m_chipLay->addStretch(1);
}

void VideoEditDialog::refreshUi()
{
    const bool ready = m_duration > 0;
    const bool busy = m_export != nullptr;
    const bool selOk = m_hasSel && m_sel.end - m_sel.start >= kMinLen;
    m_bar->setCuts(m_cuts);
    m_bar->setSelection(m_hasSel, m_sel);
    m_play->setEnabled(ready && !busy);
    m_in->setEnabled(ready && !busy);
    m_out->setEnabled(ready && !busy);
    m_cut->setEnabled(selOk && !busy);
    m_keep->setEnabled(selOk && !busy);
    m_undo->setEnabled(!m_history.isEmpty() && !busy);
    const bool framed = !m_view->displaySize().isEmpty();
    m_rotL->setEnabled(framed && !busy);
    m_rotR->setEnabled(framed && !busy);
    m_cropBtn->setEnabled(framed && !busy);
    m_quality->setEnabled(!busy);
    m_format->setEnabled(!busy);
    m_gifOpts->setEnabled(!busy);
    m_exportBtn->setVisible(!busy);
    m_exportBtn->setEnabled(ready && (hasEdits() || isGif()) && !keptRanges().isEmpty());
    m_cancelBtn->setText(busy ? tr("Cancel") : tr("Close"));

    QString text = ready ? QStringLiteral("%1 / %2").arg(fmt(m_time), fmt(m_duration)) : tr("No video");
    if (m_view->isCropped())
        text += tr(" · crop %1×%2").arg(m_view->cropRect().width()).arg(m_view->cropRect().height());
    if (m_hasSel)
        text += tr(" · selection %1 – %2").arg(fmt(m_sel.start), fmt(m_sel.end));
    if (ready)
        text += tr(" · result %1").arg(fmt(keptLength()));
    m_timeLabel->setText(text);

}

QString VideoEditDialog::outputPath() const
{
    const QFileInfo fi(m_path);
    const QString ext = isGif() ? QStringLiteral("gif")
                        : (m_ext == QLatin1String("webm")) ? QStringLiteral("webm") : QStringLiteral("mp4");
    const QDir dir = fi.absoluteDir();
    QString path = dir.filePath(QStringLiteral("%1-edit.%2").arg(fi.completeBaseName(), ext));
    for (int i = 1; QFileInfo::exists(path); ++i)
        path = dir.filePath(QStringLiteral("%1-edit-%2.%3").arg(fi.completeBaseName()).arg(i).arg(ext));
    return path;
}

QStringList VideoEditDialog::buildArgs(const QString &out) const
{
    const QList<TimeRange> kept = keptRanges();
    const bool gif = isGif();
    const bool audio = m_hasAudio && !gif;
    QString fc;
    QString concatIn;
    for (int i = 0; i < kept.size(); ++i) {
        const QString range = QStringLiteral("start=%1:end=%2").arg(num(kept[i].start), num(kept[i].end));
        fc += QStringLiteral("[0:v]trim=%1,setpts=PTS-STARTPTS[v%2];").arg(range).arg(i);
        concatIn += QStringLiteral("[v%1]").arg(i);
        if (audio) {
            fc += QStringLiteral("[0:a]atrim=%1,asetpts=PTS-STARTPTS[a%2];").arg(range).arg(i);
            concatIn += QStringLiteral("[a%1]").arg(i);
        }
    }
    fc += concatIn + QStringLiteral("concat=n=%1:v=1:a=%2[cv]").arg(kept.size()).arg(audio ? 1 : 0);
    if (audio)
        fc += QStringLiteral("[ca]");
    fc += ';';

    QStringList vf;
    switch (m_view->rotation()) {
    case 90: vf << "transpose=1"; break;
    case 180: vf << "transpose=1" << "transpose=1"; break;
    case 270: vf << "transpose=2"; break;
    default: break;
    }
    if (m_view->isCropped()) {
        const QRect c = m_view->cropRect();
        vf << QStringLiteral("crop=%1:%2:%3:%4").arg(c.width()).arg(c.height()).arg(c.x()).arg(c.y());
    }
    const int q = m_quality->currentIndex();
    if (gif) {
        static const int colors[] = {64, 128, 256, 256};
        static const char *dither[] = {"bayer:bayer_scale=3", "bayer:bayer_scale=5", "sierra2_4a", "sierra2_4a"};
        const int w = m_gifWidth->currentData().toInt();
        vf << QStringLiteral("fps=%1").arg(m_gifFps->value());
        if (w > 0)
            vf << QStringLiteral("scale='min(%1,iw)':-2:flags=lanczos").arg(w);
        vf << "split[s0][s1]";
        fc += QStringLiteral("[cv]%1;[s0]palettegen=max_colors=%2[p];[s1][p]paletteuse=dither=%3[v]")
                  .arg(vf.join(QLatin1Char(',')))
                  .arg(colors[q])
                  .arg(QLatin1String(dither[q]));
        return {"-hide_banner", "-y", "-nostdin", "-v", "error", "-progress", "pipe:1", "-i", m_path,
                "-filter_complex", fc, "-map", "[v]", "-loop", "0", out};
    }
    vf << "scale=trunc(iw/2)*2:trunc(ih/2)*2" << "format=yuv420p";
    fc += QStringLiteral("[cv]%1[v]").arg(vf.join(','));

    QStringList args = {"-hide_banner", "-y", "-nostdin", "-v", "error", "-progress", "pipe:1", "-i", m_path,
                        "-filter_complex", fc, "-map", "[v]"};
    if (audio)
        args << "-map" << "[ca]";
    if (out.endsWith(QLatin1String(".webm"))) {
        static const int crf[] = {40, 33, 28, 22};
        args << "-c:v" << "libvpx-vp9" << "-b:v" << "0" << "-crf" << QString::number(crf[q]) << "-row-mt" << "1";
        if (audio)
            args << "-c:a" << "libopus" << "-b:a" << "128k";
    } else {
        static const int crf[] = {32, 26, 22, 18};
        args << "-c:v" << "libx264" << "-preset" << "medium" << "-crf" << QString::number(crf[q]);
        if (audio)
            args << "-c:a" << "aac" << "-b:a" << "160k";
        args << "-movflags" << "+faststart";
    }
    args << out;
    return args;
}

void VideoEditDialog::startExport()
{
    if (m_export || !(hasEdits() || isGif()) || keptRanges().isEmpty())
        return;
    if (m_playing)
        togglePlay();
    m_status->clear();
    m_exportOut = outputPath();
    m_exportLog.clear();
    m_exportCancelled = false;
    const double total = keptLength();

    m_export = new QProcess(this);
    m_export->setProcessChannelMode(QProcess::SeparateChannels);
    connect(m_export, &QProcess::readyReadStandardOutput, this, [this, total] {
        const QString text = QString::fromLocal8Bit(m_export->readAllStandardOutput());
        for (const QString &line : text.split('\n')) {
            if (line.startsWith(QLatin1String("out_time_us="))) {
                const double s = line.mid(12).toDouble() / 1e6;
                m_progress->setValue(int(std::clamp(s / total, 0.0, 1.0) * 1000));
            }
        }
    });
    connect(m_export, &QProcess::readyReadStandardError, this, [this] {
        m_exportLog += QString::fromLocal8Bit(m_export->readAllStandardError());
    });
    connect(m_export, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            m_exportLog = tr("Could not start ffmpeg (is it installed?).");
    });
    connect(m_export, &QProcess::finished, this, [this](int code, QProcess::ExitStatus st) {
        m_exportLog += QString::fromLocal8Bit(m_export->readAllStandardError());
        m_export->deleteLater();
        m_export = nullptr;
        m_progress->hide();
        const bool ok = !m_exportCancelled && st == QProcess::NormalExit && code == 0 && QFileInfo(m_exportOut).size() > 0;
        if (ok) {
            emit exported(m_exportOut);
            accept();
            return;
        }
        QFile::remove(m_exportOut);
        if (!m_exportCancelled)
            m_status->setText(tr("Export failed: %1").arg(m_exportLog.trimmed().right(400)));
        refreshUi();
    });
    m_progress->setValue(0);
    m_progress->show();
    m_export->start("ffmpeg", buildArgs(m_exportOut));
    refreshUi();
}

void VideoEditDialog::cancelExport()
{
    if (!m_export)
        return;
    m_exportCancelled = true;
    m_export->kill();
}
