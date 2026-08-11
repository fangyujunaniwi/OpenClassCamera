#include "AnnotationScene.h"

#include <QPainter>
#include <QPainterPath>
#include <QtGlobal>

#include <cmath>
#include <limits>

namespace {

constexpr int MaxUndoDepth = 100;

// 点 p 到线段 ab 的最近点，t 为在线段上的参数（0..1）
QPointF closestOnSegment(const QPointF &p, const QPointF &a, const QPointF &b, qreal *tOut = nullptr)
{
    const QPointF d = b - a;
    const qreal len2 = QPointF::dotProduct(d, d);
    qreal t = 0.0;
    if (len2 > 1e-9)
        t = qBound(qreal(0.0), QPointF::dotProduct(p - a, d) / len2, qreal(1.0));
    if (tOut)
        *tOut = t;
    return a + t * d;
}

// 橡皮擦对某笔画的有效半径（考虑墨迹半宽）
inline qreal effectiveRadius(const Stroke &st, qreal radius)
{
    return radius + st.baseWidth / 2.0;
}

// 线段 ab 与圆 (center, radius) 的交点；hit1 靠近 a 侧
bool segmentCircleIntersect(const QPointF &a, const QPointF &b, const QPointF &center, qreal radius,
                            QPointF *hit1, QPointF *hit2)
{
    const QPointF d = b - a;
    const qreal A = QPointF::dotProduct(d, d);
    if (A <= 1e-12)
        return false;
    const QPointF f = a - center;
    const qreal B = 2.0 * QPointF::dotProduct(f, d);
    const qreal C = QPointF::dotProduct(f, f) - radius * radius;
    const qreal disc = B * B - 4.0 * A * C;
    if (disc < 0.0)
        return false;
    const qreal sq = std::sqrt(disc);
    const qreal t1 = (-B - sq) / (2.0 * A);
    const qreal t2 = (-B + sq) / (2.0 * A);
    if (t2 < 0.0 || t1 > 1.0)
        return false;
    if (hit1)
        *hit1 = a + d * qBound(qreal(0.0), t1, qreal(1.0));
    if (hit2)
        *hit2 = a + d * qBound(qreal(0.0), t2, qreal(1.0));
    return true;
}

// 区域裁剪：用圆把多段线裁剪为圆外片段，圈内部分全部剔除。
// 一次性处理一条笔画，被切开的每段独立返回。
QVector<QPolygonF> clipPolylineToCircle(const QPolygonF &poly, const QPointF &center, qreal radius)
{
    QVector<QPolygonF> result;
    const qreal r2 = radius * radius;
    auto inside = [&](const QPointF &p) { return pointDist2(p, center) <= r2; };

    QPolygonF cur;
    auto flush = [&]() {
        if (cur.size() >= 2) {
            // 丢弃过短碎片
            qreal len = 0.0;
            for (int i = 0; i + 1 < cur.size(); ++i)
                len += std::sqrt(pointDist2(cur[i], cur[i + 1]));
            if (len >= 1.0)
                result << cur;
        }
        cur.clear();
    };

    for (int i = 0; i + 1 < poly.size(); ++i) {
        const QPointF a = poly[i];
        const QPointF b = poly[i + 1];
        const bool aIn = inside(a);
        const bool bIn = inside(b);

        if (!aIn && !bIn) {
            QPointF h1, h2;
            if (segmentCircleIntersect(a, b, center, radius, &h1, &h2)) {
                // 两端在外但线段穿过圆：剔除圆内段，两侧各留片段
                if (cur.isEmpty())
                    cur << a;
                cur << h1;
                flush();
                cur << h2 << b;
            } else {
                // 完全在圆外
                if (cur.isEmpty())
                    cur << a;
                cur << b;
            }
        } else if (!aIn && bIn) {
            // a 外 b 内：保留 a 到交点
            QPointF h1;
            if (segmentCircleIntersect(a, b, center, radius, &h1, nullptr)) {
                cur << h1;
                flush();
            }
        } else if (aIn && !bIn) {
            // a 内 b 外：从"出口"交点开始新片段（t1 被钳到 a 上无意义，须用 t2）
            flush();
            QPointF h2;
            if (segmentCircleIntersect(a, b, center, radius, nullptr, &h2))
                cur << h2;
            cur << b;
        } else {
            // 两端都在圈内，整段丢弃
            flush();
        }
    }
    flush();
    return result;
}

// 点 p 在折线上的最近位置处，按线段参数插值压力
qreal pressureAt(const QPointF &p, const QVector<InkPoint> &orig)
{
    qreal bestD2 = std::numeric_limits<qreal>::max();
    qreal pressure = 1.0;
    for (int i = 0; i + 1 < orig.size(); ++i) {
        qreal t = 0.0;
        const QPointF h = closestOnSegment(p, orig[i].pos, orig[i + 1].pos, &t);
        const qreal d2 = pointDist2(h, p);
        if (d2 < bestD2) {
            bestD2 = d2;
            pressure = orig[i].pressure + (orig[i + 1].pressure - orig[i].pressure) * t;
        }
    }
    return pressure;
}

} // namespace

AnnotationScene::AnnotationScene(QObject *parent)
    : QObject(parent)
{
}

void AnnotationScene::beginAction()
{
    if (m_actionActive)
        return;
    m_actionActive = true;
    m_undoStack.append(m_strokes);
    if (m_undoStack.size() > MaxUndoDepth)
        m_undoStack.removeFirst();
    m_redoStack.clear();
}

void AnnotationScene::endAction()
{
    if (!m_actionActive)
        return;
    m_actionActive = false;
    // 没有实际变化（如原地点击）则不占用撤销槽位
    if (!m_undoStack.isEmpty() && m_undoStack.last() == m_strokes)
        m_undoStack.removeLast();
}

void AnnotationScene::undo()
{
    if (m_undoStack.isEmpty())
        return;
    m_redoStack.append(m_strokes);
    m_strokes = m_undoStack.last();
    m_undoStack.removeLast();
    m_activeIndex = -1;
    emit changed();
}

void AnnotationScene::redo()
{
    if (m_redoStack.isEmpty())
        return;
    m_undoStack.append(m_strokes);
    m_strokes = m_redoStack.last();
    m_redoStack.removeLast();
    m_activeIndex = -1;
    emit changed();
}

void AnnotationScene::beginStroke(const QPointF &pos, qreal pressure, const QColor &color, qreal width)
{
    Stroke s;
    s.color = color;
    s.baseWidth = width;
    s.points << InkPoint{pos, qBound(qreal(0.0), pressure, qreal(1.0))};
    m_strokes.append(s);
    m_activeIndex = m_strokes.size() - 1;
    emit changed();
}

void AnnotationScene::extendStroke(const QPointF &pos, qreal pressure)
{
    if (m_activeIndex < 0 || m_activeIndex >= m_strokes.size())
        return;
    Stroke &s = m_strokes[m_activeIndex];
    if (!s.points.isEmpty()) {
        const QPointF last = s.points.last().pos;
        // 过近的点直接忽略，减少冗余数据，平滑渲染不受影响
        if (pointDist2(last, pos) < 2.25) // 1.5px 阈值
            return;
    }
    s.points << InkPoint{pos, qBound(qreal(0.0), pressure, qreal(1.0))};
    emit changed();
}

void AnnotationScene::endStroke()
{
    if (m_activeIndex >= 0 && m_activeIndex < m_strokes.size()) {
        const Stroke &s = m_strokes[m_activeIndex];
        if (s.points.size() < 2)
            m_strokes.removeAt(m_activeIndex);
    }
    m_activeIndex = -1;
    emit changed();
}

void AnnotationScene::eraseAt(const QPointF &pos, qreal radius)
{
    // 区域擦除：一次调用把圈内内容从所有笔画中剔除
    for (int s = m_strokes.size() - 1; s >= 0; --s) {
        Stroke &st = m_strokes[s];
        if (st.points.size() < 2)
            continue;

        QPolygonF poly;
        poly.reserve(st.points.size());
        for (const InkPoint &p : st.points)
            poly << p.pos;

        const QVector<QPolygonF> fragments =
            clipPolylineToCircle(poly, pos, effectiveRadius(st, radius));

        // 未受影响（唯一片段与原折线一致）
        if (fragments.size() == 1 && fragments[0].size() == st.points.size()
            && fragments[0] == poly)
            continue;

        // 原笔画被圈内部分断开：删除并重建圈外片段
        const QColor color = st.color;
        const qreal width = st.baseWidth;
        const QVector<InkPoint> original = st.points;
        m_strokes.removeAt(s);

        for (int f = fragments.size() - 1; f >= 0; --f) {
            Stroke ns;
            ns.color = color;
            ns.baseWidth = width;
            ns.points.reserve(fragments[f].size());
            for (const QPointF &p : fragments[f])
                ns.points << InkPoint{p, pressureAt(p, original)};
            m_strokes.insert(s, ns);
        }
    }

    emit changed();
}

void AnnotationScene::eraseInsidePolygon(const QPolygonF &poly)
{
    if (poly.size() < 3)
        return;
    QPainterPath region;
    region.addPolygon(poly);
    region.closeSubpath();
    for (int s = m_strokes.size() - 1; s >= 0; --s) {
        const Stroke &st = m_strokes[s];
        if (st.points.size() < 2)
            continue;
        for (const InkPoint &p : st.points) {
            if (region.contains(p.pos)) {
                m_strokes.removeAt(s);
                break;
            }
        }
    }
    emit changed();
}

void AnnotationScene::eraseSegment(const QPointF &from, const QPointF &to, qreal radius)
{
    const qreal len = std::hypot(to.x() - from.x(), to.y() - from.y());
    const qreal step = qMax(qreal(radius) * 0.5, qreal(2.0));
    const int n = qMax(1, static_cast<int>(len / step) + 1);

    for (int i = 1; i <= n; ++i) {
        const qreal t = qreal(i) / qreal(n);
        eraseAt(from + (to - from) * t, radius);
    }
}

void AnnotationScene::clear()
{
    beginAction();
    m_activeIndex = -1;
    m_strokes.clear();
    endAction();
    emit changed();
}

QImage AnnotationScene::renderToImage(const QImage &background) const
{
    QImage out = background.isNull()
        ? QImage(1920, 1080, QImage::Format_ARGB32_Premultiplied)
        : background.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (background.isNull())
        out.fill(Qt::white);

    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    for (const Stroke &s : m_strokes) {
        if (s.points.size() < 2)
            continue;
        p.setBrush(s.color);
        p.drawPath(inkRibbonPath(s));
    }
    p.end();
    return out;
}
