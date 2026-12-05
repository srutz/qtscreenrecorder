#include "regionselector.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>

RegionSelector::RegionSelector(QScreen *screen)
    : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setCursor(Qt::CrossCursor);
    setScreen(screen);
    setGeometry(screen->geometry());
}

QRect RegionSelector::selection() const
{
    return QRect(m_start, m_current).normalized();
}

void RegionSelector::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(0, 0, 0, 110));
    if (m_dragging) {
        const QRect r = selection();
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        p.fillRect(r, Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setPen(QPen(QColor(0x3d, 0xa5, 0xff), 2));
        p.drawRect(r);
        p.setPen(Qt::white);
        p.drawText(r.topLeft() + QPoint(4, -6), QStringLiteral("%1 × %2").arg(r.width()).arg(r.height()));
    } else {
        p.setPen(Qt::white);
        p.drawText(rect(), Qt::AlignCenter, tr("Drag to select a region — Esc to cancel"));
    }
}

void RegionSelector::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    m_start = m_current = e->position().toPoint();
    m_dragging = true;
    update();
}

void RegionSelector::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_dragging)
        return;
    m_current = e->position().toPoint();
    update();
}

void RegionSelector::mouseReleaseEvent(QMouseEvent *e)
{
    if (!m_dragging || e->button() != Qt::LeftButton)
        return;
    m_current = e->position().toPoint();
    m_dragging = false;
    const QRect r = selection();
    m_done = true;
    if (r.width() < 16 || r.height() < 16)
        emit cancelled();
    else
        emit regionSelected(r, size());
    close();
}

void RegionSelector::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape) {
        m_done = true;
        emit cancelled();
        close();
    }
}
