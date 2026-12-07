#ifndef AUDIOROUTER_H
#define AUDIOROUTER_H

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

class ScrcpyConnection;

/**
 * 音频管线：按“打开的镜像窗口数”控制设备端采集与本地播放。
 *
 * ## 为什么需要它
 *
 * 设备端采集（REMOTE_SUBMIX / AudioPlaybackCapture）一旦开始，设备本地外放就会静音，
 * 而且默认是**全局混音**——主屏上 B 站的声音也会被一起抓走。所以：
 *
 *   - 服务端默认不采集（AudioRawRecorder 的 ENABLED 开关），由这里按窗口显式开关；
 *   - 桌面窗口：AUDIO_TARGET 传空串 = 抓所有应用（它就是主屏镜像）；
 *   - 应用窗口：AUDIO_TARGET 传包名 = 只抓该应用的音频，主屏其他应用的声音不会被带过来；
 *   - 多个窗口同时开：只要有一个是桌面窗口就抓全部，否则抓第一个应用窗口的包。
 *
 * 采集源用常驻连接（它一直 audio=true，只是采集被 gate 住）；没有常驻连接时退回
 * 本会话自己的连接。
 */
class AudioRouter : public QObject
{
    Q_OBJECT

public:
    static AudioRouter* instance();

    /// 镜像窗口打开。package 为空 = 桌面窗口（抓全部）；否则是该窗口的应用包名。
    void windowOpened(ScrcpyConnection* conn, const QString& package);
    /// 镜像窗口关闭（移除一个对应包名的窗口）。
    void windowClosed(const QString& package);
    /// 连接断开：计数清零并静音。
    void reset();
    /// 控制通道就绪后补发一次当前状态（窗口可能先于通道打开）。
    void refresh();

    int openWindows() const { return m_packages.size(); }

signals:
    void logMessage(const QString& line);

private:
    explicit AudioRouter(QObject* parent = nullptr);

    void apply();
    /// 当前该抓谁：有桌面窗口 → 空串（全部）；否则第一个应用窗口的包名。
    QString currentTarget() const;

    QList<QString> m_packages;
    QPointer<ScrcpyConnection> m_conn;
};

#endif // AUDIOROUTER_H
