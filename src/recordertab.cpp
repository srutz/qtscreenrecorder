#include "recordertab.h"

#include "regionselector.h"
#include "screencastportal.h"
#include "settingsdialog.h"
#include "toast.h"
#include "videoeditdialog.h"

#include <QButtonGroup>
#include <QBuffer>
#include <QClipboard>
#include <QDesktopServices>
#include <QIcon>
#include <QPixmap>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QRandomGenerator>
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
#include <QStyle>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QRegularExpression>
#include <QSlider>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QStringListModel>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#include <cmath>
#include <csignal>
#include <unistd.h>

namespace {
constexpr int kChildFd = 100; // fd number the encoder process sees the PipeWire socket on
int s_tabCounter = 0;

// Monochrome icons drawn in the palette's text colour (theme icons may be missing or coloured).
QIcon monoIcon(const QPalette &pal, bool refresh)
{
    const qreal dpr = 2.0;
    QPixmap pm(QSize(16, 16) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QColor c = pal.color(QPalette::Text);
    c.setAlpha(190);
    QPen pen(c, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    if (refresh) {
        p.drawArc(QRectF(3, 3, 10, 10), 40 * 16, 280 * 16);
        QPainterPath head;
        head.moveTo(11.5, 1.5);
        head.lineTo(12.6, 4.6);
        head.lineTo(9.4, 4.4);
        p.setBrush(c);
        p.drawPath(head);
    } else {
        p.drawLine(QPointF(4.5, 4.5), QPointF(11.5, 11.5));
        p.drawLine(QPointF(11.5, 4.5), QPointF(4.5, 11.5));
    }
    return QIcon(pm);
}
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
    auto *completer = new QCompleter(new QStringListModel(this), this);
    completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_name->setCompleter(completer);
    auto *suggestAction = m_name->addAction(monoIcon(palette(), true), QLineEdit::TrailingPosition);
    suggestAction->setToolTip(tr("Show filename suggestions"));
    auto *clearAction = m_name->addAction(monoIcon(palette(), false), QLineEdit::TrailingPosition);
    clearAction->setToolTip(tr("Clear"));
    clearAction->setVisible(false);
    connect(clearAction, &QAction::triggered, m_name, &QLineEdit::clear);
    connect(m_name, &QLineEdit::textChanged, this, [clearAction](const QString &t) { clearAction->setVisible(!t.isEmpty()); });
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
    m_regionBtn->setChecked(true); // region is the default; recording stays disabled until one is selected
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
    m_delay = new QSpinBox;
    m_delay->setRange(0, 30);
    m_delay->setValue(3);
    m_delay->setSuffix(tr(" s"));
    m_delay->setSpecialValueText(tr("None"));
    m_cursor = new QCheckBox(tr("Record mouse cursor"));
    m_cursor->setChecked(true);
    auto *paramBox = new QGroupBox(tr("Capture parameters"));
    auto *paramForm = new QFormLayout(paramBox);
    paramForm->addRow(tr("Format:"), m_format);
    paramForm->addRow(tr("Quality:"), m_quality);
    auto *fpsRow = new QHBoxLayout;
    fpsRow->setContentsMargins(0, 0, 0, 0);
    fpsRow->addWidget(m_fps, 1);
    fpsRow->addSpacing(12);
    fpsRow->addWidget(new QLabel(tr("Delay:")));
    fpsRow->addWidget(m_delay, 1);
    paramForm->addRow(tr("FPS:"), fpsRow);
    paramForm->addRow(QString(), m_cursor);
    connect(m_format, &QComboBox::currentIndexChanged, this, [this] { refreshSuggestions(); });

    // --- Audio group
    m_audio = new QCheckBox(tr("Record audio"));
    m_audioSrc = new QComboBox;
    m_audioSrc->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_audioSrc->setMinimumContentsLength(20);
    populateAudioSources();
    m_volume = new QSlider(Qt::Horizontal);
    m_volume->setRange(0, 200);
    m_volume->setValue(100);
    m_volumeLabel = new QLabel;
    m_volumeLabel->setMinimumWidth(m_volumeLabel->fontMetrics().horizontalAdvance("200%") + 4);
    m_volumeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_meter = new QProgressBar;
    m_meter->setRange(0, 60); // -60 dB .. 0 dB
    m_meter->setTextVisible(false);
    m_meter->setFixedHeight(10);
    auto *audioBox = new QGroupBox(tr("Audio"));
    auto *audioForm = new QFormLayout(audioBox);
    audioForm->addRow(m_audio);
    audioForm->addRow(tr("Source:"), m_audioSrc);
    auto *volRow = new QHBoxLayout;
    volRow->setContentsMargins(0, 0, 0, 0);
    volRow->addWidget(m_volume, 1);
    volRow->addWidget(m_volumeLabel);
    audioForm->addRow(tr("Volume:"), volRow);
    audioForm->addRow(tr("Level:"), m_meter);
    auto syncAudio = [this] {
        const bool on = m_audio->isChecked();
        m_audioSrc->setEnabled(on);
        m_volume->setEnabled(on);
        m_volumeLabel->setText(QStringLiteral("%1%").arg(m_volume->value()));
    };
    connect(m_audio, &QCheckBox::toggled, this, [this, syncAudio] { syncAudio(); restartMeter(); });
    connect(m_audioSrc, &QComboBox::currentIndexChanged, this, [this] { restartMeter(); });
    connect(m_volume, &QSlider::valueChanged, this, syncAudio);
    syncAudio();

    m_settings = new QWidget;
    auto *setLay = new QVBoxLayout(m_settings);
    setLay->setContentsMargins(0, 0, 0, 0);
    setLay->addWidget(outBox);
    setLay->addWidget(areaBox);
    setLay->addWidget(paramBox);
    setLay->addWidget(audioBox);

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
        } else if (link == QLatin1String("qsr-folder:")) {
            // select the file in the file manager; fall back to just opening its folder
            const QString uri = QUrl::fromLocalFile(m_savedPath).toString(QUrl::FullyEncoded);
            QDBusMessage msg = QDBusMessage::createMethodCall("org.freedesktop.FileManager1", "/org/freedesktop/FileManager1",
                                                              "org.freedesktop.FileManager1", "ShowItems");
            msg.setArguments({QStringList{uri}, QString()});
            if (QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000).type() == QDBusMessage::ErrorMessage)
                QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_savedPath).absolutePath()));
        } else {
            QDesktopServices::openUrl(QUrl(link)); // opens with the system's default application
        }
    });

    m_preview = new QLabel;
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setMinimumSize(336, 210);
    m_preview->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_preview->setStyleSheet("background:palette(base); border:1px solid palette(dark); border-radius:4px; padding:8px;");
    m_preview->installEventFilter(this);
    m_countTimer = new QTimer(this);
    m_countTimer->setInterval(1000);
    clearPreview();

    auto *left = new QVBoxLayout;
    left->addWidget(m_settings);
    left->addStretch(1);
    left->addWidget(m_status);
    left->addSpacing(16);
    left->addWidget(m_record);
    auto *leftW = new QWidget;
    leftW->setLayout(left);
    leftW->setMinimumWidth(400);
    left->setContentsMargins(0, 0, 0, 0);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(leftW);
    m_edit = new QPushButton(tr("Edit…"), m_preview); // overlaid inside the preview area
    m_edit->setToolTip(VideoEditDialog::missingTools().isEmpty()
                           ? tr("Cut, rotate, crop or convert the last recording to a GIF")
                           : tr("Editing needs ffmpeg and ffprobe, which are not installed"));
    m_edit->setMinimumHeight(32);
    m_edit->adjustSize();
    m_edit->raise();
    m_edit->setCursor(Qt::PointingHandCursor);
    m_edit->hide(); // only shown once something has been captured
    connect(m_edit, &QPushButton::clicked, this, &RecorderTab::editLastCapture);
    splitter->addWidget(m_preview);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({430, 336});

    auto *lay = new QHBoxLayout(this);
    lay->addWidget(splitter);

    loadSettings();
    refreshSuggestions();
    m_name->setText(m_name->completer()->model()->index(0, 0).data().toString());
    updateUi();
    restartMeter();
}

void RecorderTab::loadSettings()
{
    // Defaults come from the Settings dialog; nothing is remembered from the last recording.
    const DefaultSettings d = DefaultSettings::load();
    m_folder->setText(d.folder);
    m_format->setCurrentIndex(qMax(0, m_format->findData(d.format)));
    m_quality->setCurrentIndex(qBound(0, d.quality, m_quality->count() - 1));
    m_fps->setValue(d.fps);
    m_delay->setValue(d.delay);
    m_cursor->setChecked(d.cursor);
    if (m_audio->isEnabled()) {
        m_audio->setChecked(d.audio);
        m_volume->setValue(d.volume);
    }
    // A region cannot be a default (it needs a fresh selection), but "Fullscreen / Window" can.
    if (d.fullscreen)
        m_fullBtn->setChecked(true);
}

RecorderTab::~RecorderTab()
{
    stopMeter();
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
    m_selecting = true;
    updateUi();
    window()->hide(); // keep our own window out of the screenshot and the selection

    // Wayland clients cannot grab the desktop, so ask the Screenshot portal (may prompt once).
    QTimer::singleShot(300, this, [this] {
        const QString token = QStringLiteral("qsrshot%1").arg(QRandomGenerator::global()->generate(), 0, 16);
        QString sender = QDBusConnection::sessionBus().baseService();
        sender.remove(':');
        sender.replace('.', '_');
        m_shotPath = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
        QDBusConnection::sessionBus().connect("org.freedesktop.portal.Desktop", m_shotPath,
                                              "org.freedesktop.portal.Request", "Response", this,
                                              SLOT(onScreenshotResponse(uint, QVariantMap)));
        QDBusMessage msg = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop",
                                                          "/org/freedesktop/portal/desktop",
                                                          "org.freedesktop.portal.Screenshot", "Screenshot");
        msg.setArguments({QString(), QVariantMap{{"handle_token", token}, {"interactive", false}}});
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
            if (w->isError()) { // no portal: fall back to the plain translucent overlay
                onScreenshotResponse(1, {});
            }
            w->deleteLater();
        });
    });
}

void RecorderTab::onScreenshotResponse(uint code, const QVariantMap &results)
{
    QDBusConnection::sessionBus().disconnect("org.freedesktop.portal.Desktop", m_shotPath,
                                             "org.freedesktop.portal.Request", "Response", this,
                                             SLOT(onScreenshotResponse(uint, QVariantMap)));
    QPixmap bg;
    if (code == 0)
        bg.load(QUrl(results.value("uri").toString()).toLocalFile());
    showSelector(bg);
}

void RecorderTab::showSelector(const QPixmap &background)
{
    QScreen *screen = window()->windowHandle() ? window()->windowHandle()->screen() : QGuiApplication::primaryScreen();
    m_shot = QPixmap();
    auto *sel = new RegionSelector(screen);
    if (!background.isNull()) {
        QPixmap bg = background;
        bg.setDevicePixelRatio(double(bg.width()) / screen->geometry().width());
        m_shot = bg;
        sel->setBackground(bg);
    }
    const qreal dpr = screen->devicePixelRatio();
    const QRect screenGeometry = screen->geometry();
    connect(sel, &RegionSelector::regionSelected, this, [this, dpr, screenGeometry](const QRect &r, const QSize &s) {
        m_region = r;
        m_regionScreen = s;
        m_regionScreenGeometry = screenGeometry;
        m_regionDpr = dpr;
        m_regionShot = m_shot.isNull() ? QPixmap()
                                       : m_shot.copy(QRect(r.topLeft() * dpr, r.size() * dpr));
        m_selecting = false;
        window()->show();
        updateUi();
    });
    connect(sel, &RegionSelector::cancelled, this, [this] {
        m_selecting = false;
        if (m_region.isEmpty())
            m_fullBtn->setChecked(true);
        window()->show();
        updateUi();
    });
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
    auto iconHtml = [](const char *themeName, const QString &fallback) {
        const QIcon icon = QIcon::fromTheme(themeName);
        if (icon.isNull())
            return fallback;
        QByteArray png;
        QBuffer buf(&png);
        buf.open(QIODevice::WriteOnly);
        icon.pixmap(14, 14).save(&buf, "PNG");
        return QStringLiteral("<img src=\"data:image/png;base64,%1\" width=14 height=14>").arg(QString::fromLatin1(png.toBase64()));
    };
    const QString copy = iconHtml("edit-copy", QStringLiteral("⧉"));
    const QString folder = iconHtml("folder-open", QStringLiteral("📂"));
    m_status->setTextFormat(Qt::RichText);
    m_status->setText(prefix.toHtmlEscaped()
                      + QStringLiteral("<a href=\"%1\">%2</a> &nbsp;<a href=\"qsr-copy:\" title=\"%3\" style=\"text-decoration:none\">%4</a> &nbsp;<a href=\"qsr-folder:\" title=\"%5\" style=\"text-decoration:none\">%6</a>")
                            .arg(QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded).toHtmlEscaped(),
                                 QFileInfo(path).fileName().toHtmlEscaped(), tr("Copy full path to clipboard"), copy)
                            .arg(tr("Show in folder"), folder));
    m_status->setToolTip(path);
}

void RecorderTab::clearPreview()
{
    // placeholder text: the theme's text colour, slightly softened toward the background
    const QPalette app = QGuiApplication::palette();
    const QColor fg = app.color(QPalette::WindowText);
    const QColor bg = app.color(QPalette::Base);
    QPalette pal = m_preview->palette();
    pal.setColor(QPalette::WindowText, QColor::fromRgbF(fg.redF() * 0.75 + bg.redF() * 0.25,
                                                        fg.greenF() * 0.75 + bg.greenF() * 0.25,
                                                        fg.blueF() * 0.75 + bg.blueF() * 0.25));
    m_preview->setPalette(pal);
    m_previewBuf.clear();
    if (m_regionBtn->isChecked() && !m_regionShot.isNull() && m_state == State::Idle) {
        m_preview->setPixmap(m_regionShot.scaled(m_preview->contentsRect().size() * m_preview->devicePixelRatio(),
                                                 Qt::KeepAspectRatio, Qt::SmoothTransformation));
        return;
    }
    m_preview->setPixmap(QPixmap());
    m_preview->setText(tr("Live preview appears here while recording"));
}

void RecorderTab::placeEditButton()
{
    m_edit->adjustSize();
    m_edit->move((m_preview->width() - m_edit->width()) / 2, m_preview->height() - m_edit->height() - 10);
}

void RecorderTab::showEditButton()
{
    placeEditButton();
    m_edit->show();
    m_edit->raise();
}

bool RecorderTab::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_preview && e->type() == QEvent::Resize) {
        placeEditButton();
        if (m_state == State::Idle)
            clearPreview();
    }
    return QWidget::eventFilter(o, e);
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
    m_preview->setPixmap(QPixmap::fromImage(img).scaled(m_preview->contentsRect().size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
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
    if (idle && !m_lastCapture.isEmpty())
        showEditButton();
    else
        m_edit->hide();
    const bool region = m_regionBtn->isChecked();
    m_regionLabel->setText(region ? (m_region.isEmpty() ? tr("No region selected")
                                                        : tr("Region %1×%2 at (%3, %4)")
                                                              .arg(m_region.width()).arg(m_region.height())
                                                              .arg(m_region.x()).arg(m_region.y()))
                                  : QString());
    switch (m_state) {
    case State::Idle:
        cancelCountdown();
        clearPreview();
        m_record->setText(tr("Start Recording"));
        m_record->setEnabled(!m_selecting && (!region || !m_region.isEmpty()));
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

void RecorderTab::populateAudioSources()
{
    m_audioSrc->addItem(tr("System default"), QString());
    QProcess pa;
    pa.start("pactl", {"list", "sources"});
    if (!pa.waitForFinished(2000) || pa.exitCode() != 0) {
        m_audio->setEnabled(false);
        m_audio->setToolTip(tr("Audio is unavailable (pactl / PulseAudio / PipeWire-Pulse not found)."));
        m_audioSrc->setEnabled(false);
        return;
    }
    const QStringList lines = QString::fromLocal8Bit(pa.readAllStandardOutput()).split('\n');
    QString name;
    for (const QString &raw : lines) {
        const QString l = raw.trimmed();
        if (l.startsWith("Name: "))
            name = l.mid(6);
        else if (l.startsWith("Description: ") && !name.isEmpty()) {
            m_audioSrc->addItem(l.mid(13), name);
            name.clear();
        }
    }
}

double RecorderTab::audioGain() const
{
    return m_volume->value() / 100.0;
}

void RecorderTab::stopMeter()
{
    if (m_meterProc) {
        m_meterProc->disconnect(this);
        m_meterProc->kill();
        m_meterProc->waitForFinished(500);
        delete m_meterProc;
        m_meterProc = nullptr;
    }
    m_meterBuf.clear();
    if (m_meter)
        m_meter->setValue(0);
}

void RecorderTab::restartMeter()
{
    stopMeter();
    if (!m_audio->isChecked())
        return;
    m_meterProc = new QProcess(this);
    m_meterProc->setProcessChannelMode(QProcess::SeparateChannels);
    connect(m_meterProc, &QProcess::readyReadStandardOutput, this, &RecorderTab::consumeMeter);
    QStringList a = {"-oL", "gst-launch-1.0", "-m", "pulsesrc"}; // line-buffered: stdout is a pipe
    const QString dev = m_audioSrc->currentData().toString();
    if (!dev.isEmpty())
        a << QStringLiteral("device=%1").arg(dev);
    a += {"!", "level", "interval=80000000", "post-messages=true", "!", "fakesink"};
    m_meterProc->start("stdbuf", a);
}

void RecorderTab::consumeMeter()
{
    if (!m_meterProc)
        return;
    m_meterBuf += m_meterProc->readAllStandardOutput();
    static const QRegularExpression re(R"(peak=\(GValueArray\)<([^>]*)>)");
    double peak = -100;
    bool got = false;
    qsizetype nl;
    while ((nl = m_meterBuf.indexOf('\n')) >= 0) {
        const QString line = QString::fromLocal8Bit(m_meterBuf.left(nl));
        m_meterBuf.remove(0, nl + 1);
        const auto m = re.match(line);
        if (!m.hasMatch())
            continue;
        for (const QString &v : m.captured(1).split(',')) {
            bool ok = false;
            const double d = v.trimmed().toDouble(&ok);
            if (ok) {
                peak = qMax(peak, d);
                got = true;
            }
        }
    }
    if (got) {
        const double db = peak + 20.0 * std::log10(qMax(audioGain(), 0.001)); // show level after gain
        m_meter->setValue(qBound(0, int(db + 60.0), 60));
    }
}

QString RecorderTab::plannedPath() const
{
    QString base = m_name->text().trimmed();
    if (base.isEmpty())
        base = QStringLiteral("screencast-%1").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss"));
    base.replace('/', '_');
    const QString ext = extension();
    if (base.endsWith('.' + ext))
        base.chop(ext.size() + 1);
    return QDir(m_folder->text()).filePath(base + '.' + ext);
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
    for (int i = 1; QFileInfo::exists(path); ++i) // pick a free name
        path = dir.filePath(QStringLiteral("%1-%2.%3").arg(base).arg(i).arg(ext));
    return path;
}

void RecorderTab::onRecordClicked()
{
    switch (m_state) {
    case State::Idle: {
        const QString planned = plannedPath();
        m_pendingPath.clear();
        if (QFileInfo::exists(planned)) {
            QMessageBox box(QMessageBox::Warning, tr("File exists"),
                            tr("“%1” already exists.\nDo you want to overwrite it?").arg(QFileInfo(planned).fileName()),
                            QMessageBox::NoButton, this);
            auto *over = box.addButton(tr("Overwrite"), QMessageBox::DestructiveRole);
            auto *keep = box.addButton(tr("Keep both"), QMessageBox::AcceptRole);
            box.addButton(QMessageBox::Cancel);
            box.setDefaultButton(QMessageBox::Cancel);
            box.exec();
            if (box.clickedButton() == over)
                m_pendingPath = planned;
            else if (box.clickedButton() != keep)
                return;
        }
        if (m_pendingPath.isEmpty())
            m_pendingPath = uniqueOutputPath();
        setState(State::Starting);
        m_portal->start(!m_regionBtn->isChecked(), m_cursor->isChecked());
        break;
    }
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
    if (m_regionBtn->isChecked() && m_regionScreen.isValid()) {
        // The portal-reported size and the real frame size can differ (HiDPI), so normalize the
        // stream to the selected screen's physical size first; the crop then matches the selection.
        streamSize = QSize(qRound(m_regionScreen.width() * m_regionDpr) & ~1,
                           qRound(m_regionScreen.height() * m_regionDpr) & ~1);
        a += {"videoscale", "!", QStringLiteral("video/x-raw,width=%1,height=%2").arg(streamSize.width()).arg(streamSize.height()), "!"};
        const double sx = double(streamSize.width()) / m_regionScreen.width();
        const double sy = double(streamSize.height()) / m_regionScreen.height();
        // even dimensions are required for yuv420 encoders
        const int x = int(m_region.x() * sx) & ~1;
        const int y = int(m_region.y() * sy) & ~1;
        const int w = qMax(2, qMin(int(m_region.width() * sx), streamSize.width() - x) & ~1);
        const int h = qMax(2, qMin(int(m_region.height() * sy), streamSize.height() - y) & ~1);
        a += {"videocrop", QStringLiteral("left=%1").arg(x), QStringLiteral("top=%1").arg(y),
              QStringLiteral("right=%1").arg(qMax(0, streamSize.width() - x - w)),
              QStringLiteral("bottom=%1").arg(qMax(0, streamSize.height() - y - h)), "!",
              QStringLiteral("video/x-raw,width=%1,height=%2").arg(w).arg(h), "!"};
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
              "!", "h264parse", "!", "mp4mux", "name=mux", "faststart=true"};
    } else {
        static const int cq[] = {45, 32, 20, 8};
        a += {"vp8enc", "end-usage=cq", QStringLiteral("cq-level=%1").arg(cq[q]), "deadline=1", "cpu-used=8",
              "threads=4", "keyframe-max-dist=60", "!", "webmmux", "name=mux"};
    }
    a += {"!", "filesink", QStringLiteral("location=%1").arg(outPath)};
    if (m_audio->isChecked()) {
        a << "pulsesrc";
        const QString dev = m_audioSrc->currentData().toString();
        if (!dev.isEmpty())
            a << QStringLiteral("device=%1").arg(dev);
        a += {"do-timestamp=true", "!", "queue", "max-size-time=3000000000", "max-size-buffers=0", "max-size-bytes=0", "!",
              "audioconvert", "!", "audioresample", "!", "volume", QStringLiteral("volume=%1").arg(audioGain()), "!",
              "audio/x-raw,rate=48000,channels=2", "!", "audioconvert", "!"};
        if (extension() == "mp4")
            a += {"avenc_aac", "bitrate=160000", "!", "aacparse", "!", "mux."};
        else
            a += {"opusenc", "bitrate=128000", "!", "mux."};
    }
    if (m_previewSize.isValid())
        a += {"t.", "!", "queue", "max-size-buffers=2", "leaky=downstream", "!", "videorate", "!",
              "video/x-raw,framerate=10/1", "!", "videoscale", "!", "videoconvert", "!",
              QStringLiteral("video/x-raw,format=RGB,width=%1,height=%2").arg(m_previewSize.width()).arg(m_previewSize.height()),
              "!", "fdsink", "fd=1"};
    return a;
}

void RecorderTab::onPortalReady(uint nodeId, QSize streamSize, QRect streamGeometry)
{
    if (m_state != State::Starting)
        return;
    // The region was drawn on one screen; make sure the portal (or a remembered grant) gave us that one.
    if (m_regionBtn->isChecked() && streamGeometry.isValid() && m_regionScreenGeometry.isValid()) {
        const bool same = (streamGeometry.topLeft() - m_regionScreenGeometry.topLeft()).manhattanLength() <= 2
                          && qAbs(streamGeometry.width() - m_regionScreenGeometry.width()) <= 2
                          && qAbs(streamGeometry.height() - m_regionScreenGeometry.height()) <= 2;
        if (!same) {
            m_portal->forgetRestoreToken(); // a remembered grant for the wrong monitor must not stick
            m_portal->close();
            setState(State::Idle);
            setStatus(tr("The selected screen does not match the region's screen. Select the region again, "
                         "or choose the screen the region was drawn on."));
            return;
        }
    }
    if (m_delay->value() > 0)
        startCountdown(nodeId, streamSize);
    else
        beginEncoding(nodeId, streamSize);
}

void RecorderTab::startCountdown(uint nodeId, QSize streamSize)
{
    if (!m_countOverlay) {
        m_countOverlay = new QLabel(window());
        m_countOverlay->setAlignment(Qt::AlignCenter);
        m_countOverlay->setStyleSheet("background:rgba(0,0,0,150); color:white; font-size:200px; font-weight:bold;");
    }
    m_countLeft = m_delay->value();
    auto show = [this] {
        m_countOverlay->setText(QString::number(m_countLeft));
        m_countOverlay->setGeometry(window()->rect());
        m_countOverlay->raise();
        m_countOverlay->show();
        setStatus(tr("Recording starts in %1…").arg(m_countLeft));
    };
    show();
    m_countTimer->disconnect(this);
    connect(m_countTimer, &QTimer::timeout, this, [this, show, nodeId, streamSize] {
        if (--m_countLeft > 0) {
            show();
            return;
        }
        m_countTimer->stop();
        m_countOverlay->hide();
        beginEncoding(nodeId, streamSize);
    });
    m_countTimer->start();
}

void RecorderTab::cancelCountdown()
{
    m_countTimer->stop();
    if (m_countOverlay)
        m_countOverlay->hide();
}

void RecorderTab::beginEncoding(uint nodeId, QSize streamSize)
{
    m_outPath = m_pendingPath.isEmpty() ? uniqueOutputPath() : m_pendingPath;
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

void RecorderTab::editLastCapture()
{
    if (m_lastCapture.isEmpty() || !QFileInfo::exists(m_lastCapture)) {
        setStatus(tr("The recording no longer exists."));
        m_lastCapture.clear();
        m_edit->hide();
        return;
    }
    const QStringList missing = VideoEditDialog::missingTools();
    if (!missing.isEmpty()) {
        QMessageBox::warning(this, tr("Editing unavailable"),
                             tr("Editing needs %1, which was not found in PATH.\n\nInstall ffmpeg (for example “sudo apt install ffmpeg”) and try again.")
                                 .arg(missing.join(QStringLiteral(", "))));
        return;
    }
    VideoEditDialog dlg(m_lastCapture, window());
    connect(&dlg, &VideoEditDialog::exported, this, [this](const QString &path) {
        setStatusLink(tr("Saved: "), path);
        Toast::showToast(this, tr("Saved %1").arg(QFileInfo(path).fileName()));
        m_lastCapture = path; // further edits build on the exported file
    });
    dlg.exec();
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
        m_lastCapture = m_outPath;
        showEditButton();
        setStatusLink(tr("Saved: "), m_outPath);
        Toast::showToast(this, tr("Saved %1").arg(QFileInfo(m_outPath).fileName()));
        m_name->setText(m_name->completer()->model()->index(0, 0).data().toString());
        refreshSuggestions();
    } else {
        setStatus(tr("Recording failed: %1").arg(log.isEmpty() ? tr("encoder exited with code %1").arg(exitCode) : log.right(300)));
        QFile::remove(m_outPath);
    }
}
