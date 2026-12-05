#include "recordertab.h"

#include "regionselector.h"
#include "screencastportal.h"
#include "toast.h"

#include <QButtonGroup>
#include <QBuffer>
#include <QClipboard>
#include <QDesktopServices>
#include <QIcon>
#include <QPixmap>
#include <QUrl>
#include <QImage>
#include <QCheckBox>
#include <QCompleter>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QStringListModel>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#include <csignal>
#include <unistd.h>

namespace {
constexpr int kChildFd = 100; // fd number the encoder process sees the PipeWire socket on
int s_tabCounter = 0;
} // namespace

RecorderTab::RecorderTab(QWidget *parent)
    : QWidget(parent)
{
    ++s_tabCounter;

    m_portal = new ScreenCastPortal(this);
    connect(m_portal, &ScreenCastPortal::ready, this, &RecorderTab::onPortalReady);
    connect(m_portal, &ScreenCastPortal::failed, this, &RecorderTab::onPortalFailed);

    m_clock = new QTimer(this);
    m_clock->setInterval(500);
    connect(m_clock, &QTimer::timeout, this, [this] {
        const qint64 s = (QDateTime::currentMSecsSinceEpoch() - m_elapsedStart) / 1000;
        setStatus(tr("● Recording  %1:%2")
                              .arg(s / 60, 2, 10, QLatin1Char('0'))
                              .arg(s % 60, 2, 10, QLatin1Char('0')));
    });

    // --- Output group
    m_name = new QLineEdit;
    m_name->setPlaceholderText(tr("File name (without extension)"));
    m_name->setClearButtonEnabled(true);
    auto *completer = new QCompleter(new QStringListModel(this), this);
    completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_name->setCompleter(completer);
    auto *suggestAction = m_name->addAction(QIcon::fromTheme("view-refresh"), QLineEdit::TrailingPosition);
    suggestAction->setToolTip(tr("Show filename suggestions"));
    connect(suggestAction, &QAction::triggered, this, [this] {
        refreshSuggestions();
        m_name->completer()->complete();
    });

    m_folder = new QLineEdit(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
    auto *browse = new QPushButton(tr("Browse…"));
    connect(browse, &QPushButton::clicked, this, &RecorderTab::browseFolder);
    auto *folderRow = new QHBoxLayout;
    folderRow->setContentsMargins(0, 0, 0, 0);
    folderRow->addWidget(m_folder, 1);
    folderRow->addWidget(browse);

    auto *outBox = new QGroupBox(tr("Output"));
    auto *outForm = new QFormLayout(outBox);
    outForm->addRow(tr("File name:"), m_name);
    outForm->addRow(tr("Folder:"), folderRow);

    // --- Capture area group
    m_fullBtn = new QPushButton(tr("Fullscreen / Window"));
    m_regionBtn = new QPushButton(tr("Select Region…"));
    for (auto *b : {m_fullBtn, m_regionBtn})
        b->setCheckable(true);
    m_fullBtn->setChecked(true);
    auto *group = new QButtonGroup(this);
    group->setExclusive(true);
    group->addButton(m_fullBtn);
    group->addButton(m_regionBtn);
    connect(m_fullBtn, &QPushButton::clicked, this, &RecorderTab::updateUi);
    connect(m_regionBtn, &QPushButton::clicked, this, &RecorderTab::chooseRegion);
    m_regionLabel = new QLabel;
    auto *areaBox = new QGroupBox(tr("Capture area"));
    auto *areaLay = new QVBoxLayout(areaBox);
    auto *areaRow = new QHBoxLayout;
    areaRow->addWidget(m_fullBtn);
    areaRow->addWidget(m_regionBtn);
    areaLay->addLayout(areaRow);
    areaLay->addWidget(m_regionLabel);

    // --- Parameters group
    m_format = new QComboBox;
    m_format->addItem(tr("MP4 (H.264)"), "mp4");
    m_format->addItem(tr("WebM (VP8)"), "webm");
    m_quality = new QComboBox;
    m_quality->addItems({tr("Low"), tr("Medium"), tr("High"), tr("Very high")});
    m_quality->setCurrentIndex(2);
    m_fps = new QSpinBox;
    m_fps->setRange(1, 120);
    m_fps->setValue(30);
    m_fps->setSuffix(tr(" fps"));
    m_cursor = new QCheckBox(tr("Record mouse cursor"));
    m_cursor->setChecked(true);
    auto *paramBox = new QGroupBox(tr("Capture parameters"));
    auto *paramForm = new QFormLayout(paramBox);
    paramForm->addRow(tr("Format:"), m_format);
    paramForm->addRow(tr("Quality:"), m_quality);
    paramForm->addRow(tr("Frame rate:"), m_fps);
    paramForm->addRow(QString(), m_cursor);
    connect(m_format, &QComboBox::currentIndexChanged, this, [this] { refreshSuggestions(); });

    m_settings = new QWidget;
    auto *setLay = new QVBoxLayout(m_settings);
    setLay->setContentsMargins(0, 0, 0, 0);
    setLay->addWidget(outBox);
    setLay->addWidget(areaBox);
    setLay->addWidget(paramBox);

    m_record = new QPushButton;
    m_record->setMinimumHeight(40);
    connect(m_record, &QPushButton::clicked, this, &RecorderTab::onRecordClicked);
    m_status = new QLabel;
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_status->setOpenExternalLinks(false);
    connect(m_status, &QLabel::linkActivated, this, [this](const QString &link) {
        if (link == QLatin1String("qsr-copy:")) {
            QGuiApplication::clipboard()->setText(m_savedPath);
            Toast::showToast(this, tr("Path copied to clipboard"), 1500);
        } else {
            QDesktopServices::openUrl(QUrl(link)); // opens with the system's default application
        }
    });

    m_preview = new QLabel;
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setMinimumSize(336, 210);
    m_preview->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_preview->setStyleSheet("background:#1e1e1e; color:#888; border-radius:4px;");
    clearPreview();

    auto *left = new QVBoxLayout;
    left->addWidget(m_settings);
    left->addStretch(1);
    left->addWidget(m_status);
    left->addWidget(m_record);
    auto *leftW = new QWidget;
    leftW->setLayout(left);
    leftW->setMinimumWidth(400);
    left->setContentsMargins(0, 0, 0, 0);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(leftW);
    splitter->addWidget(m_preview);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({430, 336});

    auto *lay = new QHBoxLayout(this);
    lay->addWidget(splitter);

    refreshSuggestions();
    m_name->setText(m_name->completer()->model()->index(0, 0).data().toString());
    updateUi();
}

RecorderTab::~RecorderTab()
{
    if (m_proc) {
        m_proc->disconnect(this);
        if (m_proc->state() != QProcess::NotRunning) {
            ::kill(m_proc->processId(), SIGINT); // let gstreamer finalize the file
            m_proc->waitForFinished(3000);
            if (m_proc->state() != QProcess::NotRunning)
                m_proc->kill();
        }
    }
}

QString RecorderTab::extension() const
{
    return m_format->currentData().toString();
}

void RecorderTab::refreshSuggestions()
{
    const QDateTime now = QDateTime::currentDateTime();
    const QStringList s = {
        QStringLiteral("screencast-%1").arg(now.toString("yyyy-MM-dd_HH-mm-ss")),
        QStringLiteral("screencast-%1").arg(now.toString("yyyyMMdd")),
        QStringLiteral("demo-%1").arg(now.toString("yyyy-MM-dd")),
        QStringLiteral("tutorial-%1").arg(now.toString("yyyy-MM-dd")),
        QStringLiteral("bugreport-%1").arg(now.toString("yyyy-MM-dd_HH-mm")),
        QStringLiteral("recording-%1").arg(s_tabCounter),
    };
    static_cast<QStringListModel *>(m_name->completer()->model())->setStringList(s);
}

void RecorderTab::browseFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Output folder"), m_folder->text());
    if (!dir.isEmpty())
        m_folder->setText(dir);
}

void RecorderTab::chooseRegion()
{
    QScreen *screen = window()->windowHandle() ? window()->windowHandle()->screen() : QGuiApplication::primaryScreen();
    auto *sel = new RegionSelector(screen);
    connect(sel, &RegionSelector::regionSelected, this, [this](const QRect &r, const QSize &s) {
        m_region = r;
        m_regionScreen = s;
        window()->show();
        updateUi();
    });
    connect(sel, &RegionSelector::cancelled, this, [this] {
        if (m_region.isEmpty())
            m_fullBtn->setChecked(true);
        window()->show();
        updateUi();
    });
    window()->hide(); // keep our own window out of the selection
    sel->showFullScreen();
}

void RecorderTab::setStatus(const QString &text)
{
    m_status->setTextFormat(Qt::PlainText);
    m_status->setText(text);
}

void RecorderTab::setStatusLink(const QString &prefix, const QString &path)
{
    m_savedPath = path;
    QString copy = QStringLiteral("⧉");
    const QIcon icon = QIcon::fromTheme("edit-copy");
    if (!icon.isNull()) {
        QByteArray png;
        QBuffer buf(&png);
        buf.open(QIODevice::WriteOnly);
        icon.pixmap(14, 14).save(&buf, "PNG");
        copy = QStringLiteral("<img src=\"data:image/png;base64,%1\" width=14 height=14>").arg(QString::fromLatin1(png.toBase64()));
    }
    m_status->setTextFormat(Qt::RichText);
    m_status->setText(prefix.toHtmlEscaped()
                      + QStringLiteral("<a href=\"%1\">%2</a> &nbsp;<a href=\"qsr-copy:\" title=\"%3\" style=\"text-decoration:none\">%4</a>")
                            .arg(QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded).toHtmlEscaped(),
                                 QFileInfo(path).fileName().toHtmlEscaped(), tr("Copy full path to clipboard"), copy));
    m_status->setToolTip(path);
}

void RecorderTab::clearPreview()
{
    m_previewBuf.clear();
    m_preview->setPixmap(QPixmap());
    m_preview->setText(tr("Live preview appears here while recording"));
}

void RecorderTab::consumePreview()
{
    if (!m_proc || !m_previewSize.isValid())
        return;
    m_previewBuf += m_proc->readAllStandardOutput();
    const qsizetype frame = qsizetype(m_previewSize.width()) * m_previewSize.height() * 3;
    qsizetype n = m_previewBuf.size() / frame;
    if (n == 0)
        return;
    const char *last = m_previewBuf.constData() + (n - 1) * frame; // show only the newest frame
    QImage img(reinterpret_cast<const uchar *>(last), m_previewSize.width(), m_previewSize.height(),
               m_previewSize.width() * 3, QImage::Format_RGB888);
    m_preview->setPixmap(QPixmap::fromImage(img).scaled(m_preview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    m_previewBuf.remove(0, n * frame);
}

void RecorderTab::setState(State s)
{
    m_state = s;
    updateUi();
}

void RecorderTab::updateUi()
{
    const bool idle = m_state == State::Idle;
    m_settings->setEnabled(idle);
    const bool region = m_regionBtn->isChecked();
    m_regionLabel->setText(region ? (m_region.isEmpty() ? tr("No region selected")
                                                        : tr("Region %1×%2 at (%3, %4) — click “Select Region…” to change")
                                                              .arg(m_region.width()).arg(m_region.height())
                                                              .arg(m_region.x()).arg(m_region.y()))
                                  : tr("The desktop portal will ask which screen or window to capture."));
    switch (m_state) {
    case State::Idle:
        m_record->setText(tr("Start Recording"));
        m_record->setEnabled(!region || !m_region.isEmpty());
        setStatus(QString());
        emit titleChanged(tr("Screencast %1").arg(s_tabCounter));
        break;
    case State::Starting:
        m_record->setText(tr("Cancel"));
        m_record->setEnabled(true);
        setStatus(tr("Waiting for screen selection…"));
        break;
    case State::Recording:
        m_record->setText(tr("Stop Recording"));
        m_record->setEnabled(true);
        break;
    case State::Stopping:
        m_record->setEnabled(false);
        setStatus(tr("Finalizing file…"));
        break;
    }
}

QString RecorderTab::uniqueOutputPath() const
{
    QString base = m_name->text().trimmed();
    if (base.isEmpty())
        base = QStringLiteral("screencast-%1").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss"));
    base.replace('/', '_');
    const QString ext = extension();
    if (base.endsWith('.' + ext))
        base.chop(ext.size() + 1);
    QDir dir(m_folder->text());
    dir.mkpath(".");
    QString path = dir.filePath(base + '.' + ext);
    for (int i = 1; QFileInfo::exists(path); ++i) // never overwrite
        path = dir.filePath(QStringLiteral("%1-%2.%3").arg(base).arg(i).arg(ext));
    return path;
}

void RecorderTab::onRecordClicked()
{
    switch (m_state) {
    case State::Idle:
        setState(State::Starting);
        m_portal->start(!m_regionBtn->isChecked(), m_cursor->isChecked());
        break;
    case State::Starting:
        m_portal->close();
        setState(State::Idle);
        break;
    case State::Recording:
        stopRecording();
        break;
    case State::Stopping:
        break;
    }
}

void RecorderTab::onPortalFailed(const QString &message)
{
    if (m_state == State::Starting || m_state == State::Idle) {
        setState(State::Idle);
        setStatus(message);
    }
}

QStringList RecorderTab::buildPipeline(uint nodeId, QSize streamSize, const QString &outPath)
{
    QStringList a = {"-e", "-q", "pipewiresrc", QStringLiteral("fd=%1").arg(kChildFd),
                     QStringLiteral("path=%1").arg(nodeId), "do-timestamp=true", "!",
                     "queue", "max-size-buffers=8", "leaky=downstream", "!", "videoconvert", "!"};

    QSize content = streamSize;
    if (m_regionBtn->isChecked() && streamSize.isValid() && m_regionScreen.isValid()) {
        const double sx = double(streamSize.width()) / m_regionScreen.width();
        const double sy = double(streamSize.height()) / m_regionScreen.height();
        // even dimensions are required for yuv420 encoders
        const int x = int(m_region.x() * sx) & ~1;
        const int y = int(m_region.y() * sy) & ~1;
        const int w = int(m_region.width() * sx) & ~1;
        const int h = int(m_region.height() * sy) & ~1;
        a += {"videocrop", QStringLiteral("left=%1").arg(x), QStringLiteral("top=%1").arg(y),
              QStringLiteral("right=%1").arg(qMax(0, streamSize.width() - x - w)),
              QStringLiteral("bottom=%1").arg(qMax(0, streamSize.height() - y - h)), "!"};
        content = QSize(w, h);
    } else {
        // odd-sized windows: let videoscale/videoconvert keep it valid via even-size caps below
    }

    // Live preview branch: small RGB frames written to stdout, parsed in consumePreview().
    m_previewSize = QSize();
    if (content.isValid()) {
        const int pw = 336;
        const int ph = qMax(2, int(qRound(pw * double(content.height()) / content.width())) & ~1);
        m_previewSize = QSize(pw, ph);
        a += {"tee", "name=t", "t.", "!"};
    }
    a += {"queue", "!", "videorate", "!", QStringLiteral("video/x-raw,framerate=%1/1").arg(m_fps->value()), "!",
          "videoconvert", "!"};

    const int q = m_quality->currentIndex();
    if (extension() == "mp4") {
        static const int quant[] = {32, 26, 21, 16};
        a += {"x264enc", "pass=quant", QStringLiteral("quantizer=%1").arg(quant[q]), "speed-preset=veryfast",
              "!", "h264parse", "!", "mp4mux", "faststart=true"};
    } else {
        static const int cq[] = {45, 32, 20, 8};
        a += {"vp8enc", "end-usage=cq", QStringLiteral("cq-level=%1").arg(cq[q]), "deadline=1", "cpu-used=8",
              "threads=4", "keyframe-max-dist=60", "!", "webmmux"};
    }
    a += {"!", "filesink", QStringLiteral("location=%1").arg(outPath)};
    if (m_previewSize.isValid())
        a += {"t.", "!", "queue", "max-size-buffers=2", "leaky=downstream", "!", "videorate", "!",
              "video/x-raw,framerate=10/1", "!", "videoscale", "!", "videoconvert", "!",
              QStringLiteral("video/x-raw,format=RGB,width=%1,height=%2").arg(m_previewSize.width()).arg(m_previewSize.height()),
              "!", "fdsink", "fd=1"};
    return a;
}

void RecorderTab::onPortalReady(uint nodeId, QSize streamSize)
{
    if (m_state != State::Starting)
        return;

    m_outPath = uniqueOutputPath();
    m_proc = new QProcess(this);
    connect(m_proc, &QProcess::readyReadStandardOutput, this, &RecorderTab::consumePreview);
    const int portalFd = m_portal->pipeWireFd();
    m_proc->setChildProcessModifier([portalFd] { ::dup2(portalFd, kChildFd); }); // dup2 clears CLOEXEC
    connect(m_proc, &QProcess::finished, this, &RecorderTab::onProcessFinished);
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            m_portal->close();
            m_proc->deleteLater();
            m_proc = nullptr;
            setState(State::Idle);
            setStatus(tr("Could not start gst-launch-1.0 (install GStreamer)."));
        }
    });

    // Region mapping needs the monitor size; fall back to the logical screen size if the portal gave none.
    if (!streamSize.isValid() && m_regionBtn->isChecked())
        streamSize = m_regionScreen;
    m_proc->start("gst-launch-1.0", buildPipeline(nodeId, streamSize, m_outPath));

    m_elapsedStart = QDateTime::currentMSecsSinceEpoch();
    m_clock->start();
    setState(State::Recording);
    emit titleChanged(QStringLiteral("● ") + QFileInfo(m_outPath).completeBaseName());
}

void RecorderTab::stopRecording()
{
    if (m_state == State::Starting) {
        onRecordClicked();
        return;
    }
    if (m_state != State::Recording || !m_proc)
        return;
    setState(State::Stopping);
    m_clock->stop();
    ::kill(m_proc->processId(), SIGINT); // gst-launch -e: send EOS, finish the container
    QTimer::singleShot(8000, this, [this] {
        if (m_proc && m_proc->state() != QProcess::NotRunning)
            m_proc->kill();
    });
}

void RecorderTab::onProcessFinished(int exitCode, QProcess::ExitStatus)
{
    m_clock->stop();
    const QString log = QString::fromLocal8Bit(m_proc->readAllStandardError()).trimmed();
    m_proc->deleteLater();
    m_proc = nullptr;
    clearPreview();
    m_portal->close();

    const bool stoppedByUser = m_state == State::Stopping;
    setState(State::Idle);
    if (QFileInfo(m_outPath).size() > 0 && (stoppedByUser || exitCode == 0)) {
        setStatusLink(tr("Saved: "), m_outPath);
        Toast::showToast(this, tr("Saved %1").arg(QFileInfo(m_outPath).fileName()));
        m_name->setText(m_name->completer()->model()->index(0, 0).data().toString());
        refreshSuggestions();
    } else {
        setStatus(tr("Recording failed: %1").arg(log.isEmpty() ? tr("encoder exited with code %1").arg(exitCode) : log.right(300)));
        QFile::remove(m_outPath);
    }
}
