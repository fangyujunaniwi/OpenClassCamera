#include "MainWindow.h"

#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QScroller>
#include <QSlider>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include "CameraManager.h"
#include "CameraView.h"
#include "Icons.h"

namespace {

const QColor kPresetColors[] = {
    QColor(0, 0, 0), QColor(255, 255, 255), QColor(229, 57, 53), QColor(255, 112, 67),
    QColor(255, 213, 79), QColor(67, 160, 71), QColor(30, 136, 229), QColor(171, 71, 188),
};

const char *kColorNames[] = {
    QT_TRANSLATE_NOOP("MainWindow", "黑色"), QT_TRANSLATE_NOOP("MainWindow", "白色"),
    QT_TRANSLATE_NOOP("MainWindow", "红色"), QT_TRANSLATE_NOOP("MainWindow", "橙色"),
    QT_TRANSLATE_NOOP("MainWindow", "黄色"), QT_TRANSLATE_NOOP("MainWindow", "绿色"),
    QT_TRANSLATE_NOOP("MainWindow", "蓝色"), QT_TRANSLATE_NOOP("MainWindow", "紫色"),
};

// 画笔宽度三档预设（图像像素）
const int kPenPresets[] = { 3, 6, 12 };
// 橡皮擦半径三档预设（图像像素）
const int kEraserPresets[] = { 15, 30, 60 };

QToolButton *makeBarButton(QWidget *parent, QAction *act)
{
    auto *btn = new QToolButton(parent);
    btn->setDefaultAction(act);
    btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    btn->setIconSize(QSize(30, 30));
    btn->setFixedHeight(64);
    btn->setMinimumWidth(72);
    return btn;
}

void fillColorSwatches(QWidget *parent, QButtonGroup *group, QGridLayout *grid)
{
    grid->setSpacing(8);
    const int nColors = static_cast<int>(std::size(kPresetColors));
    for (int i = 0; i < nColors; ++i) {
        auto *sw = new QToolButton(parent);
        sw->setCheckable(true);
        sw->setFixedSize(44, 44);
        sw->setCursor(Qt::PointingHandCursor);
        sw->setStyleSheet(QStringLiteral(
            "QToolButton { background: %1; border: 2px solid rgba(255,255,255,0.22); border-radius: 22px; }"
            "QToolButton:checked { border: 3px solid #1a66d6; }")
                              .arg(kPresetColors[i].name()));
        group->addButton(sw, i);
        grid->addWidget(sw, i / 4, i % 4);
    }
}

// 胶囊开关按钮：开=蓝底白字，关=灰底深字
QToolButton *makeSwitch(QWidget *parent, bool on)
{
    auto *b = new QToolButton(parent);
    b->setCheckable(true);
    b->setChecked(on);
    b->setFixedSize(60, 30);
    b->setCursor(Qt::PointingHandCursor);
    b->setProperty("switch", true);
    b->setText(on ? QStringLiteral("开") : QStringLiteral("关"));
    QObject::connect(b, &QToolButton::toggled, b, [b](bool checked) {
        b->setText(checked ? QStringLiteral("开") : QStringLiteral("关"));
    });
    return b;
}

// 照片缩略图：左侧编号，选中时覆盖 50% 黑遮罩 + "再次点击，返回直播"
QPixmap makePhotoThumb(const QImage &img, int index, bool selected, int width)
{
    const int h = width * 2 / 3; // 3:2
    QPixmap pm(width, h);
    pm.fill(Qt::black);
    QPainter p(&pm);
    p.drawImage(QRectF(0, 0, width, h),
                img.scaled(width, h, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    p.setPen(Qt::white);
    QFont f = p.font();
    f.setBold(true);
    f.setPointSizeF(8.5);
    p.setFont(f);
    p.drawText(QRectF(4, 2, 44, 16), QStringLiteral("#%1").arg(index));
    if (selected) {
        p.fillRect(pm.rect(), QColor(0, 0, 0, 128));
        f.setBold(false);
        f.setPointSizeF(8);
        p.setFont(f);
        p.drawText(pm.rect().adjusted(2, 0, -2, 0), Qt::AlignCenter,
                   QStringLiteral("再次点击\n返回直播"));
    }
    return pm;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("OpenClassCamera - 视频展台"));
    resize(1280, 800);

    m_view = new CameraView(this);
    auto *central = new QWidget(this);
    auto *vbox = new QVBoxLayout(central);
    vbox->setContentsMargins(0, 0, 0, 0);
    vbox->setSpacing(0);
    vbox->addWidget(m_view, 1);
    setCentralWidget(central);

    createActions();
    createBottomBar();
    createSettingsDialog();
    applyStyle();

    m_camera = new CameraManager(this);
    connect(m_camera, &CameraManager::frameReady, this, &MainWindow::onFrameReady);
    connect(m_camera, &CameraManager::failed, this, &MainWindow::onCameraFailed);

    startCamera(m_deviceCombo->currentIndex());
}

MainWindow::~MainWindow()
{
    m_camera->stop();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    m_camera->stop();
    QMainWindow::closeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    layoutGroups();
    if (m_photoPanel && m_photoPanel->isVisible())
        layoutPhotoPanel();
}

// 三个圆角分组独立定位：左组左下角，中组底部居中，右组右下角
void MainWindow::layoutGroups()
{
    if (!m_groupLeft || !m_groupCenter || !m_groupRight)
        return;
    m_groupLeft->adjustSize();
    m_groupCenter->adjustSize();
    m_groupRight->adjustSize();
    const int gy = height() - m_groupLeft->height() - 12;
    m_groupLeft->move(12, gy);
    m_groupRight->move(width() - m_groupRight->width() - 12, gy);
    m_groupCenter->move((width() - m_groupCenter->width()) / 2, gy);
}

int MainWindow::photoPanelWidth() const
{
    // 面板宽度：屏幕的 5/16 ~ 3/16 之间，取 1/4 居中
    const int w = width();
    return qBound(w * 3 / 16, w / 4, w * 5 / 16);
}

void MainWindow::layoutPhotoPanel()
{
    const int pw = photoPanelWidth();
    const int ph = qMax(140, height() - 120); // 面板高度始终保持最大
    m_photoPanel->resize(pw, ph);
    m_photoPanel->move(width() - pw, (height() - ph) / 2); // 贴屏幕最右
}

void MainWindow::createActions()
{
    m_actMove = new QAction(makeAppIcon(QStringLiteral("move")), tr("移动"), this);
    m_actMove->setCheckable(true);

    m_actPen = new QAction(makeAppIcon(QStringLiteral("pen")), tr("批注"), this);
    m_actPen->setCheckable(true);
    m_actPen->setChecked(true);
    m_actPen->setShortcut(QKeySequence(Qt::Key_P));

    m_actEraser = new QAction(makeAppIcon(QStringLiteral("eraser")), tr("板擦"), this);
    m_actEraser->setCheckable(true);
    m_actEraser->setShortcut(QKeySequence(Qt::Key_E));

    auto *group = new QActionGroup(this);
    group->setExclusive(true);
    group->addAction(m_actMove);
    group->addAction(m_actPen);
    group->addAction(m_actEraser);

    m_actUndo = new QAction(makeAppIcon(QStringLiteral("undo")), tr("撤销"), this);
    m_actUndo->setShortcut(QKeySequence::Undo);
    m_actUndo->setEnabled(false);

    m_actRedo = new QAction(makeAppIcon(QStringLiteral("redo")), tr("重做"), this);
    m_actRedo->setShortcut(QKeySequence::Redo);
    m_actRedo->setEnabled(false);

    m_actClear = new QAction(tr("清空批注"), this);

    m_actSnapshot = new QAction(makeAppIcon(QStringLiteral("camera")), tr("拍照"), this);
    m_actSnapshot->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_S));

    m_actFreeze = new QAction(makeAppIcon(QStringLiteral("freeze")), tr("冻结"), this);
    m_actFreeze->setCheckable(true);

    m_actKeystone = new QAction(makeAppIcon(QStringLiteral("keystone")), tr("梯形校正"), this);
    m_actKeystone->setCheckable(true);

    m_actFullscreen = new QAction(tr("全屏切换"), this);
    m_actFullscreen->setShortcut(QKeySequence(Qt::Key_F11));

    m_actSettings = new QAction(makeAppIcon(QStringLiteral("settings")), tr("设置"), this);
    m_actSettings->setShortcut(QKeySequence(Qt::Key_F12));

    connect(m_actMove, &QAction::toggled, this, [this](bool on) {
        if (on)
            m_view->setTool(ToolType::Move);
    });
    connect(m_actPen, &QAction::toggled, this, [this](bool on) {
        if (on)
            m_view->setTool(ToolType::Pen);
    });
    connect(m_actEraser, &QAction::toggled, this, [this](bool on) {
        if (on)
            m_view->setTool(ToolType::Eraser);
    });
    connect(m_actClear, &QAction::triggered, this, [this]() { m_view->clearAnnotations(); });
    connect(m_actSnapshot, &QAction::triggered, this, &MainWindow::takePhoto);
    connect(m_actFreeze, &QAction::toggled, this, [this](bool on) { m_frozen = on; });
    connect(m_actUndo, &QAction::triggered, this, [this]() { m_view->scene().undo(); });
    connect(m_actRedo, &QAction::triggered, this, [this]() { m_view->scene().redo(); });
    connect(&m_view->scene(), &AnnotationScene::changed, this, [this]() {
        m_actUndo->setEnabled(m_view->scene().canUndo());
        m_actRedo->setEnabled(m_view->scene().canRedo());
    });
    connect(m_actKeystone, &QAction::toggled, this, [this](bool on) {
        m_view->setKeystoneMode(on);
    });
    connect(m_actFullscreen, &QAction::triggered, this, &MainWindow::toggleFullscreen);
    connect(m_actSettings, &QAction::triggered, this, [this]() {
        m_settingsDialog->show();
        m_settingsDialog->raise();
        m_settingsDialog->activateWindow();
    });
}

void MainWindow::createBottomBar()
{
    // 三个圆角半透明分组（白 70% 不透明），独立定位：
    //   菜单/最小化 -> 左下角
    //   移动/批注/板擦/撤销/拍照/快捷设置 -> 底部居中
    //   展开 -> 右下角

    auto makeGroup = [this]() {
        auto *g = new QWidget(centralWidget());
        g->setObjectName(QStringLiteral("toolGroup"));
        auto *h = new QHBoxLayout(g);
        h->setContentsMargins(8, 6, 8, 6);
        h->setSpacing(4);
        return qMakePair(g, h);
    };

    // ---- 左组（左下角）：菜单 | 最小化 ----
    auto [gLeft, hLeft] = makeGroup();
    m_groupLeft = gLeft;

    auto *menuBtn = new QToolButton(gLeft);
    menuBtn->setIcon(makeAppIcon(QStringLiteral("menu")));
    menuBtn->setText(tr("菜单"));
    menuBtn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    menuBtn->setIconSize(QSize(30, 30));
    menuBtn->setFixedHeight(64);
    menuBtn->setMinimumWidth(72);
    menuBtn->setPopupMode(QToolButton::InstantPopup);
    hLeft->addWidget(menuBtn);

    auto *minBtn = new QToolButton(gLeft);
    minBtn->setIcon(makeAppIcon(QStringLiteral("minimize")));
    minBtn->setText(tr("最小化"));
    minBtn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    minBtn->setIconSize(QSize(30, 30));
    minBtn->setFixedHeight(64);
    minBtn->setMinimumWidth(72);
    hLeft->addWidget(minBtn);

    // ---- 中组（底部居中）：移动 批注 板擦 撤销 拍照 快捷设置 ----
    auto [gCenter, hCenter] = makeGroup();
    m_groupCenter = gCenter;

    hCenter->addWidget(makeBarButton(gCenter, m_actMove));
    auto *penBtn = makeBarButton(gCenter, m_actPen);
    auto *eraserBtn = makeBarButton(gCenter, m_actEraser);
    auto *undoBtn = makeBarButton(gCenter, m_actUndo);
    auto *photoBtn = makeBarButton(gCenter, m_actSnapshot);

    auto *quickBtn = new QToolButton(gCenter);
    quickBtn->setIcon(makeAppIcon(QStringLiteral("settings")));
    quickBtn->setText(tr("快捷设置"));
    quickBtn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    quickBtn->setIconSize(QSize(30, 30));
    quickBtn->setFixedHeight(64);
    quickBtn->setMinimumWidth(72);
    m_quickBtn = quickBtn;

    hCenter->addWidget(penBtn);
    hCenter->addWidget(eraserBtn);
    hCenter->addWidget(undoBtn);
    hCenter->addWidget(photoBtn);
    hCenter->addWidget(quickBtn);

    // ---- 右组（右下角）：展开 ----
    auto [gRight, hRight] = makeGroup();
    m_groupRight = gRight;

    auto *expandBtn = new QToolButton(gRight);
    expandBtn->setIcon(makeAppIcon(QStringLiteral("photos")));
    expandBtn->setText(tr("展开"));
    expandBtn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    expandBtn->setIconSize(QSize(30, 30));
    expandBtn->setFixedSize(72, 64);
    hRight->addWidget(expandBtn);

    // 菜单按钮：梯形校正 / 清空 / 设置 / 关于 / 关闭
    auto *menu = new QMenu(this);
    menu->addAction(m_actKeystone);
    menu->addAction(m_actClear);
    menu->addSeparator();
    menu->addAction(m_actSettings);
    menu->addSeparator();
    menu->addAction(tr("关于"), this, [this]() {
        QMessageBox::about(this, tr("关于 OpenClassCamera"),
                           tr("OpenClassCamera %1\n开源视频展台软件，支持批注、擦除、梯形校正与照片管理。")
                               .arg(QCoreApplication::applicationVersion()));
    });
    menu->addAction(tr("关闭"), this, &QWidget::close);
    menuBtn->setMenu(menu);

    connect(minBtn, &QToolButton::clicked, this, [this]() {
        if (isFullScreen())
            showNormal();
        showMinimized();
    });

    // 批注/板擦：再次点击弹出二级面板（颜色/笔宽、大小/模式）
    connect(penBtn, &QToolButton::pressed, this, [this, penBtn]() {
        m_penWasChecked = penBtn->isChecked();
    });
    connect(penBtn, &QToolButton::clicked, this, [this, penBtn]() {
        if (m_penWasChecked && penBtn->isChecked())
            showToolPanel(penBtn, true);
    });
    connect(eraserBtn, &QToolButton::pressed, this, [this, eraserBtn]() {
        m_eraserWasChecked = eraserBtn->isChecked();
    });
    connect(eraserBtn, &QToolButton::clicked, this, [this, eraserBtn]() {
        if (m_eraserWasChecked && eraserBtn->isChecked())
            showToolPanel(eraserBtn, false);
    });

    // 撤销：点击执行撤销，并展开重做/清空
    connect(undoBtn, &QToolButton::clicked, this, [this, undoBtn]() {
        m_view->scene().undo();
        showUndoPopup(undoBtn);
    });

    // 快捷设置
    connect(quickBtn, &QToolButton::clicked, this, [this, quickBtn]() {
        showQuickSettings(quickBtn);
    });

    // 展开：照片面板
    connect(expandBtn, &QToolButton::clicked, this, [this]() { togglePhotoPanel(); });

    // ---- 照片面板（右侧竖向列表） ----
    m_photoPanel = new QWidget(centralWidget());
    m_photoPanel->setObjectName(QStringLiteral("photoPanel"));
    m_photoPanel->hide();
    auto *pv = new QVBoxLayout(m_photoPanel);
    pv->setContentsMargins(8, 8, 8, 8);
    pv->setSpacing(4);
auto *title = new QLabel(tr("照片"), m_photoPanel);
    title->setObjectName(QStringLiteral("photoTitle"));
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(QStringLiteral("color: #37474f; font-weight: bold; font-size: 15px;"));
    pv->addWidget(title);
    auto *scroll = new QScrollArea(m_photoPanel);
    scroll->setObjectName(QStringLiteral("photoScroll"));
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFrameShape(QFrame::NoFrame);
    QScroller::grabGesture(scroll->viewport(), QScroller::TouchGesture); // 触控拖动滚动
    pv->addWidget(scroll);
    auto *list = new QWidget(scroll);
    auto *lay = new QVBoxLayout(list);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(6);
    lay->addStretch(1);
    scroll->setWidget(list);
}

void MainWindow::showUndoPopup(QToolButton *btn)
{
    if (!m_view->scene().canRedo() && !m_view->scene().canUndo())
        return;
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addAction(m_actRedo);
    menu->addAction(m_actClear);
    const QPoint gpos = btn->mapToGlobal(QPoint(0, 0))
                        - QPoint((menu->sizeHint().width() - btn->width()) / 2,
                                 menu->sizeHint().height() + 8);
    menu->popup(gpos);
}

void MainWindow::showQuickSettings(QToolButton *btn)
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setWindowTitle(tr("快捷设置"));

    auto *w = new QWidget(menu);
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(10, 8, 10, 8);
    v->setSpacing(8);

    // 旋转：左旋 90° / 右旋 90° 两个按钮
    auto *row1 = new QHBoxLayout();
    auto *rotLabel = new QLabel(tr("旋转"), w);
    auto *rotLeft = new QToolButton(w);
    rotLeft->setText(tr("左旋90°"));
    rotLeft->setCursor(Qt::PointingHandCursor);
    connect(rotLeft, &QToolButton::clicked, this, [this]() {
        m_view->setRotation(m_view->rotation() - 90);
    });
    auto *rotRight = new QToolButton(w);
    rotRight->setText(tr("右旋90°"));
    rotRight->setCursor(Qt::PointingHandCursor);
    connect(rotRight, &QToolButton::clicked, this, [this]() {
        m_view->setRotation(m_view->rotation() + 90);
    });
    row1->addWidget(rotLabel);
    row1->addWidget(rotLeft);
    row1->addWidget(rotRight);
    v->addLayout(row1);

    // 镜像 / 冻结（开关）
    auto *rowSwitch = new QHBoxLayout();
    auto *mirrorLabel = new QLabel(tr("镜像"), w);
    auto *mirrorBtn = makeSwitch(w, m_view->mirrored());
    connect(mirrorBtn, &QToolButton::toggled, this, [this](bool on) {
        m_view->setMirrored(on);
    });
    auto *freezeLabel = new QLabel(tr("冻结"), w);
    auto *freezeBtn = makeSwitch(w, m_frozen);
    connect(freezeBtn, &QToolButton::toggled, this, [this](bool on) {
        m_actFreeze->setChecked(on);
    });
    rowSwitch->addWidget(mirrorLabel);
    rowSwitch->addWidget(mirrorBtn);
    rowSwitch->addStretch(1);
    rowSwitch->addWidget(freezeLabel);
    rowSwitch->addWidget(freezeBtn);
    v->addLayout(rowSwitch);

    // 缩放
    auto *row2 = new QHBoxLayout();
    auto *zoomCaption = new QLabel(tr("缩放"), w);
    auto *zoomSlider = new QSlider(Qt::Horizontal, w);
    zoomSlider->setRange(100, 400);
    zoomSlider->setValue(qRound(m_view->zoom() * 100));
    zoomSlider->setCursor(Qt::PointingHandCursor);
    auto *zoomLabel = new QLabel(QStringLiteral("%1%").arg(qRound(m_view->zoom() * 100)), w);
    zoomLabel->setMinimumWidth(40);
    zoomLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    connect(zoomSlider, &QSlider::valueChanged, this, [this, zoomLabel](int value) {
        m_view->setZoom(value / 100.0);
        zoomLabel->setText(QStringLiteral("%1%").arg(value));
    });
    row2->addWidget(zoomCaption);
    row2->addWidget(zoomSlider, 1);
    row2->addWidget(zoomLabel);
    v->addLayout(row2);

    // 亮度
    auto *row3 = new QHBoxLayout();
    auto *briCaption = new QLabel(tr("亮度"), w);
    auto *briSlider = new QSlider(Qt::Horizontal, w);
    briSlider->setRange(-100, 100);
    briSlider->setValue(m_view->brightness());
    briSlider->setCursor(Qt::PointingHandCursor);
    auto *briLabel = new QLabel(QString::number(m_view->brightness()), w);
    briLabel->setMinimumWidth(40);
    briLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    connect(briSlider, &QSlider::valueChanged, this, [this, briLabel](int value) {
        m_view->setBrightness(value);
        briLabel->setText(QString::number(value));
    });
    // 亮度 0 点吸附：松开时若接近 0 则吸回 0
    connect(briSlider, &QSlider::sliderReleased, this, [briSlider]() {
        const int v = briSlider->value();
        if (v != 0 && v >= -5 && v <= 5)
            briSlider->setValue(0);
    });
    row3->addWidget(briCaption);
    row3->addWidget(briSlider, 1);
    row3->addWidget(briLabel);
    v->addLayout(row3);

    // 分辨率
    auto *row4 = new QHBoxLayout();
    auto *resCaption = new QLabel(tr("分辨率"), w);
    auto *resCombo = new QComboBox(w);
    struct Res { const char *text; int w, h; };
    const Res reses[] = {
        { "640x480", 640, 480 },   { "1280x720", 1280, 720 },
        { "1920x1080", 1920, 1080 }, { "2560x1440", 2560, 1440 },
    };
    int curRes = -1;
    for (int i = 0; i < 4; ++i) {
        resCombo->addItem(QString::fromLatin1(reses[i].text), i);
        if (reses[i].w == m_resWidth && reses[i].h == m_resHeight)
            curRes = i;
    }
    if (curRes < 0) {
        // 设备实际分辨率不在预设列表：单独列出并选中
        resCombo->addItem(QStringLiteral("%1x%2 (实际)")
                              .arg(m_resWidth).arg(m_resHeight), 4);
        curRes = 4;
    }
    resCombo->setCurrentIndex(curRes);
    resCombo->setCursor(Qt::PointingHandCursor);
    connect(resCombo, &QComboBox::currentIndexChanged, this, [this, reses](int idx) {
        if (idx < 0 || idx >= 4)
            return; // 第 4 项是"实际"值，无需切换
        m_resWidth = reses[idx].w;
        m_resHeight = reses[idx].h;
        startCamera(m_deviceCombo->currentIndex());
    });
    row4->addWidget(resCaption);
    row4->addWidget(resCombo, 1);
    v->addLayout(row4);

    // 对焦：自动对焦开关 + 手动步进
    auto *row5 = new QHBoxLayout();
    auto *afLabel = new QLabel(tr("自动对焦"), w);
    auto *afBtn = makeSwitch(w, true);
    connect(afBtn, &QToolButton::toggled, this, [this](bool on) {
        m_camera->setAutoFocus(on);
    });
    auto *fMinus = new QToolButton(w);
    fMinus->setText(tr("对焦−"));
    fMinus->setCursor(Qt::PointingHandCursor);
    connect(fMinus, &QToolButton::clicked, this, [this]() { m_camera->focusStep(-20); });
    auto *fPlus = new QToolButton(w);
    fPlus->setText(tr("对焦+"));
    fPlus->setCursor(Qt::PointingHandCursor);
    connect(fPlus, &QToolButton::clicked, this, [this]() { m_camera->focusStep(20); });
    row5->addWidget(afLabel);
    row5->addWidget(afBtn);
    row5->addStretch(1);
    row5->addWidget(fMinus);
    row5->addWidget(fPlus);
    v->addLayout(row5);

    auto *wa = new QWidgetAction(menu);
    wa->setDefaultWidget(w);
    menu->addAction(wa);

    const QPoint gpos = btn->mapToGlobal(QPoint(0, 0))
                        - QPoint((menu->sizeHint().width() - btn->width()) / 2,
                                 menu->sizeHint().height() + 8);
    menu->popup(gpos);
}

void MainWindow::showToolPanel(QToolButton *btn, bool pen)
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setWindowTitle(pen ? tr("批注") : tr("板擦"));

    auto *w = new QWidget(menu);
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(10, 8, 10, 8);
    v->setSpacing(8);

    if (pen) {
        auto *group = new QButtonGroup(w);
        group->setExclusive(true);
        auto *grid = new QGridLayout();
        fillColorSwatches(w, group, grid);
        v->addLayout(grid);
        connect(group, &QButtonGroup::idClicked, this, [this](int id) {
            m_view->setPenColor(kPresetColors[id]);
        });

        auto *moreBtn = new QToolButton(w);
        moreBtn->setText(tr("更多颜色…"));
        moreBtn->setCursor(Qt::PointingHandCursor);
        connect(moreBtn, &QToolButton::clicked, this, [this]() {
            const QColor c = QColorDialog::getColor(m_view->penColor(), this, tr("选择画笔颜色"));
            if (c.isValid())
                m_view->setPenColor(c);
        });
        v->addWidget(moreBtn);

        // 大小：三档预设，禁止自由调节
        auto *row = new QHBoxLayout();
        auto *caption = new QLabel(tr("大小"), w);
        auto *sizeGroup = new QButtonGroup(w);
        sizeGroup->setExclusive(true);
        const QString presetNames[] = { tr("细"), tr("中"), tr("粗") };
        int cur = 1;
        for (int i = 0; i < 3; ++i) {
            auto *b = new QToolButton(w);
            b->setText(presetNames[i]);
            b->setCheckable(true);
            b->setCursor(Qt::PointingHandCursor);
            sizeGroup->addButton(b, i);
            row->addWidget(b, 1);
            if (qRound(m_view->penWidth()) == kPenPresets[i])
                cur = i;
        }
        sizeGroup->button(cur)->setChecked(true);
        connect(sizeGroup, &QButtonGroup::idClicked, this, [this](int id) {
            m_view->setPenWidth(kPenPresets[id]);
        });
        row->addWidget(caption);
        v->addLayout(row);
    } else {
        // 模式：点擦 / 圈擦
        auto *modeRow = new QHBoxLayout();
        auto *modeCaption = new QLabel(tr("模式"), w);
        auto *modeGroup = new QButtonGroup(w);
        modeGroup->setExclusive(true);
        auto *bPoint = new QToolButton(w);
        bPoint->setText(tr("点擦"));
        bPoint->setCheckable(true);
        bPoint->setCursor(Qt::PointingHandCursor);
        auto *bLasso = new QToolButton(w);
        bLasso->setText(tr("圈擦"));
        bLasso->setCheckable(true);
        bLasso->setCursor(Qt::PointingHandCursor);
        modeGroup->addButton(bPoint, static_cast<int>(EraserMode::Point));
        modeGroup->addButton(bLasso, static_cast<int>(EraserMode::Lasso));
        if (m_view->eraserMode() == EraserMode::Lasso)
            bLasso->setChecked(true);
        else
            bPoint->setChecked(true);
        connect(modeGroup, &QButtonGroup::idClicked, this, [this](int id) {
            m_view->setEraserMode(static_cast<EraserMode>(id));
        });
        modeRow->addWidget(modeCaption);
        modeRow->addWidget(bPoint, 1);
        modeRow->addWidget(bLasso, 1);
        v->addLayout(modeRow);

        // 大小：三档预设，禁止自由调节
        auto *row = new QHBoxLayout();
        auto *caption = new QLabel(tr("大小"), w);
        auto *sizeGroup = new QButtonGroup(w);
        sizeGroup->setExclusive(true);
        const QString presetNames[] = { tr("细"), tr("中"), tr("粗") };
        int cur = 1;
        for (int i = 0; i < 3; ++i) {
            auto *b = new QToolButton(w);
            b->setText(presetNames[i]);
            b->setCheckable(true);
            b->setCursor(Qt::PointingHandCursor);
            sizeGroup->addButton(b, i);
            row->addWidget(b, 1);
            if (qRound(m_view->eraserRadius()) == kEraserPresets[i])
                cur = i;
        }
        sizeGroup->button(cur)->setChecked(true);
        connect(sizeGroup, &QButtonGroup::idClicked, this, [this](int id) {
            m_view->setEraserRadius(kEraserPresets[id]);
        });
        row->addWidget(caption);
        v->addLayout(row);
    }

    auto *wa = new QWidgetAction(menu);
    wa->setDefaultWidget(w);
    menu->addAction(wa);

    const QPoint gpos = btn->mapToGlobal(QPoint(0, 0))
                        - QPoint((menu->sizeHint().width() - btn->width()) / 2,
                                 menu->sizeHint().height() + 8);
    menu->popup(gpos);
}

void MainWindow::takePhoto()
{
    const QImage img = m_view->renderSnapshot();
    if (img.isNull())
        return;
    const QDir dir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                   + QStringLiteral("/OCC/Picture"));
    if (!dir.exists())
        dir.mkpath(QStringLiteral("."));
    const QString name = QDateTime::currentDateTime()
                             .toString(QStringLiteral("yyyy-MM-dd-hhmmss"))
                         + QStringLiteral(".png");
    img.save(dir.filePath(name));
    m_photos.append(img);
    m_shownPhoto = -1;
    refreshPhotoPanel();
    showPhotoPanel();
}

void MainWindow::showPhotoPanel()
{
    if (!m_photoPanel)
        return;
    m_photoPanel->show();
    m_photoPanel->raise();
    layoutPhotoPanel();
}

void MainWindow::togglePhotoPanel()
{
    if (m_photoPanel->isVisible())
        m_photoPanel->hide();
    else
        showPhotoPanel();
}

void MainWindow::refreshPhotoPanel()
{
    for (QToolButton *item : m_photoItems)
        item->deleteLater();
    m_photoItems.clear();

auto *scroll = m_photoPanel->findChild<QScrollArea *>();
    if (auto *tl = m_photoPanel->findChild<QLabel *>(QStringLiteral("photoTitle")))
        tl->setText(tr("照片 (%1)").arg(m_photos.size()));
    QWidget *oldList = scroll->takeWidget();
    if (oldList)
        oldList->deleteLater();

    auto *list = new QWidget(scroll);
    auto *lay = new QVBoxLayout(list);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(6);
    lay->addStretch(1); // 旧照片在上、新照片在下，向上堆叠
    const int itemW = photoPanelWidth() - 12;
    const int itemH = itemW * 2 / 3 + 10;
    for (int i = 0; i < m_photos.size(); ++i) {
        auto *item = new QToolButton(list);
        item->setFixedSize(itemW, itemH);
        item->setIconSize(QSize(itemW, itemH - 10));
        item->setIcon(makePhotoThumb(m_photos[i], i + 1, i == m_shownPhoto, itemW));
        item->setCheckable(false);
        item->setCursor(Qt::PointingHandCursor);
        connect(item, &QToolButton::clicked, this, [this, i]() { togglePhoto(i); });
        lay->addWidget(item);
        m_photoItems.append(item);
    }
    scroll->setWidget(list);
    if (m_photoPanel->isVisible())
        layoutPhotoPanel();
    // 最新照片在最底部，自动滚到底
    QTimer::singleShot(0, scroll, [scroll]() {
        scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
    });
}

void MainWindow::togglePhoto(int index)
{
    if (m_shownPhoto == index) {
        m_shownPhoto = -1; // 再次点击，返回直播
    } else {
        m_shownPhoto = index;
    }
    refreshPhotoPanel();
    if (m_shownPhoto >= 0)
        m_view->setFrame(m_photos[m_shownPhoto]);
    else
        m_view->refreshDisplayFrame();
}

void MainWindow::toggleFullscreen()
{
    if (isFullScreen())
        showNormal();
    else
        showFullScreen();
}

void MainWindow::createSettingsDialog()
{
    m_settingsDialog = new QDialog(this);
    m_settingsDialog->setWindowTitle(tr("设置"));
    m_settingsDialog->setModal(false);
    m_settingsDialog->setAttribute(Qt::WA_DeleteOnClose, false);
    m_settingsDialog->setMinimumWidth(320);

    auto *vbox = new QVBoxLayout(m_settingsDialog);
    vbox->setContentsMargins(16, 16, 16, 12);
    vbox->setSpacing(10);

    auto *devGroup = new QGroupBox(tr("设备"), m_settingsDialog);
    auto *devLayout = new QHBoxLayout(devGroup);
    m_deviceCombo = new QComboBox(devGroup);
    for (int i = 0; i < 5; ++i)
        m_deviceCombo->addItem(tr("摄像头 %1").arg(i));
    devLayout->addWidget(m_deviceCombo);
    vbox->addWidget(devGroup);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, m_settingsDialog);
    connect(buttons, &QDialogButtonBox::rejected, m_settingsDialog, &QDialog::close);
    vbox->addWidget(buttons);

    connect(m_deviceCombo, &QComboBox::currentIndexChanged,
            this, [this](int index) { startCamera(index); });
}

void MainWindow::applyStyle()
{
    setStyleSheet(QStringLiteral(R"(
        QMainWindow { background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                                                  stop: 0 #20242b, stop: 1 #2e333b); }
        /* 触控友好：移除点击后的焦点高亮虚线框 */
        QToolButton:focus, QComboBox:focus, QSlider:focus, QPushButton:focus { outline: none; }
        /* 二级弹层（工具面板/菜单）：白卡片 + 圆角 + 顶部标题条 */
        QMenu { background: #ffffff; color: #2b2d31;
                border: 1px solid #dde3ec; border-radius: 14px;
                padding: 8px 8px 10px 8px; }
        QMenu::title { background: transparent; color: #1f2329;
                       font-size: 15px; font-weight: bold;
                       padding: 2px 12px 10px 12px; margin: 0 2px 6px 2px;
                       border-bottom: 1px solid #eef1f6; }
        QMenu::item { padding: 10px 28px 10px 12px; border-radius: 8px; }
        QMenu::item:selected { background: #eaf1fd; color: #1668dc; }
        QMenu::item:disabled { color: rgba(0,0,0,0.35); }
        QMenu::separator { height: 1px; background: #eef1f6; margin: 6px 8px; }
        QMenu QLabel { color: #5b6472; font-size: 13px; }
        QMenu QToolButton { background: #f4f6fa; color: #2b2d31;
                            border: 1px solid transparent; border-radius: 9px;
                            padding: 8px 14px; min-height: 28px; }
        QMenu QToolButton:hover { background: #e9eef6; }
        QMenu QToolButton:pressed { background: #dfe6f0; }
        QMenu QToolButton:checked { background: #1668dc; color: #ffffff; }
        QMenu QToolButton[switch="true"] { background: #e6eaf0; color: #7a8494;
                                           border-radius: 15px; padding: 0;
                                           font-weight: bold; }
        QMenu QToolButton[switch="true"]:hover { background: #dbe1ea; }
        QMenu QToolButton[switch="true"]:checked { background: #1668dc; color: #ffffff; }
        QMenu QComboBox { background: #f4f6fa; color: #2b2d31;
                          border: 1px solid #d5dbe4; border-radius: 8px;
                          padding: 6px 10px; min-height: 30px; }
        QMenu QComboBox:hover { border-color: #1668dc; }
        QMenu QComboBox QAbstractItemView { background: #ffffff; color: #2b2d31;
                                            border: 1px solid #e2e7ee;
                                            selection-background-color: #eaf1fd;
                                            selection-color: #1668dc; }
        QMenu QSlider::groove:horizontal { height: 8px; background: #e8ecf2;
                                           border-radius: 4px; }
        QMenu QSlider::handle:horizontal { width: 24px; height: 24px; margin: -8px 0;
                                           background: #1668dc; border-radius: 12px; }
        QMenu QSlider::sub-page:horizontal { background: #1668dc; border-radius: 4px; }
        QMenu QSlider::add-page:horizontal { background: #e8ecf2; border-radius: 4px; }
        #toolGroup { background: rgba(255,255,255,0.70); border-radius: 16px;
                     border: 1px solid rgba(255,255,255,0.30); }
        #toolGroup QToolButton { border: none; border-radius: 10px; padding: 2px 8px;
                                 color: #2b2d31; background: transparent; }
        #toolGroup QToolButton:hover { background: rgba(0,0,0,0.07); }
        #toolGroup QToolButton:pressed { background: rgba(0,0,0,0.12); }
        #toolGroup QToolButton:checked { background: #1a66d6; color: #ffffff; }
        #toolGroup QToolButton:disabled { color: rgba(0,0,0,0.30); }
        #photoPanel { background: rgba(255,255,255,0.70); border-radius: 16px;
                      border: 1px solid rgba(255,255,255,0.30); }
        #photoPanel QScrollArea { background: transparent; border: none; }
        #photoPanel QScrollArea > QWidget > QWidget { background: transparent; }
        #photoPanel QToolButton { background: transparent; border: 2px solid transparent;
                                  border-radius: 8px; }
        #photoPanel QToolButton:hover { background: rgba(0,0,0,0.07); }
        #photoPanel QToolButton:checked { border-color: #1a66d6; }
        #photoPanel QScrollBar:vertical { width: 8px; background: transparent; margin: 2px; }
        #photoPanel QScrollBar::handle:vertical { background: rgba(0,0,0,0.25);
                                                  border-radius: 4px; min-height: 24px; }
        #photoPanel QScrollBar::add-line:vertical, #photoPanel QScrollBar::sub-line:vertical
            { height: 0; }
        QDialog { background: #2b2d31; }
        QGroupBox { color: #e8eaed; border: 1px solid #3a3d42; border-radius: 8px;
                    margin-top: 12px; }
        QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: #9aa0a6; }
        QComboBox { background: #3a3d42; color: #e8eaed; border: 1px solid #4a4e55;
                    border-radius: 6px; padding: 6px 10px; min-height: 30px; }
        QComboBox:hover { border-color: #4d9fff; }
        QComboBox QAbstractItemView { background: #2b2d31; color: #e8eaed;
                                      border: 1px solid #4a4e55;
                                      selection-background-color: #1a66d6;
                                      selection-color: #ffffff; }
        QSlider::groove:horizontal { height: 8px; background: #4a4e55; border-radius: 4px; }
        QSlider::handle:horizontal { width: 24px; height: 24px; margin: -8px 0;
                                     background: #4d9fff; border-radius: 12px; }
        QSlider::sub-page:horizontal { background: #4d9fff; border-radius: 4px; }
        QSlider::add-page:horizontal { background: #4a4e55; border-radius: 4px; }
        QLabel { color: #cfd3d8; }
        QDialogButtonBox QPushButton { background: #3a3d42; color: #e8eaed;
                                       border: 1px solid #4a4e55; border-radius: 6px;
                                       padding: 8px 20px; min-height: 32px; }
        QDialogButtonBox QPushButton:hover { background: #454952; }
    )"));
}

void MainWindow::startCamera(int index)
{
    m_camera->stop();
    if (!m_camera->start(index, m_resWidth, m_resHeight))
        QMessageBox::warning(this, tr("摄像头"), tr("无法打开摄像头 %1，请检查设备连接。").arg(index));
}

void MainWindow::onFrameReady(const QImage &frame)
{
    // 自动检测实际输出分辨率：设备可能忽略请求值（不支持的分辨率会回落）
    if (frame.width() != m_resWidth || frame.height() != m_resHeight) {
        m_resWidth = frame.width();
        m_resHeight = frame.height();
    }
    if (m_frozen)
        return;
    if (m_shownPhoto >= 0)
        m_view->setFrame(m_photos[m_shownPhoto]);
    else
        m_view->setFrame(frame);
}

void MainWindow::onCameraFailed(const QString &message)
{
    QMessageBox::warning(this, tr("摄像头"), message);
}

