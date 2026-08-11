#include "CameraManager.h"

#include <opencv2/imgproc.hpp>

#include <chrono>

CameraManager::CameraManager(QObject *parent)
    : QObject(parent)
{
}

CameraManager::~CameraManager()
{
    stop();
}

bool CameraManager::start(int deviceIndex, int width, int height)
{
    stop();

    m_capture = cv::VideoCapture(deviceIndex, cv::CAP_ANY);
    if (!m_capture.isOpened())
        return false;
    if (width > 0)
        m_capture.set(cv::CAP_PROP_FRAME_WIDTH, width);
    if (height > 0)
        m_capture.set(cv::CAP_PROP_FRAME_HEIGHT, height);

    m_stop = false;
    m_thread = std::thread(&CameraManager::captureLoop, this);
    return true;
}

void CameraManager::stop()
{
    m_stop = true;
    // 先释放采集器，让阻塞中的 read() 尽快返回
    if (m_capture.isOpened())
        m_capture.release();
    if (m_thread.joinable())
        m_thread.join();
}

bool CameraManager::isRunning() const
{
    return !m_stop && m_thread.joinable();
}

void CameraManager::setAutoFocus(bool on)
{
    if (m_capture.isOpened())
        m_capture.set(cv::CAP_PROP_AUTOFOCUS, on ? 1.0 : 0.0);
}

void CameraManager::focusStep(int delta)
{
    if (!m_capture.isOpened())
        return;
    double focus = m_capture.get(cv::CAP_PROP_FOCUS);
    if (focus <= 0)
        return; // 不支持对焦的设备
    m_capture.set(cv::CAP_PROP_FOCUS, focus + delta);
}

void CameraManager::captureLoop()
{
    cv::Mat mat;
    int emptyFrames = 0;

    while (!m_stop) {
        if (!m_capture.read(mat) || mat.empty()) {
            if (++emptyFrames > 30) {
                emit failed(tr("无法从摄像头读取画面，请检查设备连接。"));
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            continue;
        }
        emptyFrames = 0;

        cv::Mat rgb;
        cv::cvtColor(mat, rgb, cv::COLOR_BGR2RGB);
        QImage image(rgb.data, rgb.cols, rgb.rows, rgb.step, QImage::Format_RGB888);
        emit frameReady(image.copy());
    }
}
