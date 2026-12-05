

#include "toast.h"
#include <QMainWindow>
#include <QLabel>
#include <QVBoxLayout>
#include <QTimer>
#include <QDebug>
#include <QApplication>


static QMainWindow* getMainWindow(const QWidget *widget) {
    return qobject_cast<QMainWindow *>(widget->window());
}


Toast::Toast(const QString &message, int duration, QWidget *parent)
    : QWidget(parent)
{
    // A child widget of the window: top-level windows cannot be positioned on Wayland.
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    auto layout = new QVBoxLayout(this);
    auto label = new QLabel(message, this);
    label->setStyleSheet("color: white; background-color: rgba(0, 0, 0, 0.85); padding: 10px; border-radius: 5px;");
    label->setAlignment(Qt::AlignCenter);
    layout->addWidget(label, Qt::AlignCenter);
    layout->setContentsMargins(0, 0, 0, 0);
    setLayout(layout);
    QTimer::singleShot(duration, this, &Toast::deleteLater);
}

void Toast::showAtTopCenterOf(QWidget *parentWindow)
{
    if (!parentWindow)
        return;
    adjustSize();
    const int x = (parentWindow->width() - width()) / 2;
    const int y = parentWindow->height() - height() - 12;
    move(x, y);
    show();
    raise();
}

void Toast::showToast(const QWidget *widget, const QString &message, int duration)
{
    QWidget *win = widget->window();
    Toast *toast = new Toast(message, duration, win);
    toast->showAtTopCenterOf(win);
}
