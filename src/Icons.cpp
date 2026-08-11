#include "Icons.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace {

// iconfont 视觉加重：粗线、圆头端点、深色墨迹
const QColor kInk(0x22, 0x2f, 0x36);
const QColor kAccent(0x16, 0x68, 0xdc);
const QColor kPanel(0x5a, 0x6b, 0x78);

template <typename Fn>
QIcon paintIcon(Fn &&fn)
{
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    fn(p);
    p.end();
    return QIcon(pm);
}

void stroke(QPainter &p, const QColor &color, qreal width = 4.0)
{
    p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
}

QIcon penIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kInk);
        p.drawLine(QPointF(15, 49), QPointF(42, 22));
        p.drawLine(QPointF(42, 22), QPointF(50, 30));
        p.drawLine(QPointF(50, 30), QPointF(47, 33));
        p.setPen(QPen(kInk, 4.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(42, 22), QPointF(45, 19));
    });
}

QIcon eraserIcon()
{
    return paintIcon([](QPainter &p) {
        p.translate(32, 32);
        p.rotate(-45);
        p.setPen(QPen(QColor(0x22, 0x2f, 0x36), 4.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(-17, -11, 34, 22), 5, 5);
        p.setBrush(QColor(0xf4, 0x8f, 0xb1));
        p.drawRoundedRect(QRectF(-17, -11, 11, 22), 5, 5);
    });
}

QIcon undoIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kInk);
        QPainterPath a;
        a.arcMoveTo(QRectF(18, 16, 30, 30), 180.0);
        a.arcTo(QRectF(18, 16, 30, 30), 180.0, 180.0);
        p.drawPath(a);
        p.drawLine(QPointF(18, 31), QPointF(18, 20));
        p.drawLine(QPointF(18, 20), QPointF(28, 26));
    });
}

QIcon redoIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kInk);
        QPainterPath a;
        a.arcMoveTo(QRectF(16, 16, 30, 30), 0.0);
        a.arcTo(QRectF(16, 16, 30, 30), 0.0, -180.0);
        p.drawPath(a);
        p.drawLine(QPointF(46, 31), QPointF(46, 20));
        p.drawLine(QPointF(46, 20), QPointF(36, 26));
    });
}

QIcon trashIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kInk);
        p.drawRoundedRect(QRectF(27, 12, 10, 6), 2, 2);
        p.drawLine(QPointF(16, 18), QPointF(48, 18));
        p.drawLine(QPointF(20, 18), QPointF(21, 50));
        p.drawLine(QPointF(44, 18), QPointF(43, 50));
        p.drawRoundedRect(QRectF(21, 24, 22, 26), 4, 4);
        p.drawLine(QPointF(28, 27), QPointF(28, 44));
        p.drawLine(QPointF(32, 27), QPointF(32, 44));
        p.drawLine(QPointF(36, 27), QPointF(36, 44));
    });
}

QIcon freezeIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kAccent);
        p.drawLine(QPointF(32, 12), QPointF(32, 52));
        p.drawLine(QPointF(14, 22), QPointF(50, 42));
        p.drawLine(QPointF(14, 42), QPointF(50, 22));
        p.setPen(QPen(kAccent, 4, Qt::SolidLine, Qt::RoundCap));
        p.drawPoint(QPointF(32, 32));
    });
}

QIcon cameraIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kInk);
        p.drawRoundedRect(QRectF(12, 24, 40, 26), 4, 4);
        p.drawRoundedRect(QRectF(26, 18, 12, 7), 2, 2);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(32, 37), 8, 8);
        p.drawPoint(QPointF(32, 37));
    });
}

QIcon fullscreenIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kInk);
        p.drawLine(QPointF(18, 34), QPointF(18, 18));
        p.drawLine(QPointF(18, 18), QPointF(34, 18));
        p.drawLine(QPointF(46, 34), QPointF(46, 18));
        p.drawLine(QPointF(46, 18), QPointF(30, 18));
        p.drawLine(QPointF(18, 30), QPointF(18, 46));
        p.drawLine(QPointF(18, 46), QPointF(34, 46));
        p.drawLine(QPointF(46, 30), QPointF(46, 46));
        p.drawLine(QPointF(46, 46), QPointF(30, 46));
    });
}

QIcon settingsIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kInk, 3.4);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * M_PI / 4.0;
            const qreal c = std::cos(a), s = std::sin(a);
            p.drawLine(QPointF(32 + c * 16, 32 + s * 16),
                       QPointF(32 + c * 23, 32 + s * 23));
        }
        p.setBrush(QColor(0xff, 0xff, 0xff));
        p.drawEllipse(QPointF(32, 32), 9, 9);
        p.setBrush(QColor(0xff, 0xff, 0xff));
        p.drawEllipse(QPointF(32, 32), 3.2, 3.2);
    });
}

QIcon paletteIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kInk, 2.5);
        QPainterPath ring;
        ring.addEllipse(QPointF(32, 33), 17, 17);
        p.drawPath(ring);
        p.setBrush(QColor(0xe5, 0x39, 0x35));
        p.drawEllipse(QPointF(24, 24), 3.5, 3.5);
        p.setBrush(QColor(0x43, 0xa0, 0x47));
        p.drawEllipse(QPointF(42, 26), 3.5, 3.5);
        p.setBrush(QColor(0x1e, 0x88, 0xe5));
        p.drawEllipse(QPointF(21, 41), 3.5, 3.5);
        p.setBrush(QColor(0xf4, 0x51, 0x1e));
        p.drawEllipse(QPointF(44, 42), 3.5, 3.5);
    });
}

QIcon menuIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kInk);
        p.drawLine(QPointF(14, 20), QPointF(50, 20));
        p.drawLine(QPointF(14, 32), QPointF(50, 32));
        p.drawLine(QPointF(14, 44), QPointF(50, 44));
    });
}

QIcon minimizeIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kInk);
        p.drawLine(QPointF(14, 14), QPointF(50, 14));
        p.drawLine(QPointF(14, 44), QPointF(50, 44));
        p.drawLine(QPointF(32, 22), QPointF(32, 36));
        p.drawLine(QPointF(32, 36), QPointF(44, 32));
        p.drawLine(QPointF(32, 36), QPointF(20, 32));
    });
}

QIcon keystoneIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kInk);
        p.drawLine(QPointF(24, 17), QPointF(40, 17));
        p.drawLine(QPointF(40, 17), QPointF(48, 48));
        p.drawLine(QPointF(48, 48), QPointF(16, 48));
        p.drawLine(QPointF(16, 48), QPointF(24, 17));
        p.setPen(QPen(kAccent, 4.5, Qt::SolidLine, Qt::RoundCap));
        p.drawPoint(QPointF(24, 17));
        p.drawPoint(QPointF(40, 17));
        p.drawPoint(QPointF(48, 48));
        p.drawPoint(QPointF(16, 48));
    });
}

QIcon moveIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kInk);
        p.drawLine(QPointF(32, 10), QPointF(32, 54));
        p.drawLine(QPointF(10, 32), QPointF(54, 32));
        p.drawLine(QPointF(32, 14), QPointF(42, 24));
        p.drawLine(QPointF(32, 14), QPointF(22, 24));
        p.drawLine(QPointF(32, 50), QPointF(42, 40));
        p.drawLine(QPointF(32, 50), QPointF(22, 40));
    });
}

QIcon photosIcon()
{
    return paintIcon([](QPainter &p) {
        stroke(p, kPanel, 3.4);
        p.drawRoundedRect(QRectF(12, 14, 30, 22), 3, 3);
        p.drawRoundedRect(QRectF(12, 14, 30, 22), 3, 3);
        p.setPen(QPen(kInk, 4.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(22, 24, 30, 22), 3, 3);
        p.drawPoint(QPointF(29, 30));
        p.drawLine(QPointF(27, 42), QPointF(34, 34));
        p.drawLine(QPointF(34, 34), QPointF(44, 41));
    });
}

} // namespace

QIcon makeAppIcon(const QString &name)
{
    if (name == QLatin1String("pen"))
        return penIcon();
    if (name == QLatin1String("eraser"))
        return eraserIcon();
    if (name == QLatin1String("undo"))
        return undoIcon();
    if (name == QLatin1String("redo"))
        return redoIcon();
    if (name == QLatin1String("trash"))
        return trashIcon();
    if (name == QLatin1String("freeze"))
        return freezeIcon();
    if (name == QLatin1String("camera"))
        return cameraIcon();
    if (name == QLatin1String("fullscreen"))
        return fullscreenIcon();
    if (name == QLatin1String("settings"))
        return settingsIcon();
    if (name == QLatin1String("palette"))
        return paletteIcon();
    if (name == QLatin1String("menu"))
        return menuIcon();
    if (name == QLatin1String("minimize"))
        return minimizeIcon();
    if (name == QLatin1String("keystone"))
        return keystoneIcon();
    if (name == QLatin1String("move"))
        return moveIcon();
    if (name == QLatin1String("photos"))
        return photosIcon();
    return QIcon();
}
