#include "serverrunner.hpp"
#include "playerdata.hpp"
#include "../core/serverconfig.hpp"
#include "../core/servermetadata.hpp"
#include "qobject.h"

#include <QDir>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHash>
#include <QSet>
#include <QRegularExpression>
#include <QThread>
#include <QPointer>
#include <QStandardPaths>
#include <QCoreApplication>

#include <algorithm>

#ifdef Q_OS_UNIX
#include <signal.h>
#include <unistd.h>
#endif

#ifdef Q_OS_LINUX
#include <sys/prctl.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#endif

namespace
{
QString paletteColor(const QVariantMap &palette, const QString &key, const QString &fallback)
{
    return palette.value(key, fallback).toString();
}

QString highlightLogKeywords(const QString &escapedText, const QVariantMap &palette)
{

    static const QRegularExpression keywords(
        QStringLiteral(
            R"(\b(warning|warn|info|error|exception|fatal|failed|failure|crash|crashed|exited|stopped|done|started|online|java|jar|nogui|running|download|downloaded|downloading|patch|patched|patching)\b)"
            R"(|(-Xms|-Xmx))"),
        QRegularExpression::CaseInsensitiveOption);

    QString highlighted;
    qsizetype start = 0;
    const auto matches = keywords.globalMatch(escapedText);

    auto match = matches;
    while (match.hasNext())
    {
        const auto current = match.next();
        highlighted += escapedText.mid(start, current.capturedStart() - start);

        const QString keyword = current.captured(1).toLower();
        QString color;

        if (keyword == "warning" || keyword == "warn")
            color = paletteColor(palette, QStringLiteral("warning"), QString());
        else if (keyword == "info")
            color = paletteColor(palette, QStringLiteral("info"), QString());
        else if (keyword == "error" || keyword == "exception" || keyword == "fatal" ||
                 keyword == "failed" || keyword == "failure" || keyword == "crash" ||
                 keyword == "crashed" || keyword == "exited" || keyword == "stopped")
            color = paletteColor(palette, QStringLiteral("failure"), QString());
        else if (keyword == "java" || keyword == "jar" || keyword == "-xms" || keyword == "-xmx")
            color = paletteColor(palette, QStringLiteral("accent"), QString());
        else if (keyword == "nogui")
            color = paletteColor(palette, QStringLiteral("warning"), QString());
        else if (keyword == "running")
            color = paletteColor(palette, QStringLiteral("success"), QString());
        else if (keyword == "download" || keyword == "downloaded" || keyword == "downloading")
            color = paletteColor(palette, QStringLiteral("info"), QString());
        else if (keyword == "patch" || keyword == "patched" || keyword == "patching")
            color = paletteColor(palette, QStringLiteral("accent"), QString());
        else
            color = paletteColor(palette, QStringLiteral("text"), QString());

        highlighted += QStringLiteral("<font color=\"%1\">%2</font>")
                           .arg(color, current.captured().toHtmlEscaped());
        start = current.capturedEnd();
    }

    highlighted += escapedText.mid(start);
    return highlighted;
}

QString ansiToHtml(const QString &text, const QVariantMap &palette)
{
    QString html;
    QString color = paletteColor(palette, QStringLiteral("text"), QString());
    qsizetype start = 0;
    static const QRegularExpression ansi(
        QStringLiteral("\x1b\\[([0-9;]*)m|\\x{00A7}([0-9A-FK-ORa-fk-or])"));

    const auto matches = ansi.globalMatch(text);
    auto match = matches;
    while (match.hasNext())
    {
        const auto current = match.next();
        html += highlightLogKeywords(
                    text.mid(start, current.capturedStart() - start).toHtmlEscaped(), palette)
                    .replace('\n', QStringLiteral("<br>"));

        QStringList codes;
        if (current.captured(1).isEmpty())
            codes.append(current.captured(2));
        else
            codes = current.captured(1).split(';', Qt::SkipEmptyParts);

        for (const QString &code : codes)
        {
            if (code == "0" || code.compare("r", Qt::CaseInsensitive) == 0)
                color = paletteColor(palette, QStringLiteral("text"), QString());
            else if (code == "30")
                color = paletteColor(palette, QStringLiteral("background"), QString());
            else if (code == "31")
                color = paletteColor(palette, QStringLiteral("failure"), QString());
            else if (code == "32")
                color = paletteColor(palette, QStringLiteral("success"), QString());
            else if (code == "33")
                color = paletteColor(palette, QStringLiteral("warning"), QString());
            else if (code == "34")
                color = paletteColor(palette, QStringLiteral("info"), QString());
            else if (code == "35")
                color = paletteColor(palette, QStringLiteral("accent"), QString());
            else if (code == "36")
                color = paletteColor(palette, QStringLiteral("info"), QString());
            else if (code == "37")
                color = paletteColor(palette, QStringLiteral("textBright"), QString());
            else if (code == "39")
                color = paletteColor(palette, QStringLiteral("text"), QString());
            else if (code == "90")
                color = paletteColor(palette, QStringLiteral("subtext2"), QString());
            else if (code == "91")
                color = paletteColor(palette, QStringLiteral("failureHover"), QString());
            else if (code == "92")
                color = paletteColor(palette, QStringLiteral("successHover"), QString());
            else if (code == "93")
                color = paletteColor(palette, QStringLiteral("warningHover"), QString());
            else if (code == "94")
                color = paletteColor(palette, QStringLiteral("infoHover"), QString());
            else if (code == "95")
                color = paletteColor(palette, QStringLiteral("accentHover"), QString());
            else if (code == "96")
                color = paletteColor(palette, QStringLiteral("infoHover"), QString());
            else if (code == "97")
                color = paletteColor(palette, QStringLiteral("textBright"), QString());
            else if (code.compare("a", Qt::CaseInsensitive) == 0)
                color = paletteColor(palette, QStringLiteral("info"), QString());
            else if (code.compare("b", Qt::CaseInsensitive) == 0)
                color = paletteColor(palette, QStringLiteral("accent"), QString());
            else if (code.compare("c", Qt::CaseInsensitive) == 0)
                color = paletteColor(palette, QStringLiteral("failure"), QString());
            else if (code.compare("d", Qt::CaseInsensitive) == 0)
                color = paletteColor(palette, QStringLiteral("accentHover"), QString());
            else if (code.compare("e", Qt::CaseInsensitive) == 0)
                color = paletteColor(palette, QStringLiteral("warningHover"), QString());
            else if (code.compare("f", Qt::CaseInsensitive) == 0)
                color = paletteColor(palette, QStringLiteral("textBright"), QString());
        }

        start = current.capturedEnd();
    }

    html += highlightLogKeywords(text.mid(start).toHtmlEscaped(), palette)
                .replace('\n', QStringLiteral("<br>"));

    return QStringLiteral("<font color=\"%1\">%2</font>").arg(color, html);
}

qint64 javaMemoryLimitKb(const QString &command)
{
    static const QRegularExpression memoryOption(QStringLiteral(R"(-Xmx(\d+)([kKmMgGtT]?))"));
    auto matches = memoryOption.globalMatch(command);
    QRegularExpressionMatch match;
    while (matches.hasNext())
        match = matches.next();
    if (!match.hasMatch())
        return 4 * 1024 * 1024;

    bool ok = false;
    const qint64 amount = match.captured(1).toLongLong(&ok);
    if (!ok || amount <= 0)
        return 4 * 1024 * 1024;

    const QString unit = match.captured(2).toLower();
    if (unit == "t")
        return amount * 1024 * 1024 * 1024;
    if (unit == "g")
        return amount * 1024 * 1024;
    if (unit == "m")
        return amount * 1024;
    if (unit == "k")
        return amount;

    // A unitless -Xmx value is specified in bytes.
    return qMax<qint64>(1, amount / 1024);
}

#ifdef Q_OS_WIN
bool terminateProcessTree(qint64 processId)
{
    const QString taskkill = QStandardPaths::findExecutable(QStringLiteral("taskkill"));
    return processId > 0 && !taskkill.isEmpty() &&
           QProcess::startDetached(taskkill,
                                   {QStringLiteral("/PID"), QString::number(processId),
                                    QStringLiteral("/T"), QStringLiteral("/F")});
}
#endif

} // namespace

ServerRunner::ServerRunner(QObject *parent) : QObject(parent), m_process(new QProcess(this))
{
    m_process->setProcessChannelMode(QProcess::MergedChannels);
#ifdef Q_OS_UNIX
    m_process->setChildProcessModifier(
        []
        {
            setpgid(0, 0);
#ifdef Q_OS_LINUX
            prctl(PR_SET_PDEATHSIG, SIGTERM);
#endif
        });
#endif
    connect(m_process, &QProcess::readyRead, this, &ServerRunner::readOutput);
    connect(m_process, &QProcess::stateChanged, this,
            [this](QProcess::ProcessState) { emit runningChanged(); });
    connect(m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            &ServerRunner::processFinished);
    connect(m_process, &QProcess::errorOccurred, this, &ServerRunner::processError);
    m_usageTimer.setInterval(1000);
    connect(&m_usageTimer, &QTimer::timeout, this, &ServerRunner::updateUsage);
}

ServerRunner::~ServerRunner()
{
    if (running())
    {
        sendCommand("stop");
        if (!m_process->waitForFinished(500))
        {
            forceShutdown();
        }
    }
}

QString ServerRunner::serverName() const { return m_serverName; }

QString ServerRunner::serverFolder() const { return m_serverFolder; }

QString ServerRunner::consoleText() const { return m_consoleText; }

QString ServerRunner::consoleHtml() const { return m_consoleHtml; }

QVariantMap ServerRunner::themePalette() const { return m_themePalette; }

void ServerRunner::setThemePalette(const QVariantMap &themePalette)
{
    if (m_themePalette == themePalette)
        return;

    m_themePalette = themePalette;
    m_consoleHtml = ansiToHtml(m_consoleText, m_themePalette);
    emit themePaletteChanged();
    emit consoleHtmlChanged();
}

bool ServerRunner::running() const { return m_process->state() != QProcess::NotRunning; }

double ServerRunner::cpuUsage() const { return m_cpuUsage; }

qint64 ServerRunner::memoryUsageKb() const { return m_memoryUsageKb; }

qint64 ServerRunner::memoryLimitKb() const { return m_memoryLimitKb; }

int ServerRunner::port() const { return m_port; }

QVariantList ServerRunner::players() const { return m_players; }

int ServerRunner::cpuCoreCount() const { return qMax(1, QThread::idealThreadCount()); }

void ServerRunner::setServerFolder(const QString &serverFolder)
{
    if (m_serverFolder == serverFolder)
        return;

    m_serverFolder = serverFolder;
    m_serverName = QFileInfo(serverFolder).fileName();
    updatePort();
    emit serverFolderChanged();
}

void ServerRunner::updatePort()
{
    const int port = m_serverFolder.isEmpty() ? 0 : serverPort(m_serverFolder);
    if (m_port == port)
        return;

    m_port = port;
    emit portChanged();
}

QString ServerRunner::address() const
{
    if (m_port == 0)
        return {};

    return QStringLiteral("127.0.0.1:%1").arg(m_port);
}

bool ServerRunner::startInstaller(const ServerMetadata &metadata)
{
    const QString type = metadata.type.toLower();
    QStringList arguments{QStringLiteral("-jar")};
    QString installerFile;
    if (type == QStringLiteral("forge"))
    {
        installerFile = QStringLiteral("forge-installer.jar");
        arguments << installerFile << QStringLiteral("--installServer");
    }
    else if (type == QStringLiteral("fabric"))
    {
        installerFile = QStringLiteral("fabric-installer.jar");
        arguments << installerFile << QStringLiteral("server") << QStringLiteral("-mcversion")
                  << metadata.minecraftVersion << QStringLiteral("-loader")
                  << metadata.loaderVersion << QStringLiteral("-downloadMinecraft");
    }
    else
    {
        appendConsole(
            QStringLiteral("Error: unsupported installer type '%1'\n").arg(metadata.type));
        return false;
    }

    if (!QFileInfo::exists(QDir(m_serverFolder).filePath(installerFile)))
    {
        appendConsole(QStringLiteral("Error: %1 not found\n").arg(installerFile));
        return false;
    }

    m_processPurpose = ProcessPurpose::Installer;
    appendConsole(QStringLiteral("Installing %1 server...\n").arg(metadata.type));
    appendConsole(QStringLiteral("Running %1 %2\n")
                      .arg(metadata.javaBinary, arguments.join(QLatin1Char(' '))));
    m_process->start(metadata.javaBinary, arguments);
    emit runningChanged();
    return true;
}

bool ServerRunner::ensureServerJar(ServerMetadata &metadata)
{
    QDir serverDirectory(m_serverFolder);
    const QString destination = serverDirectory.filePath(metadata.jar);
    if (QFileInfo::exists(destination))
        return true;

    QStringList candidates = serverDirectory.entryList({QStringLiteral("minecraft_server*.jar"),
                                                        QStringLiteral("fabric-server-launch.jar"),
                                                        QStringLiteral("*.jar")},
                                                       QDir::Files, QDir::Name);
    candidates.removeAll(QStringLiteral("forge-installer.jar"));
    candidates.removeAll(QStringLiteral("fabric-installer.jar"));
    if (candidates.isEmpty())
        return false;

    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const QString &left, const QString &right)
                     {
                         const auto rank = [](const QString &name)
                         {
                             if (name.startsWith(QStringLiteral("minecraft_server")))
                                 return 0;
                             if (name == QStringLiteral("fabric-server-launch.jar"))
                                 return 1;
                             return 2;
                         };
                         return rank(left) < rank(right);
                     });

    if (!serverDirectory.rename(candidates.constFirst(), metadata.jar))
        return false;
    return writeServerMetadata(m_serverFolder, metadata);
}

void ServerRunner::launchServerProcess(const ServerMetadata &metadata)
{
    const QString argsFile = QDir(m_serverFolder).filePath(metadata.argsFile);
    const bool useArgsFile = !metadata.argsFile.isEmpty() && QFileInfo::exists(argsFile);

    ServerMetadata configured = metadata;
    if (!metadata.argsFile.isEmpty() && !useArgsFile)
    {
        appendConsole(QStringLiteral("Error: JVM arguments file not found: %1\n").arg(argsFile));
        m_processPurpose = ProcessPurpose::None;
        emit runningChanged();
        return;
    }
    if (metadata.argsFile.isEmpty() && !ensureServerJar(configured))
    {
        appendConsole(
            QStringLiteral("Error: could not find a server JAR in %1\n").arg(m_serverFolder));
        m_processPurpose = ProcessPurpose::None;
        emit runningChanged();
        return;
    }

    QStringList arguments = configured.jvmArguments;
    if (useArgsFile)
    {
        arguments.append(QStringLiteral("@%1").arg(metadata.argsFile));
    }
    else
    {
        arguments.prepend(QStringLiteral("-Xmx%1").arg(metadata.maximumMemory));
        arguments.prepend(QStringLiteral("-Xms%1").arg(metadata.minimumMemory));
        arguments << QStringLiteral("-jar") << QDir(m_serverFolder).filePath(configured.jar);
    }
    arguments.append(metadata.serverArguments);

    const QString scriptPath =
        QFileInfo(QDir(m_serverFolder).filePath(QStringLiteral("grassy-meta.lua")))
            .absoluteFilePath();
    if (!QFileInfo::exists(scriptPath))
    {
        appendConsole("Error: grassy-meta.lua not found\n");
        m_processPurpose = ProcessPurpose::None;
        emit runningChanged();
        return;
    }

    m_sessionHeader = QStringLiteral("Starting server with grassy-meta.lua\n\n");
    m_consoleText = m_sessionHeader;
    m_consoleHtml = ansiToHtml(m_sessionHeader, m_themePalette);
    emit consoleTextChanged();
    emit consoleHtmlChanged();

    static const QRegularExpression explicitMemoryOption(QStringLiteral(R"(-Xmx\d+[kKmMgGtT]?)"));
    const QString commandArguments = arguments.join(QLatin1Char(' '));
    const qint64 memoryLimitKb =
        explicitMemoryOption.match(commandArguments).hasMatch()
            ? javaMemoryLimitKb(commandArguments)
            : javaMemoryLimitKb(QStringLiteral("-Xmx%1").arg(metadata.maximumMemory));
    if (m_memoryLimitKb != memoryLimitKb)
    {
        m_memoryLimitKb = memoryLimitKb;
        emit limitsChanged();
    }

    m_processPurpose = ProcessPurpose::Server;
    const QString grassyExecutable = QCoreApplication::applicationFilePath();
    appendConsole(QStringLiteral("Running embedded Lua launcher: %1 --run-lua %2\n")
                      .arg(grassyExecutable, scriptPath));
    m_process->start(grassyExecutable, {QStringLiteral("--run-lua"), scriptPath});
    m_usageTimer.start();
    emit runningChanged();
}

void ServerRunner::start()
{
    if (running())
        return;

    m_sessionHeader.clear();
    m_consoleText.clear();
    m_consoleHtml.clear();
    m_players.clear();
    m_playerOutputBuffer.clear();
    m_onlinePlayerNames.clear();
    m_previousProcessTicks = 0;
    m_previousSystemTicks = 0;
    m_cpuUsage = 0.0;
    m_memoryUsageKb = 0;
    emit consoleTextChanged();
    emit consoleHtmlChanged();
    emit playersChanged();
    emit usageChanged();
    updatePlayersFromFiles();

    // the port may have been edited in server.properties while the window was open
    updatePort();

    if (m_serverFolder.isEmpty())
    {
        appendConsole("Error: no server folder configured\n");
        return;
    }

    // eula.txt is auto created but this is just in case
    if (!ensureEulaAccepted(m_serverFolder))
    {
        appendConsole("Error: unable to create or update eula.txt\n");
        return;
    }

    m_process->setWorkingDirectory(m_serverFolder);
    m_processPurpose = ProcessPurpose::None;
    ServerMetadata metadata = readServerMetadata(m_serverFolder);
    if (!metadata.error.isEmpty())
    {
        appendConsole(QStringLiteral("Error: %1\n").arg(metadata.error));
        return;
    }

    if (!writeServerMetadata(m_serverFolder, metadata))
    {
        appendConsole("Error: unable to write grassy-meta.lua\n");
        return;
    }

    const qint64 memoryLimitKb =
        javaMemoryLimitKb(QStringLiteral("-Xmx%1").arg(metadata.maximumMemory));
    if (m_memoryLimitKb != memoryLimitKb)
    {
        m_memoryLimitKb = memoryLimitKb;
        emit limitsChanged();
    }

    if (metadata.installed)
        launchServerProcess(metadata);
    else
        startInstaller(metadata);
}

void ServerRunner::stop()
{
    if (!running())
    {
        appendConsole("No server running\n");
        return;
    }

    if (m_processPurpose == ProcessPurpose::Installer)
    {
        appendConsole("Stopping server installer...\n");
        m_process->terminate();
        return;
    }

    sendCommand("stop");
}

void ServerRunner::shutdown()
{
    if (!running())
        return;

    if (m_processPurpose == ProcessPurpose::Installer)
    {
        m_process->terminate();
        return;
    }

    sendCommand("stop");

    const qint64 processId = m_process->processId();
    QPointer<ServerRunner> self(this);
    QTimer::singleShot(3500, this,
                       [self, processId]()
                       {
        if (!self || !self->running())
            return;
#ifdef Q_OS_UNIX
        if (processId > 0)
            ::kill(-static_cast<pid_t>(processId), SIGTERM);
        else
            self->m_process->terminate();
#elif defined(Q_OS_WIN)
        if (!terminateProcessTree(processId))
            self->m_process->terminate();
#else
        self->m_process->terminate();
#endif
                           QTimer::singleShot(2000, self,
                                              [self, processId]()
                                              {
            if (!self || !self->running())
                return;
#ifdef Q_OS_UNIX
            if (processId > 0)
                                                      ::kill(-static_cast<pid_t>(processId),
                                                             SIGKILL);
            else
                self->m_process->kill();
#elif defined(Q_OS_WIN)
            if (!terminateProcessTree(processId))
                self->m_process->kill();
#else
            self->m_process->kill();
#endif
            self->m_usageTimer.stop();
            self->m_cpuUsage = 0.0;
            self->m_memoryUsageKb = 0;
            emit self->usageChanged();
        });
    });
}

void ServerRunner::forceShutdown()
{
    if (!running())
        return;

#ifdef Q_OS_UNIX
    const qint64 processId = m_process->processId();
    if (processId > 0)
        ::kill(-static_cast<pid_t>(processId), SIGKILL);
    else
        m_process->kill();
#elif defined(Q_OS_WIN)
    if (!terminateProcessTree(m_process->processId()))
        m_process->kill();
#else
    m_process->kill();
#endif

    m_usageTimer.stop();
    m_cpuUsage = 0.0;
    m_memoryUsageKb = 0;
    emit usageChanged();
}

void ServerRunner::interrupt()
{
    if (!running())
        return;

#ifdef Q_OS_UNIX
    ::kill(-static_cast<pid_t>(m_process->processId()), SIGINT);
#elif defined(Q_OS_WIN)
    if (!terminateProcessTree(m_process->processId()))
        m_process->terminate();
#else
    m_process->terminate();
#endif
}

void ServerRunner::sendCommand(const QString &command)
{
    if (!running() || command.trimmed().isEmpty())
        return;

    m_process->write(command.toUtf8() + '\n');
}

void ServerRunner::refreshPlayers()
{
    updatePlayersFromFiles();
    if (running())
    {
        sendCommand(QStringLiteral("save-all flush"));
        sendCommand(QStringLiteral("list"));
    }
}

void ServerRunner::readOutput()
{
    const QString text = QString::fromUtf8(m_process->readAll());
    if (text.isEmpty())
        return;

    updatePlayersFromListOutput(text);
    appendConsole(text);
    emit outputReceived(text);
}

void ServerRunner::updatePlayersFromListOutput(const QString &text)
{
    static const QRegularExpression listLine(
        QStringLiteral(R"(There are \d+ of a max of \d+ players online:\s*(.*)$)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression saveComplete(QStringLiteral(R"(Saved the game\b)"),
                                                 QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression refreshEvent(
        QStringLiteral(R"(\b(?:joined the game|left the game|disconnected|system ?chat)\b)"),
        QRegularExpression::CaseInsensitiveOption);

    m_playerOutputBuffer += text;
    const QStringList lines = m_playerOutputBuffer.split(QLatin1Char('\n'));
    m_playerOutputBuffer = lines.constLast();
    if (m_playerOutputBuffer.size() > 8192)
        m_playerOutputBuffer.clear();

    bool refreshRequested = false;
    for (qsizetype index = 0; index + 1 < lines.size(); ++index)
    {
        const QString &line = lines.at(index);
        if (saveComplete.match(line).hasMatch())
        {
            updatePlayersFromFiles();
            continue;
        }

        const auto match = listLine.match(line);
        if (!match.hasMatch())
        {
            refreshRequested |= refreshEvent.match(line).hasMatch();
            continue;
        }

        QSet<QString> onlineNames;
        const QString playerList = match.captured(1).trimmed();
        if (!playerList.isEmpty())
        {
            for (const QString &name : playerList.split(QLatin1Char(','), Qt::SkipEmptyParts))
            {
                const QString normalizedName = name.trimmed().toCaseFolded();
                if (!normalizedName.isEmpty())
                    onlineNames.insert(normalizedName);
            }
        }

        if (onlineNames != m_onlinePlayerNames)
            m_onlinePlayerNames = onlineNames;
        updatePlayersFromFiles();
    }
    if (refreshRequested)
    {
        updatePlayersFromFiles();
        sendCommand(QStringLiteral("list"));
    }
}

void ServerRunner::appendConsole(const QString &text)
{
    static const QRegularExpression clearScreen(QStringLiteral("\x1b\\[(?:2J|3J|H|[0-9;]+H)|\x0c"));

    QString remaining = text;
    qsizetype matchOffset = 0;
    auto matches = clearScreen.globalMatch(text);
    while (matches.hasNext())
    {
        const auto match = matches.next();
        const QString before = text.mid(matchOffset, match.capturedStart() - matchOffset);
        m_consoleText += before;
        m_consoleHtml += ansiToHtml(before, m_themePalette);

        m_consoleText = m_sessionHeader;
        m_consoleHtml = ansiToHtml(m_sessionHeader, m_themePalette);
        matchOffset = match.capturedEnd();
    }

    remaining = text.mid(matchOffset);
    m_consoleText += remaining;
    m_consoleHtml += ansiToHtml(remaining, m_themePalette);

    constexpr qsizetype maxConsoleChars = 400'000;
    if (m_consoleText.size() > maxConsoleChars)
    {
        const qsizetype cutIndex =
            m_consoleText.indexOf(QLatin1Char('\n'), m_consoleText.size() - maxConsoleChars / 2);
        if (cutIndex > 0)
        {
            m_consoleText = m_sessionHeader + m_consoleText.mid(cutIndex + 1);
            m_consoleHtml = ansiToHtml(m_consoleText, m_themePalette);
        }
    }

    emit consoleTextChanged();
    emit consoleHtmlChanged();
}

void ServerRunner::updatePlayersFromFiles()
{
    if (m_serverFolder.isEmpty())
        return;

    QHash<QString, QString> names;
    QFile opsFile(QDir(m_serverFolder).filePath(QStringLiteral("ops.json")));
    if (opsFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        const QJsonDocument document = QJsonDocument::fromJson(opsFile.readAll());
        if (document.isArray())
        {
            for (const QJsonValue &value : document.array())
            {
                const QJsonObject player = value.toObject();
                const QString uuid = player.value(QStringLiteral("uuid"))
                                         .toString()
                                         .remove(QLatin1Char('-'))
                                         .toLower();
                if (!uuid.isEmpty())
                    names.insert(uuid, player.value(QStringLiteral("name")).toString());
            }
        }
    }

    QFile userCacheFile(QDir(m_serverFolder).filePath(QStringLiteral("usercache.json")));
    if (userCacheFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        const QJsonDocument document = QJsonDocument::fromJson(userCacheFile.readAll());
        if (document.isArray())
        {
            for (const QJsonValue &value : document.array())
            {
                const QJsonObject player = value.toObject();
                const QString uuid = player.value(QStringLiteral("uuid"))
                                         .toString()
                                         .remove(QLatin1Char('-'))
                                         .toLower();
                if (!uuid.isEmpty())
                    names.insert(uuid, player.value(QStringLiteral("name")).toString());
            }
        }
    }

    QSet<QString> playerDataUuids;
    QHash<QString, QVariantList> inventories;
    QHash<QString, QDateTime> playerDataModifiedTimes;
    const auto collectPlayerData =
        [&playerDataUuids, &inventories, &playerDataModifiedTimes](const QString &worldFolder)
    {
        const QStringList relativeDirectories{QStringLiteral("playerdata"),
                                               QStringLiteral("players/data")};
        for (const QString &relativeDirectory : relativeDirectories)
        {
            const QDir playerDataDirectory(QDir(worldFolder).filePath(relativeDirectory));
            const QStringList files = playerDataDirectory.entryList({QStringLiteral("*.dat")},
                                                                    QDir::Files | QDir::Readable);
            for (const QString &file : files)
            {
                const QFileInfo fileInfo(playerDataDirectory.filePath(file));
                const QString uuid = fileInfo.completeBaseName().remove(QLatin1Char('-')).toLower();
                if (!QRegularExpression(QStringLiteral("^[0-9a-f]{32}$")).match(uuid).hasMatch())
                    continue;

                playerDataUuids.insert(uuid);
                const QDateTime modified = fileInfo.lastModified();
                if (!playerDataModifiedTimes.contains(uuid) ||
                    modified > playerDataModifiedTimes.value(uuid))
                {
                    playerDataModifiedTimes.insert(uuid, modified);
                    inventories.insert(uuid, readPlayerInventory(fileInfo.filePath()));
                }
            }
        }
    };

    QString worldName = readServerProperty(m_serverFolder, QStringLiteral("level-name")).trimmed();
    if (worldName.isEmpty())
        worldName = QStringLiteral("world");
    collectPlayerData(QDir(m_serverFolder).filePath(worldName));

    QVariantList updated;
    QSet<QString> uuids = playerDataUuids;
    for (auto it = names.cbegin(); it != names.cend(); ++it)
        uuids.insert(it.key());

    QStringList orderedUuids = uuids.values();
    orderedUuids.sort();
    for (const QString &uuid : orderedUuids)
    {
        updated.append(
            QVariantMap{{QStringLiteral("name"), names.value(uuid, uuid)},
                                   {QStringLiteral("uuid"), uuid},
                                   {QStringLiteral("online"),
                         m_onlinePlayerNames.contains(names.value(uuid, uuid).toCaseFolded())},
                                   {QStringLiteral("inventory"), inventories.value(uuid)}});
    }

    if (updated != m_players)
    {
        m_players = updated;
        emit playersChanged();
    }
}

void ServerRunner::setPlayersOffline()
{
    m_onlinePlayerNames.clear();
    m_playerOutputBuffer.clear();
    bool changed = false;
    for (QVariant &player : m_players)
    {
        QVariantMap entry = player.toMap();
        if (entry.value(QStringLiteral("online")).toBool())
        {
            entry.insert(QStringLiteral("online"), false);
            player = entry;
            changed = true;
        }
    }

    if (changed)
        emit playersChanged();
}

// DEPRECATED: use appendConsole instead
// void ServerRunner::appendConsoleHtml(const QString &text)
// {
//     m_consoleHtml += ansiToHtml(text);
//     emit consoleHtmlChanged();
// }

void ServerRunner::processFinished(int exitCode, QProcess::ExitStatus status)
{
    if (m_processPurpose == ProcessPurpose::Installer)
    {
        m_processPurpose = ProcessPurpose::None;
        if (status != QProcess::NormalExit || exitCode != 0)
        {
            appendConsole(
                QStringLiteral("\nServer installer failed (exit code %1)\n").arg(exitCode));
            setPlayersOffline();
            emit runningChanged();
            m_usageTimer.stop();
            m_cpuUsage = 0.0;
            m_memoryUsageKb = 0;
            emit usageChanged();
            return;
        }

        ServerMetadata metadata = readServerMetadata(m_serverFolder);
        if (!metadata.error.isEmpty())
        {
            appendConsole(QStringLiteral("Error: %1\n").arg(metadata.error));
            return;
        }

        metadata.installed = true;
        metadata.installedAt = QDateTime::currentDateTime().toString(Qt::ISODate);
        if (metadata.type.compare(QStringLiteral("forge"), Qt::CaseInsensitive) == 0)
        {
#ifdef Q_OS_WIN
            const QString argumentsFile = QStringLiteral("win_args.txt");
#else
            const QString argumentsFile = QStringLiteral("unix_args.txt");
#endif
            metadata.argsFile =
                QStringLiteral("libraries/net/minecraftforge/forge/%1-%2/%3")
                    .arg(metadata.minecraftVersion, metadata.loaderVersion, argumentsFile);
        }
        if (!writeServerMetadata(m_serverFolder, metadata))
        {
            appendConsole("Error: could not update grassy-meta.lua after installation\n");
            emit runningChanged();
            return;
        }

        launchServerProcess(metadata);
        return;
    }

    m_processPurpose = ProcessPurpose::None;
    const QString reason =
        status == QProcess::CrashExit ? QStringLiteral("crashed") : QStringLiteral("stopped");
    appendConsole(QString("\nServer %1 (exit code %2)\n").arg(reason).arg(exitCode));
    setPlayersOffline();
    emit runningChanged();
    m_usageTimer.stop();
    m_cpuUsage = 0.0;
    m_memoryUsageKb = 0;
    emit usageChanged();
}

void ServerRunner::processError(QProcess::ProcessError error)
{
    appendConsole("\nProcess error: " + m_process->errorString() + "\n");
    if (error == QProcess::FailedToStart)
    {
        m_processPurpose = ProcessPurpose::None;
        setPlayersOffline();
        m_usageTimer.stop();
    }
    emit runningChanged();
}

void ServerRunner::updateUsage()
{
#ifdef Q_OS_LINUX
    if (!running())
        return;

    QFile systemStat(QStringLiteral("/proc/stat"));
    if (!systemStat.open(QIODevice::ReadOnly))
        return;

    const QList<QByteArray> systemFields = systemStat.readLine().simplified().split(' ');
    if (systemFields.size() <= 4)
        return;

    bool systemOk = false;
    quint64 systemTicks = 0;
    for (int i = 1; i < systemFields.size(); ++i)
        systemTicks += systemFields[i].toULongLong(&systemOk);

    const qint64 launcherPid = m_process->processId();
    qint64 launcherProcessGroup = launcherPid;
    QFile launcherStat(QStringLiteral("/proc/%1/stat").arg(launcherPid));
    if (launcherStat.open(QIODevice::ReadOnly))
    {
        const QByteArray contents = launcherStat.readAll();
        const qsizetype closeName = contents.lastIndexOf(')');
        if (closeName >= 0)
        {
            const QList<QByteArray> fields = contents.mid(closeName + 2).simplified().split(' ');
            bool groupOk = false;
            if (fields.size() > 2)
            {
                const qint64 processGroup = fields[2].toLongLong(&groupOk);
                if (groupOk)
                    launcherProcessGroup = processGroup;
            }
        }
    }

    quint64 processTicks = 0;
    qint64 memoryUsageKb = 0;
    struct ProcessInfo
    {
        qint64 pid;
        qint64 parentPid;
        qint64 processGroup;
        quint64 ticks;
        qint64 memoryKb;
    };
    QList<ProcessInfo> processInfo;
    QHash<qint64, qint64> parentByPid;
    QDir proc(QStringLiteral("/proc"));
    const QFileInfoList processes =
        proc.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);

    for (const QFileInfo &entry : processes)
    {
        bool pidOk = false;
        const qint64 pid = entry.fileName().toLongLong(&pidOk);
        if (!pidOk)
            continue;

        QFile stat(entry.filePath() + QStringLiteral("/stat"));
        if (!stat.open(QIODevice::ReadOnly))
            continue;

        const QByteArray contents = stat.readAll();
        const qsizetype closeName = contents.lastIndexOf(')');
        if (closeName < 0)
            continue;

        const QList<QByteArray> fields = contents.mid(closeName + 2).simplified().split(' ');
        if (fields.size() <= 14)
            continue;

        bool parentOk = false;
        const qint64 parentPid = fields[1].toLongLong(&parentOk);
        bool groupOk = false;
        const qint64 processGroup = fields[2].toLongLong(&groupOk);
        if (!parentOk || !groupOk)
            continue;

        bool userTicksOk = false;
        bool systemTicksOk = false;
        const quint64 userTicks = fields[11].toULongLong(&userTicksOk);
        const quint64 systemTicks = fields[12].toULongLong(&systemTicksOk);
        if (!userTicksOk || !systemTicksOk)
            continue;

        qint64 processMemoryKb = 0;
        QFile status(entry.filePath() + QStringLiteral("/status"));
        if (status.open(QIODevice::ReadOnly))
        {
            while (!status.atEnd())
            {
                const QByteArray line = status.readLine();
                if (!line.startsWith("VmRSS:"))
                    continue;
                const QList<QByteArray> memoryFields = line.simplified().split(' ');
                if (memoryFields.size() > 1)
                    processMemoryKb = memoryFields[1].toLongLong();
                break;
            }
        }
        if (processMemoryKb == 0)
        {
            QFile statm(entry.filePath() + QStringLiteral("/statm"));
            if (statm.open(QIODevice::ReadOnly))
            {
                const QList<QByteArray> memoryFields = statm.readAll().simplified().split(' ');
                bool residentOk = false;
                const quint64 residentPages =
                    memoryFields.size() > 1 ? memoryFields[1].toULongLong(&residentOk) : 0;
                if (residentOk)
                    processMemoryKb =
                        static_cast<qint64>((residentPages * ::sysconf(_SC_PAGESIZE)) / 1024);
            }
        }

        processInfo.append(
            {pid, parentPid, processGroup, userTicks + systemTicks, processMemoryKb});
        parentByPid.insert(pid, parentPid);
    }

    for (const ProcessInfo &process : processInfo)
    {
        bool belongsToLauncher = process.processGroup == launcherProcessGroup;
        qint64 parentPid = process.parentPid;
        for (int depth = 0; !belongsToLauncher && depth < 64; ++depth)
        {
            if (parentPid == launcherPid)
            {
                belongsToLauncher = true;
                break;
            }
            if (!parentByPid.contains(parentPid) || parentPid == parentByPid.value(parentPid))
                break;
            parentPid = parentByPid.value(parentPid);
        }

        if (belongsToLauncher)
        {
            processTicks += process.ticks;
            memoryUsageKb += process.memoryKb;
        }
    }

    if (systemOk && m_previousSystemTicks > 0 && systemTicks > m_previousSystemTicks)
    {
        const double deltaProcess = processTicks - m_previousProcessTicks;
        const double deltaSystem = systemTicks - m_previousSystemTicks;
        m_cpuUsage = (deltaProcess / deltaSystem) * 100.0;
    }
    m_previousProcessTicks = processTicks;
    m_previousSystemTicks = systemTicks;
    m_memoryUsageKb = memoryUsageKb;
    emit usageChanged();
#elif defined(Q_OS_WIN)
    if (!running())
        return;

    const qint64 launcherPid = m_process->processId();
    if (launcherPid <= 0)
        return;

    struct ProcessInfo
    {
        DWORD pid;
        DWORD parentPid;
    };

    QList<ProcessInfo> processes;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return;

    PROCESSENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    if (Process32First(snapshot, &entry))
    {
        do
        {
            processes.append({entry.th32ProcessID, entry.th32ParentProcessID});
        } while (Process32Next(snapshot, &entry));
    }
    CloseHandle(snapshot);

    QSet<DWORD> serverPids{static_cast<DWORD>(launcherPid)};
    bool changed = true;
    while (changed)
    {
        changed = false;
        for (const ProcessInfo &process : processes)
        {
            if (serverPids.contains(process.parentPid) && !serverPids.contains(process.pid))
            {
                serverPids.insert(process.pid);
                changed = true;
            }
        }
    }

    quint64 processTicks = 0;
    qint64 memoryUsageKb = 0;
    for (const DWORD pid : serverPids)
    {
        HANDLE process =
            OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pid);
        if (!process)
            continue;

        FILETIME creation{}, exit{}, kernel{}, user{};
        if (GetProcessTimes(process, &creation, &exit, &kernel, &user))
        {
            ULARGE_INTEGER kernelTicks{kernel.dwLowDateTime, kernel.dwHighDateTime};
            ULARGE_INTEGER userTicks{user.dwLowDateTime, user.dwHighDateTime};
            processTicks += kernelTicks.QuadPart + userTicks.QuadPart;
        }

        PROCESS_MEMORY_COUNTERS memory{};
        if (GetProcessMemoryInfo(process, &memory, sizeof(memory)))
            memoryUsageKb += static_cast<qint64>(memory.WorkingSetSize / 1024);
        CloseHandle(process);
    }

    FILETIME ignoredIdle{}, systemKernel{}, systemUser{};
    if (!GetSystemTimes(&ignoredIdle, &systemKernel, &systemUser))
        return;

    ULARGE_INTEGER kernelTicks{systemKernel.dwLowDateTime, systemKernel.dwHighDateTime};
    ULARGE_INTEGER userTicks{systemUser.dwLowDateTime, systemUser.dwHighDateTime};
    const quint64 systemTicks = kernelTicks.QuadPart + userTicks.QuadPart;
    if (m_previousSystemTicks > 0 && systemTicks > m_previousSystemTicks)
    {
        const double deltaProcess = processTicks - m_previousProcessTicks;
        const double deltaSystem = systemTicks - m_previousSystemTicks;
        m_cpuUsage = (deltaProcess / deltaSystem) * 100.0 * QThread::idealThreadCount();
    }

    m_previousProcessTicks = processTicks;
    m_previousSystemTicks = systemTicks;
    m_memoryUsageKb = memoryUsageKb;
    emit usageChanged();
#endif
}
