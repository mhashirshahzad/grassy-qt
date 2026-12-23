#pragma once

#include <QObject>
#include <QProcess>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QElapsedTimer>
#include <QHash>
#include <QVariantMap>
#include <QVariantList>
#include <QtGlobal>

struct ServerMetadata;

class ServerRunner : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString serverName READ serverName NOTIFY serverNameChanged)
    Q_PROPERTY(
        QString serverFolder READ serverFolder WRITE setServerFolder NOTIFY serverFolderChanged)
    Q_PROPERTY(QString consoleText READ consoleText NOTIFY consoleTextChanged)
    Q_PROPERTY(QString consoleHtml READ consoleHtml NOTIFY consoleHtmlChanged)
    Q_PROPERTY(
        QVariantMap themePalette READ themePalette WRITE setThemePalette NOTIFY themePaletteChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool completionBridgeReady READ completionBridgeReady
                   NOTIFY completionBridgeReadyChanged)
    Q_PROPERTY(QStringList commandCompletions READ commandCompletions
                   NOTIFY commandCompletionsChanged)
    Q_PROPERTY(double cpuUsage READ cpuUsage NOTIFY usageChanged)
    Q_PROPERTY(qint64 memoryUsageKb READ memoryUsageKb NOTIFY usageChanged)
    Q_PROPERTY(qint64 memoryLimitKb READ memoryLimitKb NOTIFY limitsChanged)
    Q_PROPERTY(qint64 downloadSpeedBytesPerSec READ downloadSpeedBytesPerSec
                   NOTIFY networkUsageChanged)
    Q_PROPERTY(qint64 uploadSpeedBytesPerSec READ uploadSpeedBytesPerSec
                   NOTIFY networkUsageChanged)
    Q_PROPERTY(bool networkUsageAvailable READ networkUsageAvailable NOTIFY networkUsageChanged)
    Q_PROPERTY(int port READ port NOTIFY portChanged)
    Q_PROPERTY(QVariantList players READ players NOTIFY playersChanged)
    Q_PROPERTY(int cpuCoreCount READ cpuCoreCount CONSTANT)

  public:
    explicit ServerRunner(QObject *parent = nullptr);
    ~ServerRunner() override;

    QString serverName() const;
    QString serverFolder() const;
    QString consoleText() const;
    QString consoleHtml() const;
    QVariantMap themePalette() const;
    bool running() const;
    bool completionBridgeReady() const;
    QStringList commandCompletions() const;
    double cpuUsage() const;
    qint64 memoryUsageKb() const;
    qint64 memoryLimitKb() const;
    qint64 downloadSpeedBytesPerSec() const;
    qint64 uploadSpeedBytesPerSec() const;
    bool networkUsageAvailable() const;
    int port() const;
    QVariantList players() const;
    int cpuCoreCount() const;

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void shutdown();
    Q_INVOKABLE void forceShutdown();
    Q_INVOKABLE void interrupt();
    Q_INVOKABLE void sendCommand(const QString &command);
    Q_INVOKABLE void requestCommandCompletions(const QString &commandLine);
    Q_INVOKABLE bool installPaperCompletionBridge();
    Q_INVOKABLE void refreshPlayers();
    Q_INVOKABLE QString address() const;

  signals:
    void serverFolderChanged();
    void serverNameChanged();
    void consoleTextChanged();
    void consoleHtmlChanged();
    void runningChanged();
    void completionBridgeReadyChanged();
    void commandCompletionsChanged();
    void paperCompletionBridgeInstallRequired();
    void usageChanged();
    void limitsChanged();
    void networkUsageChanged();
    void portChanged();
    void playersChanged();
    void outputReceived(const QString &text);
    void themePaletteChanged();

  private slots:
    void readOutput();
    void processFinished(int exitCode, QProcess::ExitStatus status);
    void processError(QProcess::ProcessError error);
    void updateUsage();

  private:
    enum class ProcessPurpose
    {
        None,
        Installer,
        Server
    };

    void setServerFolder(const QString &serverFolder);
    void setThemePalette(const QVariantMap &themePalette);
    bool startInstaller(const ServerMetadata &metadata);
    bool ensureServerJar(ServerMetadata &metadata);
    void launchServerProcess(const ServerMetadata &metadata);
    void updatePort();
    void appendConsole(const QString &text);
    bool consumeCompletionBridgeLine(const QString &line);
    QString filterCompletionBridgeOutput(const QString &text);
    QString paperBridgePath() const;
    void appendConsoleHtml(const QString &text);
    void updatePlayersFromFiles();
    void updatePlayersFromListOutput(const QString &text);
    void setPlayersOffline();
    void updateNetworkUsage(const QHash<QString, QPair<quint64, quint64>> &counters,
                            bool available);

    QString m_serverFolder;
    QString m_serverName;
    QString m_consoleText;
    QString m_consoleHtml;
    QString m_sessionHeader;
    QVariantMap m_themePalette;
    QString m_playerOutputBuffer;
    QString m_completionOutputBuffer;
    QStringList m_commandCompletions;
    QSet<QString> m_onlinePlayerNames;

    QProcess *m_process = nullptr;
    ProcessPurpose m_processPurpose = ProcessPurpose::None;
    QTimer m_usageTimer;
    double m_cpuUsage = 0.0;
    qint64 m_memoryUsageKb = 0;
    qint64 m_memoryLimitKb = 4 * 1024 * 1024;
    qint64 m_downloadSpeedBytesPerSec = 0;
    qint64 m_uploadSpeedBytesPerSec = 0;
    bool m_networkUsageAvailable = false;
    QHash<QString, QPair<quint64, quint64>> m_previousNetworkCounters;
    QElapsedTimer m_networkSampleTimer;
    bool m_completionBridgeReady = false;
    bool m_paperBridgeInstallPrompted = false;
    quint64 m_nextCompletionRequest = 0;
    quint64 m_activeCompletionRequest = 0;
    int m_port = 0;
    QVariantList m_players;
    quint64 m_previousProcessTicks = 0;
    quint64 m_previousSystemTicks = 0;
};
