#pragma once

#include <QColor>

enum class ToolType { None, Move, Pen, Eraser };

// 橡皮擦模式
enum class EraserMode {
    Point,  // 点擦：擦除经过区域的墨迹
    Lasso,  // 圈擦：绘制闭合圈，清除圈内墨迹
};

struct ToolSettings {
    ToolType type = ToolType::Pen;
    QColor penColor = QColor(255, 0, 0);
    qreal penWidth = 4.0;                  // 基础笔宽，图像像素
    EraserMode eraserMode = EraserMode::Point;
    qreal eraserRadius = 30.0;             // 橡皮擦半径，单位：图像像素
};
