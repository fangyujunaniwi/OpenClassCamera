#pragma once

#include <QImage>
#include <QMainWindow>
#include <QVector>

class QAction;
class QButtonGroup;
class QCloseEvent;
class QComboBox;
class QDialog;
class QLabel;
class QMenu;
class QResizeEvent;
class QSlider;
class QToolButton;
class QWidget;
class CameraManager;
class CameraView;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void onFrameReady(const QImage &frame);
    void onCameraFailed(const QString &message);

private:
    void createActions();
    void createBottomBar();
    void createSettingsDialog();
    void applyStyle();
    void startCamera(int index);
    void showToolPanel(QToolButton *btn, bool pen);
    void showQuickSettings(QToolButton *btn);
    void showUndoPopup(QToolButton *btn);
    void takePhoto();
    void showPhotoPanel();
    void togglePhotoPanel();
    void layoutGroups();
    int photoPanelWidth() const;
    void layoutPhotoPanel();
    void refreshPhotoPanel();
    void togglePhoto(int index);
    void toggleFullscreen();

    CameraManager *m_camera = nullptr;
    CameraView *m_view = nullptr;

    QWidget *m_groupLeft = nullptr;
    QWidget *m_groupCenter = nullptr;
    QWidget *m_groupRight = nullptr;
    QWidget *m_photoPanel = nullptr;
    QDialog *m_settingsDialog = nullptr;
    QAction *m_actMove = nullptr;
    QAction *m_actPen = nullptr;
    QAction *m_actEraser = nullptr;
    QAction *m_actUndo = nullptr;
    QAction *m_actRedo = nullptr;
    QAction *m_actClear = nullptr;
    QAction *m_actSnapshot = nullptr;
    QAction *m_actFreeze = nullptr;
    QAction *m_actFullscreen = nullptr;
    QAction *m_actSettings = nullptr;
    QAction *m_actKeystone = nullptr;
    QToolButton *m_quickBtn = nullptr;
    QComboBox *m_deviceCombo = nullptr;

    QVector<QImage> m_photos;          // 本次启动拍摄的照片
    QVector<QToolButton *> m_photoItems;
    int m_shownPhoto = -1;             // 主屏当前显示的照片索引，-1 直播
    int m_resWidth = 1280, m_resHeight = 720;
    bool m_frozen = false;
    bool m_penWasChecked = false;
    bool m_eraserWasChecked = false;
};
