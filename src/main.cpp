#include <QCommandLineParser>
#include <QStyleHints>
#include <QApplication>
#include <QDebug>
#include <QFontDatabase>
#include <QAction>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include "recordertab.h"
#include "settingsdialog.h"
#include "toast.h"

// Tool button that draws a geometrically centered "+" (font glyphs sit off-center).
class PlusButton : public QToolButton {
public:
    using QToolButton::QToolButton;

protected:
    void paintEvent(QPaintEvent *e) override
    {
        QToolButton::paintEvent(e); // background/hover only; the button has no text
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal arm = qMin(width(), height()) * 0.26;
        QPen pen(palette().buttonText().color(), qMax(1.5, qMin(width(), height()) / 11.0));
        pen.setCapStyle(Qt::FlatCap);
        p.setPen(pen);
        const QPointF c(width() / 2.0, height() / 2.0);
        p.drawLine(QPointF(c.x() - arm, c.y()), QPointF(c.x() + arm, c.y()));
        p.drawLine(QPointF(c.x(), c.y() - arm), QPointF(c.x(), c.y() + arm));
    }
};

class MainWindow : public QMainWindow {
public:
    MainWindow()
    {
        setWindowTitle("QtScreenRecorder");
        m_tabs = new QTabWidget;
        m_tabs->setTabsClosable(true);
        m_tabs->setMovable(true);
        setCentralWidget(m_tabs);

        auto *add = new PlusButton;
        add->setToolTip(tr("New Capture (Ctrl+T)"));
        add->setAutoRaise(true);
        QFont addFont = add->font();
        addFont.setPointSizeF(addFont.pointSizeF() * 1.05); // same size as the hamburger (1.5 * 0.7)
        addFont.setBold(true);
        add->setFont(addFont);
        add->setText("+"); // sizing only; PlusButton paints the glyph itself
        add->setFixedSize(add->sizeHint());
        add->setText(QString());
        auto *burger = new QToolButton;
        burger->setText(QString(QChar(0x2630))); // ☰
        burger->setToolTip(tr("Menu (Alt)"));
        burger->setAutoRaise(true);
        QFont burgerFont = addFont;
        burgerFont.setPointSizeF(addFont.pointSizeF());
        burger->setFont(burgerFont);
        auto *corner = new QWidget;
        auto *cl = new QHBoxLayout(corner);
        cl->setContentsMargins(0, 0, 8, 0); // 8 px right margin
        cl->setSpacing(0);
        cl->addWidget(burger);
        cl->addWidget(add);
        m_tabs->setCornerWidget(corner, Qt::TopRightCorner);
        connect(burger, &QToolButton::clicked, this, [this] { menuBar()->setVisible(!menuBar()->isVisible()); });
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

        // The menu bar is hidden by default; tapping Alt toggles it. Actions with
        // shortcuts are also added to the window so they keep working while it is hidden.
        addAction(newAct);
        addAction(quitAct);
        menuBar()->hide();
        qApp->installEventFilter(this);

        addTab();
        resize(820, 560);
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() != QEvent::KeyPress && e->type() != QEvent::KeyRelease)
            return QMainWindow::eventFilter(o, e);
        auto *w = qobject_cast<QWidget *>(o);
        if (!w || w->window() != this)
            return QMainWindow::eventFilter(o, e);
        auto *k = static_cast<QKeyEvent *>(e);
        if (e->type() == QEvent::KeyPress) {
            m_altAlone = k->key() == Qt::Key_Alt && !k->isAutoRepeat();
        } else if (k->key() == Qt::Key_Alt && m_altAlone) {
            m_altAlone = false;
            menuBar()->setVisible(!menuBar()->isVisible());
        }
        return QMainWindow::eventFilter(o, e);
    }

    void closeEvent(QCloseEvent *e) override
    {
        bool busy = false;
        for (int i = 0; i < m_tabs->count(); ++i)
            busy |= static_cast<RecorderTab *>(m_tabs->widget(i))->isBusy();
        if (busy
            && QMessageBox::question(this, tr("Recording"), tr("A recording is in progress. Stop it and quit?"))
                   != QMessageBox::Yes) {
            e->ignore();
            return;
        }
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
    bool m_altAlone = false; // Alt was pressed with no other key since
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
    QGuiApplication::setDesktopFileName("io.github.srutz.qtscreenrecorder"); // Wayland app_id: matches the .desktop file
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
