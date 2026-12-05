#include <QCommandLineParser>
#include <QStyleHints>
#include <QApplication>
#include <QDebug>
#include <QFontDatabase>
#include <QAction>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include "recordertab.h"
#include "settingsdialog.h"
#include "toast.h"

class MainWindow : public QMainWindow {
public:
    MainWindow()
    {
        setWindowTitle("QtScreenRecorder");
        m_tabs = new QTabWidget;
        m_tabs->setTabsClosable(true);
        m_tabs->setMovable(true);
        setCentralWidget(m_tabs);

        auto *add = new QToolButton;
        add->setText("+");
        add->setToolTip(tr("New Capture (Ctrl+T)"));
        add->setAutoRaise(true);
        QFont addFont = add->font();
        addFont.setPointSizeF(addFont.pointSizeF() * 1.5); // 50% larger than the default
        addFont.setBold(true);
        add->setFont(addFont);
        m_tabs->setCornerWidget(add, Qt::TopRightCorner);
        connect(add, &QToolButton::clicked, this, [this] { addTab(); });
        connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);

        auto *fileMenu = menuBar()->addMenu(tr("&File"));
        auto *newAct = fileMenu->addAction(tr("&New Capture"));
        newAct->setShortcut(QKeySequence::AddTab);
        connect(newAct, &QAction::triggered, this, [this] { addTab(); });
        fileMenu->addSeparator();
        auto *settingsAct = fileMenu->addAction(tr("&Settings…"));
        settingsAct->setMenuRole(QAction::NoRole);
        connect(settingsAct, &QAction::triggered, this, [this] { SettingsDialog(this).exec(); });
        fileMenu->addSeparator();
        auto *aboutAct = fileMenu->addAction(tr("&About"));
        aboutAct->setMenuRole(QAction::NoRole);
        connect(aboutAct, &QAction::triggered, this, [this] {
            QMessageBox::about(this, tr("About QtScreenRecorder"),
                               tr("<h3>QtScreenRecorder %1</h3>"
                                  "<p>A screen recorder for Linux Wayland desktops, built with Qt and GStreamer.</p>"
                                  "<p>Author: Stepan Rutz (stepan.rutz AT stepanrutz.com)<br>"
                                  "License: BSD 3-Clause. No warranty, no liability.</p>")
                                   .arg(QCoreApplication::applicationVersion()));
        });
        fileMenu->addSeparator();
        auto *quitAct = fileMenu->addAction(tr("&Quit"));
        quitAct->setShortcut(QKeySequence::Quit);
        connect(quitAct, &QAction::triggered, this, &QWidget::close);

        addTab();
        resize(820, 560);
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        for (int i = 0; i < m_tabs->count(); ++i)
            static_cast<RecorderTab *>(m_tabs->widget(i))->stopRecording();
        QMainWindow::closeEvent(e); // tab destructors finalize running encoders
    }

private:
    void addTab()
    {
        auto *tab = new RecorderTab;
        const int idx = m_tabs->addTab(tab, tr("Screencast %1").arg(++m_counter));
        connect(tab, &RecorderTab::titleChanged, this, [this, tab](const QString &t) {
            const int i = m_tabs->indexOf(tab);
            if (i >= 0)
                m_tabs->setTabText(i, t);
        });
        m_tabs->setCurrentIndex(idx);
    }

    void closeTab(int index)
    {
        auto *tab = static_cast<RecorderTab *>(m_tabs->widget(index));
        if (tab->isBusy()
            && QMessageBox::question(this, tr("Recording"), tr("This tab is recording. Stop and close it?"))
                   != QMessageBox::Yes)
            return;
        m_tabs->removeTab(index);
        delete tab; // finalizes the recording
        if (m_tabs->count() == 0)
            addTab();
    }

    QTabWidget *m_tabs = nullptr;
    int m_counter = 0;
};

int main(int argc, char *argv[])
{
    // This tool only supports Wayland.
    if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
        qCritical("QtScreenRecorder only works on Wayland (WAYLAND_DISPLAY is not set).");
        return 1;
    }
    qputenv("QT_QPA_PLATFORM", "wayland");

    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("qtscreenrecorder");
    QCoreApplication::setApplicationName("qtscreenrecorder"); // used by QSettings
    QCoreApplication::setApplicationVersion(PROJECT_VERSION_STRING);
    if (!QGuiApplication::platformName().startsWith("wayland")) {
        QMessageBox::critical(nullptr, "QtScreenRecorder", "This application only works on Wayland.");
        return 1;
    }

    QCommandLineParser parser;
    parser.setApplicationDescription("Wayland screen recorder");
    parser.addHelpOption();
    QCommandLineOption themeOpt({"t", "theme"}, "Color scheme: dark, light or system (default).", "mode", "system");
    QCommandLineOption darkOpt("dark", "Shortcut for --theme dark.");
    QCommandLineOption lightOpt("light", "Shortcut for --theme light.");
    parser.addOptions({themeOpt, darkOpt, lightOpt});
    parser.process(app);
    QString theme = parser.value(themeOpt).toLower();
    if (parser.isSet(darkOpt))
        theme = "dark";
    else if (parser.isSet(lightOpt))
        theme = "light";
    if (theme == "dark")
        QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
    else if (theme == "light")
        QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
    else if (theme != "system")
        qWarning("Unknown theme '%s' (use dark, light or system); using system.", qPrintable(theme));

    int fontId = QFontDatabase::addApplicationFont(":/common/resources/fonts/Lucide.ttf");
    if (fontId == -1)
        qWarning("Failed to load icon font.");

    MainWindow w;
    w.show();
    return app.exec();
}
