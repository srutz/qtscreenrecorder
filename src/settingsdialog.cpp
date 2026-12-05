#include "settingsdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>

DefaultSettings DefaultSettings::factory()
{
    DefaultSettings d;
    d.folder = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    return d;
}

DefaultSettings DefaultSettings::load()
{
    const DefaultSettings f = factory();
    QSettings s;
    DefaultSettings d;
    d.folder = s.value("defaults/folder", f.folder).toString();
    d.format = s.value("defaults/format", f.format).toString();
    d.quality = s.value("defaults/quality", f.quality).toInt();
    d.fps = s.value("defaults/fps", f.fps).toInt();
    d.delay = s.value("defaults/delay", f.delay).toInt();
    d.cursor = s.value("defaults/cursor", f.cursor).toBool();
    d.audio = s.value("defaults/audio", f.audio).toBool();
    d.volume = s.value("defaults/volume", f.volume).toInt();
    d.fullscreen = s.value("defaults/fullscreen", f.fullscreen).toBool();
    return d;
}

void DefaultSettings::save() const
{
    QSettings s;
    s.setValue("defaults/folder", folder);
    s.setValue("defaults/format", format);
    s.setValue("defaults/quality", quality);
    s.setValue("defaults/fps", fps);
    s.setValue("defaults/delay", delay);
    s.setValue("defaults/cursor", cursor);
    s.setValue("defaults/audio", audio);
    s.setValue("defaults/volume", volume);
    s.setValue("defaults/fullscreen", fullscreen);
}

SettingsDialog::SettingsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Settings"));

    m_folder = new QLineEdit;
    auto *browse = new QPushButton(tr("Browse…"));
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Default output folder"), m_folder->text());
        if (!dir.isEmpty())
            m_folder->setText(dir);
    });
    auto *folderRow = new QHBoxLayout;
    folderRow->setContentsMargins(0, 0, 0, 0);
    folderRow->addWidget(m_folder, 1);
    folderRow->addWidget(browse);

    m_format = new QComboBox;
    m_format->addItem(tr("MP4 (H.264)"), "mp4");
    m_format->addItem(tr("WebM (VP8)"), "webm");
    m_quality = new QComboBox;
    m_quality->addItems({tr("Low"), tr("Medium"), tr("High"), tr("Very high")});
    m_fps = new QSpinBox;
    m_fps->setRange(1, 120);
    m_fps->setSuffix(tr(" fps"));
    m_delay = new QSpinBox;
    m_delay->setRange(0, 30);
    m_delay->setSuffix(tr(" s"));
    m_delay->setSpecialValueText(tr("None"));
    m_cursor = new QCheckBox(tr("Record mouse cursor"));
    m_audio = new QCheckBox(tr("Record audio"));
    m_volume = new QSlider(Qt::Horizontal);
    m_volume->setRange(0, 200);
    auto *volLabel = new QLabel;
    connect(m_volume, &QSlider::valueChanged, volLabel, [volLabel](int v) { volLabel->setText(QStringLiteral("%1%").arg(v)); });
    volLabel->setMinimumWidth(volLabel->fontMetrics().horizontalAdvance("200%") + 4);
    auto *volRow = new QHBoxLayout;
    volRow->setContentsMargins(0, 0, 0, 0);
    volRow->addWidget(m_volume, 1);
    volRow->addWidget(volLabel);
    m_mode = new QComboBox;
    m_mode->addItem(tr("Select Region…"), false);
    m_mode->addItem(tr("Fullscreen / Window"), true);

    auto *form = new QFormLayout;
    form->addRow(tr("Output folder:"), folderRow);
    form->addRow(tr("Format:"), m_format);
    form->addRow(tr("Quality:"), m_quality);
    form->addRow(tr("FPS:"), m_fps);
    form->addRow(tr("Delay:"), m_delay);
    form->addRow(QString(), m_cursor);
    form->addRow(QString(), m_audio);
    form->addRow(tr("Audio volume:"), volRow);
    form->addRow(tr("Capture area:"), m_mode);

    auto *resetPerms = new QPushButton(tr("Reset screen capture permissions"));
    connect(resetPerms, &QPushButton::clicked, this, [this, resetPerms] {
        QSettings s;
        s.remove("portal/restoreToken");
        resetPerms->setEnabled(false);
        resetPerms->setText(tr("Permissions reset"));
    });
    form->addRow(tr("Screen grabbing:"), resetPerms);

    auto *note = new QLabel(tr("These are the defaults for new tabs. Changes made in a tab are not saved."));
    note->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        values().save();
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this,
            [this] { setValues(DefaultSettings::factory()); });

    auto *lay = new QVBoxLayout(this);
    lay->addLayout(form);
    lay->addWidget(note);
    lay->addWidget(buttons);

    setValues(DefaultSettings::load());
    setMinimumWidth(440);
}

void SettingsDialog::setValues(const DefaultSettings &d)
{
    m_folder->setText(d.folder);
    m_format->setCurrentIndex(qMax(0, m_format->findData(d.format)));
    m_quality->setCurrentIndex(qBound(0, d.quality, m_quality->count() - 1));
    m_fps->setValue(d.fps);
    m_delay->setValue(d.delay);
    m_cursor->setChecked(d.cursor);
    m_audio->setChecked(d.audio);
    m_volume->setValue(d.volume);
    m_mode->setCurrentIndex(d.fullscreen ? 1 : 0);
}

DefaultSettings SettingsDialog::values() const
{
    DefaultSettings d;
    d.folder = m_folder->text().trimmed();
    if (d.folder.isEmpty())
        d.folder = DefaultSettings::factory().folder;
    d.format = m_format->currentData().toString();
    d.quality = m_quality->currentIndex();
    d.fps = m_fps->value();
    d.delay = m_delay->value();
    d.cursor = m_cursor->isChecked();
    d.audio = m_audio->isChecked();
    d.volume = m_volume->value();
    d.fullscreen = m_mode->currentData().toBool();
    return d;
}
