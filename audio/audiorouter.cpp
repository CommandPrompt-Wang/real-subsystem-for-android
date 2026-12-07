#include "audiorouter.h"

#include "appconfig.h"
#include "audioplayer.h"
#include "sessionbus.h"
#include "scrcpy/scrcpyconnection.h"

AudioRouter* AudioRouter::instance()
{
    static AudioRouter router;
    return &router;
}

AudioRouter::AudioRouter(QObject* parent)
    : QObject(parent)
{
}

void AudioRouter::windowOpened(ScrcpyConnection* conn, const QString& package)
{
    if (conn && !m_conn)
    {
        m_conn = conn;
    }
    m_packages.append(package);
    apply();
}

void AudioRouter::windowClosed(const QString& package)
{
    // 移除一个匹配项：桌面窗口（空串）优先匹配空串。
    const int index = m_packages.indexOf(package);
    if (index >= 0)
    {
        m_packages.removeAt(index);
    }
    else if (!m_packages.isEmpty())
    {
        m_packages.removeLast();
    }
    if (m_packages.isEmpty())
    {
        m_conn = nullptr;
    }
    apply();
}

void AudioRouter::reset()
{
    m_packages.clear();
    m_conn = nullptr;
    apply();
}

void AudioRouter::refresh()
{
    apply();
}

QString AudioRouter::currentTarget() const
{
    // 调试开关：强制混合所有音频输出。
    if (AppConfig::forceMixAudio)
    {
        return QString();
    }
    // 只要有一个桌面窗口，就必须抓全部（桌面窗口 = 主屏镜像）。
    for (const QString& package : m_packages)
    {
        if (package.isEmpty())
        {
            return QString();
        }
    }
    return m_packages.isEmpty() ? QString() : m_packages.first();
}

void AudioRouter::apply()
{
    const bool wantAudio = !m_packages.isEmpty();

    ScrcpyConnection* conn = SessionBus::instance()->connection();
    if (!conn)
    {
        conn = m_conn;
    }

    if (conn && conn->hasControlChannel())
    {
        // 先设目标应用，再开采集。服务端在 AUDIO_TARGET 的 UID 变化时会让
        // AudioRawRecorder 立刻重建一次 AudioPolicy（不等下一次开关），
        // 所以桌面窗口关掉、只剩应用窗口时，混音会马上切到该应用。
        conn->setAudioTarget(currentTarget());
        conn->setAudioEnabled(wantAudio);
    }

    AudioPlayer::instance()->setMuted(!wantAudio);

    if (!AppConfig::audioDebugLog)
    {
        return;
    }
    if (wantAudio)
    {
        const QString target = currentTarget();
        emit logMessage(QStringLiteral("[D_AUDIO] 声音共享：开启设备采集（%1 个投屏窗口，目标：%2）")
                            .arg(m_packages.size())
                            .arg(target.isEmpty() ? QStringLiteral("全部应用") : target));
    }
    else
    {
        emit logMessage(QStringLiteral("[D_AUDIO] 声音共享：关闭设备采集（设备恢复本地外放）"));
    }
}
