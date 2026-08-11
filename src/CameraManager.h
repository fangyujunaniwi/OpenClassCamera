#pragma once

#include <QImage>
#include <QObject>

#include <atomic>
#include <thread>

#include <opencv2/videoio.hpp>

// 摄像头采集管理：独立线程持续抓帧，转换为 QImage 后通过信号发给主线程
class CameraManager : public QObject {
    Q_OBJECT
public:
    explicit CameraManager(QObject *parent = nullptr);
    ~CameraManager() override;

    bool start(int deviceIndex = 0, int width = 1280, int height = 720);
    void stop();
    bool isRunning() const;

    void setAutoFocus(bool on);      // CAP_PROP_AUTOFOCUS，设备不支持则无效果
    void focusStep(int delta);       // CAP_PROP_FOCUS 步进（+/-）

signals:
    void frameReady(const QImage &frame);
    void failed(const QString &message);

private:
    void captureLoop();

    cv::VideoCapture m_capture;
    std::thread m_thread;
    std::atomic<bool> m_stop{true};
};
