#include <QApplication>
#include <QDebug>
#include <QFontDatabase>
#include <QMainWindow>
#include <QMessageBox>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include "recordertab.h"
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
        add->setToolTip(tr("New recorder tab"));
        add->setAutoRaise(true);
        m_tabs->setCornerWidget(add, Qt::TopRightCorner);
        connect(add, &QToolButton::clicked, this, [this] { addTab(); });
        connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);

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
    if (!QGuiApplication::platformName().startsWith("wayland")) {
        QMessageBox::critical(nullptr, "QtScreenRecorder", "This application only works on Wayland.");
        return 1;
    }

    int fontId = QFontDatabase::addApplicationFont(":/common/resources/fonts/Lucide.ttf");
    if (fontId == -1)
        qWarning("Failed to load icon font.");
    else
        qDebug() << "Icon font loaded:" << QFontDatabase::applicationFontFamilies(fontId).value(0);

    MainWindow w;
    w.show();
    return app.exec();
}
