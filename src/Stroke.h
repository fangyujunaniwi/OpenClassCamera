#pragma once

#include <QColor>
#include <QPainterPath>
#include <QPolygonF>
#include <QRectF>
#include <QVector>
#include <QtMath>

#include <cmath>

// 墨迹采样点：位置 + 压力（0..1，鼠标恒为 1.0）
struct InkPoint {
    QPointF pos;
    qreal pressure = 1.0;

    bool operator==(const InkPoint &other) const
    {
        return pos == other.pos && qFuzzyCompare(pressure, other.pressure);
    }
};

// 一条墨迹笔画，坐标基于视频图像坐标系（0..width, 0..height）
struct Stroke {
    QVector<InkPoint> points;      // 依次经过的点（含压力）
    QColor color = QColor(255, 0, 0);
    qreal baseWidth = 4.0;         // 基础笔宽（满压时的宽度），单位：图像像素

    bool operator==(const Stroke &other) const
    {
        return points == other.points && color == other.color && baseWidth == other.baseWidth;
    }
};

inline QPointF cubicPoint(const QPointF &a, const QPointF &b, const QPointF &c, const QPointF &d,
                          qreal t)
{
    const qreal u = 1.0 - t;
    return a * (u * u * u) + b * (3.0 * u * u * t) + c * (3.0 * u * t * t) + d * (t * t * t);
}

inline qreal pointDist2(const QPointF &a, const QPointF &b)
{
    const qreal dx = a.x() - b.x();
    const qreal dy = a.y() - b.y();
    return dx * dx + dy * dy;
}

// 压力 -> 该点实际半宽：低压时收窄，模拟真实笔锋
inline qreal inkHalfWidth(const Stroke &stroke, int seg, qreal t)
{
    const qreal p = stroke.points[seg].pressure
        + (stroke.points[seg + 1].pressure - stroke.points[seg].pressure) * t;
    return stroke.baseWidth * (0.35 + 0.65 * qBound(qreal(0.0), p, qreal(1.0))) * 0.5;
}

// 生成可变宽度墨迹丝带路径：
// 沿 Catmull-Rom 样条（张力 1/6，过全部点）等弧长采样，按压力插值宽度，
// 左右边界 + 圆弧端帽构成单一闭合轮廓（无子路径绕数相消，头尾不产生透明区）
inline QPainterPath inkRibbonPath(const Stroke &stroke)
{
    QPainterPath path;
    const int n = stroke.points.size();
    if (n < 2)
        return path;
    // 必须用 WindingFill：OddEvenFill 会让自相交笔画与端帽重叠处被挖空
    path.setFillRule(Qt::WindingFill);

    // 固定采样步长（与笔宽无关）：大笔宽下曲线仍保持平滑，不被量化成粗弦
    const qreal step = 3.0;
    QVector<QPointF> line;
    QVector<qreal> halfWidth;
    line.reserve(n * 4 + 16);

    auto addSample = [&](const QPointF &p, qreal hw) {
        if (line.isEmpty() || pointDist2(p, line.last()) > 0.01) {
            line << p;
            halfWidth << hw;
        }
    };

    addSample(stroke.points[0].pos, stroke.baseWidth * (0.35 + 0.65 * stroke.points[0].pressure) * 0.5);

    for (int i = 0; i + 1 < n; ++i) {
        const QPointF p0 = (i >= 1) ? stroke.points[i - 1].pos : stroke.points[0].pos;
        const QPointF p1 = stroke.points[i].pos;
        const QPointF p2 = stroke.points[i + 1].pos;
        const QPointF p3 = (i + 2 < n) ? stroke.points[i + 2].pos : stroke.points[n - 1].pos;
        const QPointF c1 = p1 + (p2 - p0) / 6.0;
        const QPointF c2 = p2 - (p3 - p1) / 6.0;

        // 按弦长自适应细分，保证等弧长采样不丢曲线细节
        const qreal chord = std::sqrt(pointDist2(p2, p1));
        const int sub = qBound(2, static_cast<int>(std::ceil(chord / step)) + 1, 512);

        qreal acc = 0.0;
        QPointF prev = p1;
        for (int k = 1; k <= sub; ++k) {
            const qreal t = qreal(k) / sub;
            const QPointF q = cubicPoint(p1, c1, c2, p2, t);
            acc += std::sqrt(pointDist2(q, prev));
            prev = q;
            if (acc >= step) {
                addSample(q, inkHalfWidth(stroke, i, t));
                acc = 0.0;
            }
        }
    }
    addSample(stroke.points[n - 1].pos, inkHalfWidth(stroke, n - 2, 1.0));

    const int m = line.size();
    if (m < 2)
        return path;

    // 左右边界（沿法线偏移半宽）。急弯（折角 > 30°）处用圆弧过渡
    // （round join），避免 miter 外扩造成笔迹尖刺；凸侧顶点替换为圆弧采样点
    QPolygonF left;
    QPolygonF right;
    left.reserve(m + 24);
    right.reserve(m + 24);
    QPointF prevNrm;

    auto appendArc = [](QPolygonF &poly, const QPointF &c, qreal r, qreal a0, qreal sweep) {
        const int n = 10;
        for (int j = 1; j <= n; ++j) {
            const qreal a = a0 + sweep * qreal(j) / qreal(n);
            poly << c + QPointF(std::cos(a), std::sin(a)) * r;
        }
    };

    for (int k = 0; k < m; ++k) {
        QPointF d;
        if (k == 0)
            d = line[1] - line[0];
        else if (k == m - 1)
            d = line[m - 1] - line[m - 2];
        else
            d = line[k + 1] - line[k - 1];
        const qreal dl = std::sqrt(pointDist2(d, QPointF()));
        if (dl < 1e-9)
            d = (k > 0) ? line[k] - line[k - 1] : line[k + 1] - line[k];
        QPointF nrm;
        const qreal dl2 = std::sqrt(pointDist2(d, QPointF()));
        if (dl2 > 1e-9) {
            nrm = QPointF(-d.y() / dl2, d.x() / dl2);
            prevNrm = nrm;
        } else if (!left.isEmpty()) {
            nrm = prevNrm;
        }

        const qreal hw = halfWidth[k];
        const bool corner = (k > 0 && k < m - 1);
        if (corner) {
            const QPointF u = line[k] - line[k - 1];
            const QPointF v = line[k + 1] - line[k];
            const qreal ul = std::sqrt(pointDist2(u, QPointF()));
            const qreal vl = std::sqrt(pointDist2(v, QPointF()));
            if (ul > 1e-9 && vl > 1e-9) {
                const qreal cosTh = qBound(qreal(-1.0),
                                           (u.x() * v.x() + u.y() * v.y()) / (ul * vl), qreal(1.0));
                const qreal cross = (u.x() * v.y() - u.y() * v.x()) / (ul * vl);
                const bool convexLeft = cross > 0; // 折角外凸侧在 +nrm（左）还是 -nrm（右）
                if (cosTh < 0.86) {                // 折角 > 30°，圆弧过渡
                    const QPointF uhat(u.x() / ul, u.y() / ul);
                    const QPointF vhat(v.x() / vl, v.y() / vl);
                    const QPointF A = line[k] - uhat * hw; // 圆上入点
                    const QPointF B = line[k] - vhat * hw; // 圆上出点
                    const qreal aA = std::atan2(A.y() - line[k].y(), A.x() - line[k].x());
                    const qreal aB = std::atan2(B.y() - line[k].y(), B.x() - line[k].x());
                    qreal dArc = aB - aA;
                    if (dArc > M_PI)
                        dArc -= 2.0 * M_PI;
                    else if (dArc < -M_PI)
                        dArc += 2.0 * M_PI;
                    // 外侧长弧（绕折角外凸侧，扫过 2π-θ）
                    const qreal sweep = (dArc >= 0) ? dArc - 2.0 * M_PI : dArc + 2.0 * M_PI;
                    appendArc(convexLeft ? left : right, line[k], hw, aA, sweep);
                    if (convexLeft)
                        right << line[k] - nrm * hw;
                    else
                        left << line[k] + nrm * hw;
                    continue;
                }
            }
        }
        left << line[k] + nrm * hw;
        right << line[k] - nrm * hw;
    }

    const int mp = left.size();
    if (mp < 2)
        return path;

    path.moveTo(right[0]);
    for (int k = 1; k < mp; ++k)
        path.lineTo(right[k]);

    // 末端半圆弧（从 right 下沿绕到 left 上沿，经过笔迹延伸方向 +d 的外侧）。
    // Qt 角度约定：θ -> 屏幕点 (cosθ, -sinθ)，正扫为屏幕逆时针，故取屏幕角度的负值、负扫 180°
    {
        const QPointF &c = line[mp - 1];
        const qreal hw = halfWidth[mp - 1];
        const qreal ang = -qRadiansToDegrees(qAtan2(right[mp - 1].y() - c.y(), right[mp - 1].x() - c.x()));
        path.arcTo(QRectF(c.x() - hw, c.y() - hw, hw * 2, hw * 2), ang, -180.0);
    }

    for (int k = mp - 2; k >= 0; --k)
        path.lineTo(left[k]);

    // 起始半圆弧（从 left 上沿绕到 right 下沿，经过笔迹起始方向 -d 的外侧）
    {
        const QPointF &c = line[0];
        const qreal hw = halfWidth[0];
        const qreal ang = -qRadiansToDegrees(qAtan2(left[0].y() - c.y(), left[0].x() - c.x()));
        path.arcTo(QRectF(c.x() - hw, c.y() - hw, hw * 2, hw * 2), ang, -180.0);
    }
    path.closeSubpath();
    return path;
}
