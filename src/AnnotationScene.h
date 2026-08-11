#pragma once

#include <QObject>
#include <QVector>

#include "Stroke.h"
#include "tools.h"

// 批注场景：保存全部墨迹笔画，提供笔画创建、三种模式擦除与撤销/重做
class AnnotationScene : public QObject {
    Q_OBJECT
public:
    explicit AnnotationScene(QObject *parent = nullptr);

    void beginStroke(const QPointF &pos, qreal pressure, const QColor &color, qreal width);
    void extendStroke(const QPointF &pos, qreal pressure);
    void endStroke();

    // 点擦：在 pos 处以 radius（图像像素）擦除，命中笔画被截断或删除；
    // 命中判断计入笔画半宽，即按墨迹的可视面积擦除
    void eraseAt(const QPointF &pos, qreal radius);

    // 圈擦：闭合多边形圈内的墨迹整笔删除（圈内命中任意采样点即删除）
    void eraseInsidePolygon(const QPolygonF &poly);

    // 沿 from→to 线段连续采样擦除，保证快速拖动时不留空隙
    void eraseSegment(const QPointF &from, const QPointF &to, qreal radius);

    // 撤销/重做：beginAction 与 endAction 之间的一组修改视为一次可撤销操作
    void beginAction();
    void endAction();
    bool canUndo() const { return !m_undoStack.isEmpty(); }
    bool canRedo() const { return !m_redoStack.isEmpty(); }
    void undo();
    void redo();

    void clear();
    const QVector<Stroke> &strokes() const { return m_strokes; }

    // 将墨迹绘制到 background 之上，用于快照导出
    QImage renderToImage(const QImage &background) const;

signals:
    void changed();

private:
    QVector<Stroke> m_strokes;
    int m_activeIndex = -1;   // 正在绘制的笔画下标，-1 表示无

    // 快照为隐式共享的 QVector 拷贝，入栈开销 O(1)
    QVector<QVector<Stroke>> m_undoStack;
    QVector<QVector<Stroke>> m_redoStack;
    bool m_actionActive = false;
};
