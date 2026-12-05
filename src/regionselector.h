#ifndef REGIONSELECTOR_H
#define REGIONSELECTOR_H

#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QWidget>

// Fullscreen translucent overlay on which the user drags a rectangle.
class RegionSelector : public QWidget {
    Q_OBJECT
public:
    explicit RegionSelector(QScreen *screen);

    // optional screenshot of the desktop, painted behind the dimming layer
    void setBackground(const QPixmap &pm) { m_bg = pm; }

signals:
    // region in logical (device independent) coordinates of the screen
    void regionSelected(const QRect &region, const QSize &screenSize);
    void cancelled();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    QPixmap m_bg;
    QPoint m_start, m_current;
    bool m_dragging = false;
    bool m_done = false;
    QRect selection() const;
};

#endif // REGIONSELECTOR_H
