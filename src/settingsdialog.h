#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QSlider;
class QSpinBox;

// Defaults applied to every new recorder tab. Stored in QSettings under "defaults/".
// Nothing is saved automatically when recording; only this dialog changes them.
struct DefaultSettings {
    QString folder;
    QString format = QStringLiteral("mp4"); // "mp4" | "webm"
    int quality = 2;                        // index: Low, Medium, High, Very high
    int fps = 30;
    int delay = 3;
    bool cursor = true;
    bool audio = false;
    int volume = 100;
    bool fullscreen = false; // false = start in "Select Region" mode

    static DefaultSettings factory();
    static DefaultSettings load();
    void save() const;
};

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget *parent = nullptr);

private:
    void setValues(const DefaultSettings &d);
    DefaultSettings values() const;

    QLineEdit *m_folder = nullptr;
    QComboBox *m_format = nullptr;
    QComboBox *m_quality = nullptr;
    QSpinBox *m_fps = nullptr;
    QSpinBox *m_delay = nullptr;
    QCheckBox *m_cursor = nullptr;
    QCheckBox *m_audio = nullptr;
    QSlider *m_volume = nullptr;
    QComboBox *m_mode = nullptr;
};

#endif // SETTINGSDIALOG_H
