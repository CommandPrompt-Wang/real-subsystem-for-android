// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef FILESYSTEMMOUNT_H
#define FILESYSTEMMOUNT_H

#include <QObject>
#include <QString>
#include <QTimer>

class FilesystemMount final : public QObject
{
    Q_OBJECT

public:
    explicit FilesystemMount(QObject* parent = nullptr);
    ~FilesystemMount() override;
    static bool isAvailable();

public slots:
    void refresh();
    void toggleMount();

signals:
    void buttonStateChanged(const QString& label, bool enabled, const QString& mountedSerial);
    void mountSucceeded(const QString& drive, bool rootMount);
    void mountFailed(const QString& reason);

private:
    enum class MountIntent { Automatic, Mount, Unmount };

    struct Options {
        QString path;
        bool root = false;
        bool readOnly = false;
        bool namespaceWrite = true;

        bool operator==(const Options& other) const
        {
            return path == other.path && root == other.root && readOnly == other.readOnly &&
                   namespaceWrite == other.namespaceWrite;
        }

        bool operator!=(const Options& other) const { return !(*this == other); }
    };

    void requestStop();
    void startIfNeeded();
    void pollWorker();
    void updateButton();
    void reportMountFailure(const QString& reason);

    QTimer m_poll;
    QString m_onlineSerial;
    QString m_wantedSerial;
    QString m_drive;
    QString m_activeSerial;
    QString m_attemptedSerial;
    QString m_controlDir;
    quint64 m_proxyBytes = 0;
    Options m_wantedOptions;
    Options m_activeOptions;
    Options m_attemptedOptions;
    MountIntent m_intent = MountIntent::Automatic;
    bool m_autoMount = true;
    bool m_shuttingDown = false;
    bool m_stopping = false;
    bool m_ready = false;
    bool m_numericAlias = false;
    void* m_workerHandle = nullptr;
};

#endif
