#include "CameraView.h"

#include <QFont>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTabletEvent>
#include <QTouchEvent>

#include <opencv2/calib3d.hpp>
#include <opencv2/imgproc.hpp>

namespace {
QImage qimageToBgr(const QImage &src, cv::Mat &out)
{
    const QImage img = src.convertToFormat(QImage::Format_RGB888);
    cv::Mat rgb(img.height(), img.width(), CV_8UC3,
                const_cast<uchar *>(img.bits()), img.bytesPerLine());
    cv::cvtColor(rgb, out, cv::COLOR_RGB2BGR);
    return img; // 保持数据存活，cv::Mat 是浅拷贝
}

QImage bgrToQImage(const cv::Mat &bgr)
{
    cv::Mat rgb;
    cv::cvtColor(bgr, rgb, cv::COLOR_BGR2RGB);
    return QImage(rgb.data, rgb.cols, rgb.rows, rgb.step,
                  QImage::Format_RGB888)
        .copy();
}

// 梯形校正锚点索引：TL,TR,BR,BL
constexpr int kAnchorTL = 0, kAnchorTR = 1, kAnchorBR = 2, kAnchorBL = 3;
} // namespace

CameraView::CameraView(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAttribute(Qt::WA_AcceptTouchEvents, true);
    setMinimumSize(320, 240);
    setFocusPolicy(Qt::ClickFocus);
}

CameraView::~CameraView()
{
    delete static_cast<cv::Mat *>(m_keystoneHinv);
}

void CameraView::setFrame(const QImage &frame)
{
    m_rawFrame = frame;
    refreshDisplayFrame();
}

// ---------- 画面后处理 ----------

void CameraView::setRotation(int deg)
{
    m_rotation = ((deg % 360) + 360) % 360;
    m_rotation -= m_rotation % 90; // 只允许 0/90/180/270
    refreshDisplayFrame();
}

void CameraView::setMirrored(bool on)
{
    m_mirrored = on;
    refreshDisplayFrame();
}

void CameraView::setZoom(qreal factor)
{
    m_zoom = qBound(1.0, factor, 8.0);
    update(); // 纯显示缩放，只影响绘制与坐标映射，无需重算图像
}

void CameraView::setBrightness(int value)
{
    m_brightness = qBound(-100, value, 100);
    refreshDisplayFrame();
}

QImage CameraView::postProcess(const QImage &src)
{
    if (src.isNull())
        return src;
    QImage img = src;
    if (m_rotation != 0) {
        QTransform t;
        t.rotate(m_rotation);
        img = img.transformed(t, Qt::SmoothTransformation);
    }
    if (m_mirrored)
        img = img.mirrored(true, false);
    if (m_brightness != 0) {
        cv::Mat bgr;
        const QImage keepAlive = qimageToBgr(img, bgr);
        bgr.convertTo(bgr, -1, 1.0, m_brightness * 2.55);
        img = bgrToQImage(bgr);
    }
    return img;
}

void CameraView::refreshDisplayFrame()
{
    if (m_rawFrame.isNull())
        return;
    QImage img = isKeystoneIdentity() ? m_rawFrame : warpKeystone(m_rawFrame);
    m_frame = postProcess(img);
    if (m_keystoneMode)
        updateKeystoneAnchors();
    update();
}

// ---------- 梯形校正 ----------

QImage CameraView::warpKeystone(const QImage &src)
{
    if (src.isNull() || src.width() < 2 || src.height() < 2)
        return src;

    cv::Mat bgr;
    const QImage keepAlive = qimageToBgr(src, bgr);

    const std::vector<cv::Point2f> srcPts{
        cv::Point2f(m_keystoneQuad[0].x(), m_keystoneQuad[0].y()),
        cv::Point2f(m_keystoneQuad[1].x(), m_keystoneQuad[1].y()),
        cv::Point2f(m_keystoneQuad[2].x(), m_keystoneQuad[2].y()),
        cv::Point2f(m_keystoneQuad[3].x(), m_keystoneQuad[3].y()),
    };
    const std::vector<cv::Point2f> dstPts{
        cv::Point2f(0, 0), cv::Point2f(src.width(), 0),
        cv::Point2f(src.width(), src.height()), cv::Point2f(0, src.height()),
    };

    cv::Mat H;
    try {
        H = cv::getPerspectiveTransform(srcPts, dstPts);
    } catch (const cv::Exception &) {
        return src; // 退化四边形（共线/重合），保持原图
    }
    if (m_keystoneHinv == nullptr)
        m_keystoneHinv = new cv::Mat();
    cv::invert(H, *static_cast<cv::Mat *>(m_keystoneHinv));

    cv::Mat warped;
    cv::warpPerspective(bgr, warped, H, bgr.size(), cv::INTER_LINEAR,
                        cv::BORDER_CONSTANT, cv::Scalar(0, 0, 0));
    return bgrToQImage(warped);
}

void CameraView::updateKeystoneAnchors()
{
    const int w = m_frame.width(), h = m_frame.height();
    m_keystoneAnchors = m_keystoneQuad;
    if (w == 0 || h == 0)
        return;
    if (m_keystoneHinv == nullptr) {
        // 当前为恒等变换，锚点即四角
        m_keystoneAnchors = QPolygonF{ QPointF(0, 0), QPointF(w, 0),
                                       QPointF(w, h), QPointF(0, h) };
        return;
    }
    const cv::Mat &Hinv = *static_cast<cv::Mat *>(m_keystoneHinv);
    for (int i = 0; i < 4; ++i) {
        const double x = m_keystoneQuad[i].x(), y = m_keystoneQuad[i].y();
        const double *m = Hinv.ptr<double>();
        const double px = m[0] * x + m[1] * y + m[2];
        const double py = m[3] * x + m[4] * y + m[5];
        const double pz = m[6] * x + m[7] * y + m[8];
        if (std::abs(pz) < 1e-9) {
            m_keystoneAnchors[i] = m_keystoneQuad[i];
            continue;
        }
        m_keystoneAnchors[i] = QPointF(px / pz, py / pz);
    }
}

int CameraView::anchorAt(const QPointF &widgetPos) const
{
    if (!m_keystoneMode || m_frame.isNull())
        return -1;
    const QRectF t = targetRect();
    if (!t.contains(widgetPos))
        return -1;
    const qreal scale = qMin(t.width() / m_frame.width(), t.height() / m_frame.height());
    const qreal hit = qMax(18.0 * scale, 12.0); // 触摸友好命中半径
    for (int i = 0; i < 4; ++i) {
        const QPointF p = imageToWidget(m_keystoneAnchors[i]);
        if (QLineF(p, widgetPos).length() <= hit)
            return i;
    }
    return -1;
}

bool CameraView::setQuadPoint(int index, const QPointF &imagePos)
{
    if (m_keystoneQuad.size() != 4) {
        const int w = m_frame.width(), h = m_frame.height();
        if (w == 0 || h == 0)
            return false;
        m_keystoneQuad = QPolygonF{ QPointF(0, 0), QPointF(w, 0),
                                    QPointF(w, h), QPointF(0, h) };
    }
    const int w = m_frame.width(), h = m_frame.height();
    // 限位：允许拉出画面一圈，防止完全变形
    QPointF p = imagePos;
    p.setX(qBound(-0.4 * w, p.x(), 1.4 * w));
    p.setY(qBound(-0.4 * h, p.y(), 1.4 * h));

    QPolygonF quad = m_keystoneQuad;
    quad[index] = p;

    // 凸性检查：四个角点按序应保持同一绕向
    bool convex = true;
    qreal sign = 0;
    for (int i = 0; i < 4; ++i) {
        const QPointF a = quad[i];
        const QPointF b = quad[(i + 1) % 4];
        const QPointF c = quad[(i + 2) % 4];
        const qreal cross = (b.x() - a.x()) * (c.y() - b.y())
                          - (b.y() - a.y()) * (c.x() - b.x());
        if (sign == 0)
            sign = cross;
        else if (cross * sign < 0)
            convex = false;
    }
    if (!convex || sign == 0)
        return false; // 拒绝会导致透视退化的位置

    m_keystoneQuad = quad;
    return true;
}

void CameraView::setKeystoneMode(bool on)
{
    m_keystoneMode = on;
    if (on && m_keystoneQuad.size() != 4) {
        const int w = m_frame.width(), h = m_frame.height();
        if (w == 0 || h == 0) {
            m_keystoneQuad = QPolygonF(); // 等第一帧到达后初始化
        } else {
            m_keystoneQuad = QPolygonF{ QPointF(0, 0), QPointF(w, 0),
                                        QPointF(w, h), QPointF(0, h) };
        }
    }
    if (on)
        updateKeystoneAnchors();
    m_dragAnchor = -1;
    update();
}

void CameraView::resetKeystone()
{
    const int w = m_frame.width(), h = m_frame.height();
    if (w == 0 || h == 0) {
        m_keystoneQuad = QPolygonF();
        return;
    }
    m_keystoneQuad = QPolygonF{ QPointF(0, 0), QPointF(w, 0),
                                QPointF(w, h), QPointF(0, h) };
    m_dragAnchor = -1;
    refreshDisplayFrame(); // 立即恢复原始画面，无需等下一帧
    update();
}

bool CameraView::isKeystoneIdentity() const
{
    const int w = m_frame.width(), h = m_frame.height();
    if (m_keystoneQuad.size() != 4 || w == 0 || h == 0)
        return true;
    const QPolygonF rectQuad{ QPointF(0, 0), QPointF(w, 0),
                              QPointF(w, h), QPointF(0, h) };
    for (int i = 0; i < 4; ++i) {
        if (QLineF(m_keystoneQuad[i], rectQuad[i]).length() > 0.5)
            return false;
    }
    return true;
}

void CameraView::setTool(ToolType type)
{
    m_settings.type = type;
    update();
}

void CameraView::setPenColor(const QColor &color)
{
    m_settings.penColor = color;
}

void CameraView::setPenWidth(qreal width)
{
    m_settings.penWidth = width;
}

void CameraView::setEraserMode(EraserMode mode)
{
    m_settings.eraserMode = mode;
    update();
}

void CameraView::setEraserRadius(qreal radius)
{
    m_settings.eraserRadius = radius;
    update();
}

void CameraView::clearAnnotations()
{
    m_scene.clear();
    update();
}

QImage CameraView::renderSnapshot() const
{
    if (m_frame.isNull())
        return QImage();
    return m_scene.renderToImage(m_frame);
}

QRectF CameraView::targetRect() const
{
    if (m_frame.isNull())
        return rect();
    const QSizeF widgetSize = size();
    qreal s = qMin(widgetSize.width() / m_frame.width(),
                   widgetSize.height() / m_frame.height());
    s *= m_zoom; // 显示缩放：画面在屏幕上放大，超出部分裁掉
    const QSizeF scaled(m_frame.width() * s, m_frame.height() * s);
    const QPointF topLeft((widgetSize.width() - scaled.width()) / 2.0,
                          (widgetSize.height() - scaled.height()) / 2.0);
    QRectF t(topLeft, scaled);
    if (!m_panOffset.isNull())
        t.translate(m_panOffset.x() * s, m_panOffset.y() * s); // 移动工具偏移
    return t;
}

QPointF CameraView::widgetToImage(const QPointF &widgetPos) const
{
    const QRectF t = targetRect();
    if (t.isEmpty() || m_frame.isNull())
        return widgetPos;
    return QPointF((widgetPos.x() - t.left()) * m_frame.width() / t.width(),
                   (widgetPos.y() - t.top()) * m_frame.height() / t.height());
}

QPointF CameraView::imageToWidget(const QPointF &imagePos) const
{
    const QRectF t = targetRect();
    if (t.isEmpty() || m_frame.isNull())
        return imagePos;
    return QPointF(imagePos.x() * t.width() / m_frame.width() + t.left(),
                   imagePos.y() * t.height() / m_frame.height() + t.top());
}

void CameraView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(14, 15, 17));

    if (m_frame.isNull()) {
        p.setPen(QColor(130, 130, 140));
        QFont f = p.font();
        f.setPointSize(14);
        p.setFont(f);
        p.drawText(rect(), Qt::AlignCenter, tr("无视频信号"));
        return;
    }

    const QRectF target = targetRect();
    p.drawImage(target, m_frame);

    // 在视频坐标系中绘制墨迹丝带，整体随视频等比缩放
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(target.topLeft());
    p.scale(target.width() / m_frame.width(), target.height() / m_frame.height());
    p.setPen(Qt::NoPen);
    for (const Stroke &s : m_scene.strokes()) {
        if (s.points.size() < 2)
            continue;
        p.setBrush(s.color);
        p.drawPath(inkRibbonPath(s));
    }
    p.restore();

    // 橡皮擦指示：点擦显示圆形光标，圈擦显示已绘制的圈
    if (m_settings.type == ToolType::Eraser && m_mouseOver && target.contains(m_mousePos)) {
        const qreal scale = target.width() / m_frame.width();
        const QPointF ip = widgetToImage(m_mousePos);
        const QPointF wp(ip.x() * scale + target.left(), ip.y() * scale + target.top());
        p.setPen(QPen(QColor(255, 255, 255, 220), 1.5, Qt::DashLine));
        p.setBrush(QColor(255, 255, 255, 40));
        if (m_settings.eraserMode == EraserMode::Lasso && m_lassoActive && m_lassoPath.size() >= 2) {
            QPolygonF wlasso;
            for (const QPointF &pt : m_lassoPath)
                wlasso << QPointF(pt.x() * scale + target.left(),
                                  pt.y() * scale + target.top());
            p.drawPolygon(wlasso);
        } else {
            p.drawEllipse(wp, m_settings.eraserRadius * scale, m_settings.eraserRadius * scale);
        }
    }

    // 梯形校正锚点
    if (m_keystoneMode && m_frame.width() > 0) {
        p.setRenderHint(QPainter::Antialiasing);
        const qreal r = qMax(7.0, qMin(target.width(), target.height()) * 0.012);
        QPolygonF pts;
        for (int i = 0; i < 4; ++i)
            pts << imageToWidget(m_keystoneAnchors[i]);

        p.setPen(QPen(QColor(255, 255, 255, 90), 2, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(pts);

        for (int i = 0; i < 4; ++i) {
            p.setPen(QPen(QColor(255, 255, 255, 220), 2));
            p.setBrush(i == m_dragAnchor ? QColor(255, 220, 80)
                                         : QColor(45, 140, 255, 230));
            p.drawEllipse(pts[i], r, r);
        }
    }
}

// ---------- 统一的墨迹输入 ----------

void CameraView::startDrawing(const QPointF &imagePos, qreal pressure)
{
    m_scene.beginAction(); // 一次按压拖动 = 一次可撤销操作
    m_scene.beginStroke(imagePos, pressure, m_settings.penColor, m_settings.penWidth);
    update();
}

void CameraView::continueDrawing(const QPointF &imagePos, qreal pressure)
{
    m_scene.extendStroke(imagePos, pressure);
    update();
}

void CameraView::finishDrawing()
{
    m_scene.endStroke();
    m_scene.endAction();
    update();
}

void CameraView::startErasing(const QPointF &imagePos)
{
    m_scene.beginAction();
    m_lastErasePos = imagePos;
    if (m_settings.eraserMode == EraserMode::Lasso) {
        m_lassoPath.clear();
        m_lassoPath << imagePos;
        m_lassoActive = true;
    } else {
        m_scene.eraseAt(imagePos, m_settings.eraserRadius);
    }
    update();
}

void CameraView::continueErasing(const QPointF &imagePos)
{
    if (m_settings.eraserMode == EraserMode::Lasso) {
        if (m_lassoActive)
            m_lassoPath << imagePos;
    } else {
        m_scene.eraseSegment(m_lastErasePos, imagePos, m_settings.eraserRadius);
    }
    m_lastErasePos = imagePos;
    update();
}

void CameraView::finishErasing()
{
    if (m_settings.eraserMode == EraserMode::Lasso) {
        if (m_lassoActive && m_lassoPath.size() >= 3)
            m_scene.eraseInsidePolygon(m_lassoPath);
        m_lassoPath.clear();
        m_lassoActive = false;
    }
    m_scene.endAction();
    update();
}

// ---------- 鼠标 ----------

void CameraView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (m_keystoneMode) {
        m_dragAnchor = anchorAt(event->pos());
        if (m_dragAnchor >= 0) {
            update();
            return; // 拖锚点时不再批注
        }
    }
    if (m_settings.type == ToolType::Move) {
        m_panDragStart = event->pos();
        m_panStartOffset = m_panOffset;
        update();
        return;
    }
    m_mousePos = event->pos();
    m_mouseOver = true;

    const QPointF ip = widgetToImage(event->pos());
    if (m_settings.type == ToolType::Pen)
        startDrawing(ip, 1.0);
    else if (m_settings.type == ToolType::Eraser)
        startErasing(ip);
}

void CameraView::mouseMoveEvent(QMouseEvent *event)
{
    if (m_keystoneMode && m_dragAnchor >= 0) {
        if (setQuadPoint(m_dragAnchor, widgetToImage(event->pos()))) {
            updateKeystoneAnchors();
            if (!isKeystoneIdentity() && !m_rawFrame.isNull()) {
                // 立即用原始帧预览变换结果，避免对已变换帧累积变换
                m_frame = postProcess(warpKeystone(m_rawFrame));
            }
        }
        update();
        return;
    }
    if (m_settings.type == ToolType::Move && (event->buttons() & Qt::LeftButton)) {
        const qreal s = m_frame.isNull() ? 1.0 : targetRect().width() / m_frame.width();
        m_panOffset = m_panStartOffset
                    + QPointF((event->pos().x() - m_panDragStart.x()) / s,
                              (event->pos().y() - m_panDragStart.y()) / s);
        update();
        return;
    }
    m_mousePos = event->pos();
    m_mouseOver = rect().contains(event->pos());

    if (event->buttons() & Qt::LeftButton) {
        const QPointF ip = widgetToImage(event->pos());
        if (m_settings.type == ToolType::Pen)
            continueDrawing(ip, 1.0);
        else if (m_settings.type == ToolType::Eraser)
            continueErasing(ip);
    }
    update();
}

void CameraView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (m_keystoneMode && m_dragAnchor >= 0) {
        m_dragAnchor = -1;
        update();
        return;
    }
    if (m_settings.type == ToolType::Pen)
        finishDrawing();
    else if (m_settings.type == ToolType::Eraser)
        finishErasing();
}

void CameraView::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && m_keystoneMode) {
        setKeystoneMode(false);
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

// ---------- 数位板/手写笔（压感） ----------

void CameraView::tabletEvent(QTabletEvent *event)
{
    const QPointF ip = widgetToImage(event->pos());
    const qreal pressure = event->pressure();
    switch (event->type()) {
    case QEvent::TabletPress:
        if (m_keystoneMode) {
            m_dragAnchor = anchorAt(event->pos());
            if (m_dragAnchor >= 0) {
                update();
                event->accept();
                return;
            }
        }
        if (m_settings.type == ToolType::Move) {
            m_panDragStart = event->pos();
            m_panStartOffset = m_panOffset;
            update();
            event->accept();
            return;
        }
        m_mousePos = event->pos();
        m_mouseOver = true;
        if (m_settings.type == ToolType::Pen)
            startDrawing(ip, pressure);
        else if (m_settings.type == ToolType::Eraser)
            startErasing(ip);
        break;
    case QEvent::TabletMove:
        if (m_keystoneMode && m_dragAnchor >= 0) {
            if (setQuadPoint(m_dragAnchor, widgetToImage(event->pos()))) {
                updateKeystoneAnchors();
                if (!isKeystoneIdentity() && !m_rawFrame.isNull())
                    m_frame = postProcess(warpKeystone(m_rawFrame));
            }
            update();
            event->accept();
            return;
        }
        if (m_settings.type == ToolType::Move && (event->buttons() & Qt::LeftButton)) {
            const qreal s = m_frame.isNull()
                ? 1.0
                : targetRect().width() / m_frame.width();
            m_panOffset = m_panStartOffset
                        + QPointF((event->pos().x() - m_panDragStart.x()) / s,
                                  (event->pos().y() - m_panDragStart.y()) / s);
            update();
            event->accept();
            return;
        }
        m_mousePos = event->pos();
        if (event->buttons() & Qt::LeftButton) {
            if (m_settings.type == ToolType::Pen)
                continueDrawing(ip, pressure);
            else if (m_settings.type == ToolType::Eraser)
                continueErasing(ip);
        }
        break;
    case QEvent::TabletRelease:
        if (m_keystoneMode && m_dragAnchor >= 0) {
            m_dragAnchor = -1;
            update();
            event->accept();
            return;
        }
        if (m_settings.type == ToolType::Pen)
            finishDrawing();
        else if (m_settings.type == ToolType::Eraser)
            finishErasing();
        break;
    default:
        break;
    }
    event->accept();
}

// ---------- 触控 ----------

// 直接处理触控事件，避免依赖 Windows 合成鼠标事件（高 DPI 下可能产生偏移）
bool CameraView::event(QEvent *event)
{
    if (event->type() == QEvent::TouchBegin || event->type() == QEvent::TouchUpdate
        || event->type() == QEvent::TouchEnd || event->type() == QEvent::TouchCancel) {
        handleTouch(static_cast<QTouchEvent *>(event));
        return true;
    }
    return QWidget::event(event);
}

void CameraView::handleTouch(QTouchEvent *event)
{
    const auto &points = event->points();

    auto pinchPoints = [&](QPointF &pa, QPointF &pb) {
        bool ka = false, kb = false;
        for (const QTouchEvent::TouchPoint &q : points) {
            if (q.id() == m_pinchIdA) {
                pa = q.position();
                ka = true;
            } else if (q.id() == m_pinchIdB) {
                pb = q.position();
                kb = true;
            }
        }
        return ka && kb;
    };

    for (const QTouchEvent::TouchPoint &pt : points) {
        const QPointF ip = widgetToImage(pt.position());
        const qreal pressure = pt.pressure(); // 部分屏只上报 0/1
        switch (pt.state()) {
        case Qt::TouchPointPressed:
            if (m_pinchIdA < 0) {
                m_pinchIdA = pt.id();
                // 单指操作照常开始（第二指按下时会被终止）
                if (m_keystoneMode) {
                    m_dragAnchor = anchorAt(pt.position());
                    if (m_dragAnchor >= 0) {
                        m_activeTouchId = pt.id();
                        update();
                        break;
                    }
                }
                if (m_settings.type == ToolType::Move) {
                    m_activeTouchId = pt.id();
                    m_panDragStart = pt.position();
                    m_panStartOffset = m_panOffset;
                    update();
                    break;
                }
                m_activeTouchId = pt.id();
                m_mousePos = pt.position().toPoint();
                m_mouseOver = true;
                if (m_settings.type == ToolType::Pen)
                    startDrawing(ip, pressure);
                else if (m_settings.type == ToolType::Eraser)
                    startErasing(ip);
                break;
            }
            if (m_pinchIdB < 0) {
                // 第二指按下：进入双指捏合，终止当前单指操作避免误画
                m_pinchIdB = pt.id();
                QPointF pa, pb;
                if (pinchPoints(pa, pb)) {
                    m_pinchDist = std::hypot(pb.x() - pa.x(), pb.y() - pa.y());
                    if (m_pinchDist < 1.0)
                        m_pinchDist = 1.0;
                    m_pinchZoomStart = m_zoom;
                }
                if (m_activeTouchId >= 0) {
                    if (m_keystoneMode && m_dragAnchor >= 0) {
                        m_dragAnchor = -1;
                    } else if (m_settings.type == ToolType::Pen) {
                        finishDrawing();
                    } else if (m_settings.type == ToolType::Eraser) {
                        finishErasing();
                    }
                    m_activeTouchId = -1;
                }
                m_mouseOver = false;
                update();
            }
            break;
        case Qt::TouchPointMoved:
            if (m_pinchIdA >= 0 && m_pinchIdB >= 0) {
                // 双指捏合：按相对距离变化缩放
                QPointF pa, pb;
                if (pinchPoints(pa, pb)) {
                    const qreal dist = std::hypot(pb.x() - pa.x(), pb.y() - pa.y());
                    if (dist > 1.0 && m_pinchDist > 1.0) {
                        setZoom(m_pinchZoomStart * dist / m_pinchDist);
                        update();
                        break;
                    }
                }
            }
            if (pt.id() == m_activeTouchId) {
                if (m_keystoneMode && m_dragAnchor >= 0) {
                    if (setQuadPoint(m_dragAnchor, widgetToImage(pt.position()))) {
                        updateKeystoneAnchors();
                        if (!isKeystoneIdentity() && !m_rawFrame.isNull())
                            m_frame = postProcess(warpKeystone(m_rawFrame));
                    }
                    update();
                    break;
                }
                if (m_settings.type == ToolType::Move) {
                    const qreal s = m_frame.isNull()
                        ? 1.0
                        : targetRect().width() / m_frame.width();
                    m_panOffset = m_panStartOffset
                                + QPointF((pt.position().x() - m_panDragStart.x()) / s,
                                          (pt.position().y() - m_panDragStart.y()) / s);
                    update();
                    break;
                }
                m_mousePos = pt.position().toPoint();
                if (m_settings.type == ToolType::Pen)
                    continueDrawing(ip, pressure);
                else if (m_settings.type == ToolType::Eraser)
                    continueErasing(ip);
            }
            break;
        case Qt::TouchPointReleased:
            if (pt.id() == m_pinchIdA || pt.id() == m_pinchIdB) {
                if (pt.id() == m_pinchIdA)
                    m_pinchIdA = -1;
                if (pt.id() == m_pinchIdB)
                    m_pinchIdB = -1;
                // 只剩一指：随手接管为单指操作（Move 拖动）
                if (m_pinchIdA < 0 && m_pinchIdB >= 0) {
                    m_pinchIdA = m_pinchIdB;
                    m_pinchIdB = -1;
                }
                if (m_pinchIdA >= 0 && m_activeTouchId < 0
                    && m_settings.type == ToolType::Move) {
                    m_activeTouchId = m_pinchIdA;
                    m_panDragStart = pt.position();
                    m_panStartOffset = m_panOffset;
                }
                m_pinchDist = 0.0;
                break;
            }
            if (pt.id() == m_activeTouchId) {
                if (m_keystoneMode && m_dragAnchor >= 0) {
                    m_dragAnchor = -1;
                } else if (m_settings.type == ToolType::Pen) {
                    finishDrawing();
                } else if (m_settings.type == ToolType::Eraser) {
                    finishErasing();
                }
                m_activeTouchId = -1;
            }
            break;
        default:
            break;
        }
    }
    update();
    event->accept();
}

