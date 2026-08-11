#pragma once

#include <QImage>
#include <QPolygonF>
#include <QWidget>

#include "AnnotationScene.h"
#include "tools.h"

class QKeyEvent;
class QMouseEvent;
class QTabletEvent;
class QTouchEvent;
namespace cv {
class Mat;
}

// 视频显示 + 墨迹叠加画布 + 梯形校正
// 笔画数据保存在视频图像坐标系中，绘制时按等比缩放映射，窗口缩放不漂移
class CameraView : public QWidget {
    Q_OBJECT
public:
    explicit CameraView(QWidget *parent = nullptr);
    ~CameraView() override;

    void setFrame(const QImage &frame);

    void setTool(ToolType type);
    void setPenColor(const QColor &color);
    void setPenWidth(qreal width);
    void setEraserMode(EraserMode mode);
    void setEraserRadius(qreal radius);
    QColor penColor() const { return m_settings.penColor; }
    qreal penWidth() const { return m_settings.penWidth; }
    qreal eraserRadius() const { return m_settings.eraserRadius; }
    EraserMode eraserMode() const { return m_settings.eraserMode; }

    // 画面后处理：旋转 / 镜像 / 数字缩放 / 亮度
    void setRotation(int deg);            // 0/90/180/270
    void setMirrored(bool on);
    void setZoom(qreal factor);           // >=1.0，中心裁切放大
    void setBrightness(int value);        // -100..100
    int rotation() const { return m_rotation; }
    bool mirrored() const { return m_mirrored; }
    qreal zoom() const { return m_zoom; }
    int brightness() const { return m_brightness; }

    void clearAnnotations();
    QImage renderSnapshot() const; // 画面 + 墨迹合成图（图像坐标系）
    AnnotationScene &scene() { return m_scene; }

    // 梯形校正：开启后画面四角出现可拖拽锚点，拖动调整透视映射
    void setKeystoneMode(bool on);
    void resetKeystone();
    bool keystoneMode() const { return m_keystoneMode; }
    void refreshDisplayFrame();              // 原始帧 -> warp -> 后处理，重算当前显示帧

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void tabletEvent(QTabletEvent *event) override;
    bool event(QEvent *event) override;

private:
    // 统一的墨迹输入处理：鼠标 / 触控 / 数位板共用
    void startDrawing(const QPointF &imagePos, qreal pressure);
    void continueDrawing(const QPointF &imagePos, qreal pressure);
    void finishDrawing();
    void startErasing(const QPointF &imagePos);
    void continueErasing(const QPointF &imagePos);
    void finishErasing();
    void handleTouch(QTouchEvent *event);

    QRectF targetRect() const;                       // 视频在控件内的等比居中区域
    QPointF widgetToImage(const QPointF &widgetPos) const;
    QPointF imageToWidget(const QPointF &imagePos) const;

    QImage warpKeystone(const QImage &src);
    QImage postProcess(const QImage &src);   // 旋转/镜像/缩放/亮度
    bool isKeystoneIdentity() const;
    void updateKeystoneAnchors();
    int anchorAt(const QPointF &widgetPos) const;    // 命中锚点索引，-1 无
    bool setQuadPoint(int index, const QPointF &imagePos); // 约束后更新

    QImage m_frame;
    QImage m_rawFrame;              // 梯形校正前的原始帧（warp 预览用）
    AnnotationScene m_scene;
    ToolSettings m_settings;
    QPoint m_mousePos;
    bool m_mouseOver = false;
    int m_activeTouchId = -1;       // 正在跟踪的触点 id
    QPointF m_lastErasePos;         // 上一次擦除位置（图像坐标），用于连续擦除
    QPolygonF m_lassoPath;          // 圈擦进行中的路径（图像坐标）
    bool m_lassoActive = false;     // 圈擦绘制中
    int m_pinchIdA = -1;            // 双指捏合：两根触点 id
    int m_pinchIdB = -1;
    qreal m_pinchDist = 0.0;        // 两指最近距离（控件像素）
    qreal m_pinchZoomStart = 1.0;   // 捏合开始时的缩放值

    bool m_keystoneMode = false;    // 梯形校正模式（锚点可见可拖）
    QPolygonF m_keystoneQuad;       // 原始视频坐标系四角（TL,TR,BR,BL），默认全帧矩形
    QPolygonF m_keystoneAnchors;    // 校正后显示坐标系中的锚点位置（图像坐标）
    int m_dragAnchor = -1;          // 正在拖拽的锚点索引
    void *m_keystoneHinv = nullptr; // cv::Mat*：quad -> 全帧矩形的逆透视矩阵

    QPointF m_panOffset;            // 移动工具：画面偏移（图像坐标）
    QPointF m_panDragStart;         // 拖动起点（控件坐标）
    QPointF m_panStartOffset;       // 拖动起点处的偏移
    int m_rotation = 0;             // 0/90/180/270
    bool m_mirrored = false;
    qreal m_zoom = 1.0;
    int m_brightness = 0;
};
