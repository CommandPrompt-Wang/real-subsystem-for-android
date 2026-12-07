#ifndef PROCESSCLEANUP_H
#define PROCESSCLEANUP_H

#include <QProcess>

namespace ProcessCleanup {

inline void stop(QProcess& process, int timeoutMs = 1000)
{
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(timeoutMs);
    }
}

inline bool waitOrStop(QProcess& process, int timeoutMs)
{
    if (process.waitForFinished(timeoutMs)) {
        return true;
    }
    stop(process);
    return false;
}

} // namespace ProcessCleanup

#endif
