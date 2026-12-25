#if defined(_WIN32)
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#ifndef NTDDI_VERSION
#define NTDDI_VERSION 0x06000000
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "serverrunner.hpp"
#include "playerdata.hpp"
#include "../core/serverconfig.hpp"
#include "../core/servermetadata.hpp"
#include "qobject.h"

#include <QDir>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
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
#include <cstddef>
#include <cstring>

#ifdef Q_OS_UNIX
#include <signal.h>
#include <unistd.h>
#endif

#ifdef Q_OS_LINUX
#include <sys/prctl.h>
#include <sys/socket.h>
#include <linux/inet_diag.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <linux/sock_diag.h>
#include <linux/tcp.h>
#include <netinet/in.h>
#include <sys/time.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
#include <iphlpapi.h>
#include <psapi.h>
#include <tcpestats.h>
#include <tcpmib.h>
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

using TcpCounters = QHash<QString, QPair<quint64, quint64>>;

#ifdef Q_OS_LINUX
QSet<quint64> socketInodesForProcesses(const QSet<qint64> &processIds)
{
    QSet<quint64> inodes;
    for (const qint64 processId : processIds)
    {
        QDir descriptorDirectory(QStringLiteral("/proc/%1/fd").arg(processId));
        const QFileInfoList descriptors =
            descriptorDirectory.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot);
        for (const QFileInfo &descriptor : descriptors)
        {
            const QString target = descriptor.symLinkTarget();
            if (!target.startsWith(QStringLiteral("socket:[")) || !target.endsWith(']'))
                continue;
            bool ok = false;
            const quint64 inode = target.mid(8, target.size() - 9).toULongLong(&ok);
            if (ok)
                inodes.insert(inode);
        }
    }
    return inodes;
}

bool readLinuxTcpCountersForFamily(int descriptor, quint8 family, const QSet<quint64> &inodes,
                                   TcpCounters &counters)
{
    struct
    {
        nlmsghdr header;
        inet_diag_req_v2 request;
    } message{};
    message.header.nlmsg_len = NLMSG_LENGTH(sizeof(inet_diag_req_v2));
    message.header.nlmsg_type = SOCK_DIAG_BY_FAMILY;
    message.header.nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
    message.header.nlmsg_seq = family;
    message.request.sdiag_family = family;
    message.request.sdiag_protocol = IPPROTO_TCP;
    message.request.idiag_ext = 1 << (INET_DIAG_INFO - 1);
    message.request.idiag_states = ~0U;

    sockaddr_nl kernelAddress{};
    kernelAddress.nl_family = AF_NETLINK;
    if (sendto(descriptor, &message, message.header.nlmsg_len, 0,
               reinterpret_cast<sockaddr *>(&kernelAddress), sizeof(kernelAddress)) < 0)
        return false;

    char buffer[65536];
    bool finished = false;
    while (!finished)
    {
        const ssize_t received = recv(descriptor, buffer, sizeof(buffer), 0);
        if (received <= 0)
            return false;

        int remaining = static_cast<int>(received);
        for (nlmsghdr *header = reinterpret_cast<nlmsghdr *>(buffer);
             NLMSG_OK(header, remaining); header = NLMSG_NEXT(header, remaining))
        {
            if (header->nlmsg_seq != family)
                continue;
            if (header->nlmsg_type == NLMSG_DONE)
            {
                finished = true;
                break;
            }
            if (header->nlmsg_type == NLMSG_ERROR)
                return false;
            if (header->nlmsg_type != SOCK_DIAG_BY_FAMILY ||
                header->nlmsg_len < NLMSG_LENGTH(sizeof(inet_diag_msg)))
                continue;

            const auto *socketInfo = static_cast<const inet_diag_msg *>(NLMSG_DATA(header));
            const quint64 inode = socketInfo->idiag_inode;
            if (!inodes.contains(inode))
                continue;

            int attributesLength =
                static_cast<int>(NLMSG_PAYLOAD(header, sizeof(inet_diag_msg)));
            auto *attribute = reinterpret_cast<rtattr *>(
                reinterpret_cast<char *>(NLMSG_DATA(header)) + NLMSG_ALIGN(sizeof(inet_diag_msg)));
            for (; RTA_OK(attribute, attributesLength);
                 attribute = RTA_NEXT(attribute, attributesLength))
            {
                const auto requiredBytes = offsetof(tcp_info, tcpi_bytes_received) + sizeof(quint64);
                if (attribute->rta_type != INET_DIAG_INFO || RTA_PAYLOAD(attribute) < requiredBytes)
                    continue;

                tcp_info stats{};
                const size_t copyLength = qMin<size_t>(RTA_PAYLOAD(attribute), sizeof(stats));
                std::memcpy(&stats, RTA_DATA(attribute), copyLength);
                counters.insert(QString::number(inode),
                                {stats.tcpi_bytes_received, stats.tcpi_bytes_acked});
                break;
            }
        }
    }
    return true;
}

bool readServerTcpCounters(const QSet<qint64> &processIds, TcpCounters &counters)
{
    const QSet<quint64> inodes = socketInodesForProcesses(processIds);
    if (inodes.isEmpty())
        return true;

    const int descriptor = socket(AF_NETLINK, SOCK_RAW, NETLINK_SOCK_DIAG);
    if (descriptor < 0)
        return false;

    timeval timeout{};
    timeout.tv_usec = 250000;
    setsockopt(descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    const bool success = readLinuxTcpCountersForFamily(descriptor, AF_INET, inodes, counters) &&
                         readLinuxTcpCountersForFamily(descriptor, AF_INET6, inodes, counters);
    close(descriptor);
    return success;
}
#elif defined(Q_OS_WIN)
bool queryTcpTable(ULONG addressFamily, QByteArray &storage)
{
    DWORD size = 0;
    DWORD result = GetExtendedTcpTable(nullptr, &size, FALSE, addressFamily,
                                       TCP_TABLE_OWNER_PID_ALL, 0);
    if (result != ERROR_INSUFFICIENT_BUFFER && result != NO_ERROR)
        return false;
    if (size == 0)
        return true;

    storage.resize(static_cast<qsizetype>(size));
    result = GetExtendedTcpTable(storage.data(), &size, FALSE, addressFamily,
                                 TCP_TABLE_OWNER_PID_ALL, 0);
    return result == NO_ERROR;
}

bool readWindowsTcpConnectionStats(const MIB_TCPROW &row, const QString &key,
                                   TcpCounters &counters)
{
    TCP_ESTATS_DATA_RW_v0 request{};
    request.EnableCollection = TRUE;
    if (SetPerTcpConnectionEStats(const_cast<PMIB_TCPROW>(&row), TcpConnectionEstatsData,
                                  reinterpret_cast<PUCHAR>(&request), 0, sizeof(request), 0) !=
        NO_ERROR)
        return false;

    TCP_ESTATS_DATA_RW_v0 status{};
    TCP_ESTATS_DATA_ROD_v0 stats{};
    if (GetPerTcpConnectionEStats(const_cast<PMIB_TCPROW>(&row), TcpConnectionEstatsData,
                                  reinterpret_cast<PUCHAR>(&status), 0, sizeof(status), nullptr, 0,
                                  0, reinterpret_cast<PUCHAR>(&stats), 0, sizeof(stats)) != NO_ERROR ||
        !status.EnableCollection)
        return false;

    counters.insert(key, {stats.DataBytesIn, stats.DataBytesOut});
    return true;
}

bool readWindowsTcpConnectionStats(const MIB_TCP6ROW &row, const QString &key,
                                   TcpCounters &counters)
{
    TCP_ESTATS_DATA_RW_v0 request{};
    request.EnableCollection = TRUE;
    if (SetPerTcp6ConnectionEStats(const_cast<PMIB_TCP6ROW>(&row), TcpConnectionEstatsData,
                                   reinterpret_cast<PUCHAR>(&request), 0, sizeof(request), 0) !=
        NO_ERROR)
        return false;

    TCP_ESTATS_DATA_RW_v0 status{};
    TCP_ESTATS_DATA_ROD_v0 stats{};
    if (GetPerTcp6ConnectionEStats(const_cast<PMIB_TCP6ROW>(&row), TcpConnectionEstatsData,
                                   reinterpret_cast<PUCHAR>(&status), 0, sizeof(status), nullptr, 0,
                                   0, reinterpret_cast<PUCHAR>(&stats), 0, sizeof(stats)) !=
            NO_ERROR ||
        !status.EnableCollection)
        return false;

    counters.insert(key, {stats.DataBytesIn, stats.DataBytesOut});
    return true;
}

bool readServerTcpCounters(const QSet<DWORD> &processIds, TcpCounters &counters)
{
    QByteArray ipv4Storage;
    if (!queryTcpTable(AF_INET, ipv4Storage))
        return false;
    if (!ipv4Storage.isEmpty())
    {
        const auto *table = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID *>(ipv4Storage.constData());
        for (DWORD index = 0; index < table->dwNumEntries; ++index)
        {
            const MIB_TCPROW_OWNER_PID &connection = table->table[index];
            if (!processIds.contains(connection.dwOwningPid) ||
                connection.dwState != MIB_TCP_STATE_ESTAB)
                continue;

            MIB_TCPROW row{};
            row.dwState = connection.dwState;
            row.dwLocalAddr = connection.dwLocalAddr;
            row.dwLocalPort = connection.dwLocalPort;
            row.dwRemoteAddr = connection.dwRemoteAddr;
            row.dwRemotePort = connection.dwRemotePort;
            const QString key = QStringLiteral("4:%1:%2:%3:%4:%5")
                                    .arg(connection.dwOwningPid)
                                    .arg(connection.dwLocalAddr)
                                    .arg(connection.dwLocalPort)
                                    .arg(connection.dwRemoteAddr)
                                    .arg(connection.dwRemotePort);
            if (!readWindowsTcpConnectionStats(row, key, counters))
                return false;
        }
    }

    QByteArray ipv6Storage;
    if (!queryTcpTable(AF_INET6, ipv6Storage))
        return false;
    if (!ipv6Storage.isEmpty())
    {
        const auto *table = reinterpret_cast<const MIB_TCP6TABLE_OWNER_PID *>(ipv6Storage.constData());
        for (DWORD index = 0; index < table->dwNumEntries; ++index)
        {
            const MIB_TCP6ROW_OWNER_PID &connection = table->table[index];
            if (!processIds.contains(connection.dwOwningPid) ||
                connection.dwState != MIB_TCP_STATE_ESTAB)
                continue;

            MIB_TCP6ROW row{};
            std::memcpy(&row.LocalAddr, connection.ucLocalAddr, sizeof(row.LocalAddr));
            row.dwLocalScopeId = connection.dwLocalScopeId;
            row.dwLocalPort = connection.dwLocalPort;
            std::memcpy(&row.RemoteAddr, connection.ucRemoteAddr, sizeof(row.RemoteAddr));
            row.dwRemoteScopeId = connection.dwRemoteScopeId;
            row.dwRemotePort = connection.dwRemotePort;
            row.State = static_cast<MIB_TCP_STATE>(connection.dwState);
            const QString key = QStringLiteral("6:%1:%2:%3:%4:%5:%6")
                                    .arg(connection.dwOwningPid)
                                    .arg(QString::fromLatin1(QByteArray(
                                        reinterpret_cast<const char *>(connection.ucLocalAddr), 16)
                                                                  .toHex()))
                                    .arg(connection.dwLocalPort)
                                    .arg(QString::fromLatin1(QByteArray(
                                        reinterpret_cast<const char *>(connection.ucRemoteAddr), 16)
                                                                  .toHex()))
                                    .arg(connection.dwRemotePort)
                                    .arg(connection.dwLocalScopeId + connection.dwRemoteScopeId);
            if (!readWindowsTcpConnectionStats(row, key, counters))
                return false;
        }
    }
    return true;
}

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

bool ServerRunner::completionBridgeReady() const { return m_completionBridgeReady; }

QStringList ServerRunner::commandCompletions() const { return m_commandCompletions; }

double ServerRunner::cpuUsage() const { return m_cpuUsage; }

qint64 ServerRunner::memoryUsageKb() const { return m_memoryUsageKb; }

qint64 ServerRunner::memoryLimitKb() const { return m_memoryLimitKb; }

qint64 ServerRunner::downloadSpeedBytesPerSec() const { return m_downloadSpeedBytesPerSec; }

qint64 ServerRunner::uploadSpeedBytesPerSec() const { return m_uploadSpeedBytesPerSec; }

bool ServerRunner::networkUsageAvailable() const { return m_networkUsageAvailable; }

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
    else if (type == QStringLiteral("spigot"))
    {
        installerFile = QStringLiteral("BuildTools.jar");
        arguments << installerFile << QStringLiteral("--rev") << metadata.minecraftVersion;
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
    m_completionOutputBuffer.clear();
    m_commandCompletions.clear();
    m_activeCompletionRequest = 0;
    m_paperBridgeInstallPrompted = false;
    if (m_completionBridgeReady)
    {
        m_completionBridgeReady = false;
        emit completionBridgeReadyChanged();
    }
    emit commandCompletionsChanged();
    m_players.clear();
    m_playerOutputBuffer.clear();
    m_onlinePlayerNames.clear();
    m_previousProcessTicks = 0;
    m_previousSystemTicks = 0;
    m_cpuUsage = 0.0;
    m_memoryUsageKb = 0;
    m_downloadSpeedBytesPerSec = 0;
    m_uploadSpeedBytesPerSec = 0;
    m_networkUsageAvailable = false;
    m_previousNetworkCounters.clear();
    m_networkSampleTimer.invalidate();
    emit networkUsageChanged();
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

void ServerRunner::requestCommandCompletions(const QString &commandLine)
{
    m_commandCompletions.clear();
    emit commandCompletionsChanged();
    if (!running() || !m_completionBridgeReady)
        return;

    const quint64 requestId = ++m_nextCompletionRequest;
    m_activeCompletionRequest = requestId;
    const QByteArray encoded = commandLine.isEmpty()
                                   ? QByteArrayLiteral("~")
                                   : commandLine.toUtf8().toBase64(
                                         QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    sendCommand(QStringLiteral("grassy-complete %1 %2")
                    .arg(requestId)
                    .arg(QString::fromLatin1(encoded)));
}

QString ServerRunner::paperBridgePath() const
{
    return QDir(m_serverFolder).filePath(QStringLiteral("plugins/GrassyCompletionBridge.jar"));
}

bool ServerRunner::installPaperCompletionBridge()
{
    if (m_serverFolder.isEmpty())
    {
        appendConsole("Error: no server folder configured for the Paper completion bridge.\n");
        return false;
    }

    const QString destination = paperBridgePath();
    if (QFileInfo::exists(destination))
    {
        appendConsole("Grassy Paper completion bridge is already installed.\n");
        return true;
    }

    const QString pluginDirectory = QFileInfo(destination).absolutePath();
    if (!QDir().mkpath(pluginDirectory))
    {
        appendConsole("Error: could not create the Paper plugins directory.\n");
        return false;
    }

    QFile bundledBridge(QStringLiteral(":/bridges/paper/grassy-completion-bridge.jar"));
    if (!bundledBridge.open(QIODevice::ReadOnly))
    {
        appendConsole("Error: bundled Paper completion bridge is missing.\n");
        return false;
    }

    const QByteArray bridgeContents = bundledBridge.readAll();
    QSaveFile installedBridge(destination);
    if (!installedBridge.open(QIODevice::WriteOnly) ||
        installedBridge.write(bridgeContents) != bridgeContents.size() || !installedBridge.commit())
    {
        appendConsole("Error: could not install the Paper completion bridge.\n");
        return false;
    }

    appendConsole("Installed the Paper completion bridge. Restart the server to load it.\n");
    return true;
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
    const QString received = QString::fromUtf8(m_process->readAll());
    const QString text = filterCompletionBridgeOutput(received);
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

bool ServerRunner::consumeCompletionBridgeLine(const QString &line)
{
    if (line.contains(QStringLiteral("GRASSY_COMPLETION_BRIDGE_READY")))
    {
        if (!m_completionBridgeReady)
        {
            m_completionBridgeReady = true;
            emit completionBridgeReadyChanged();
        }
        return true;
    }

    if (!m_paperBridgeInstallPrompted &&
        line.contains(QStringLiteral("Paper version"), Qt::CaseInsensitive) &&
        !QFileInfo::exists(paperBridgePath()))
    {
        m_paperBridgeInstallPrompted = true;
        emit paperCompletionBridgeInstallRequired();
    }

    static const QRegularExpression response(
        QStringLiteral(R"(GRASSY_COMPLETION:([0-9]+):([A-Za-z0-9,_-]*))"));
    const auto match = response.match(line);
    if (!match.hasMatch())
        return false;

    bool requestIdValid = false;
    const quint64 requestId = match.captured(1).toULongLong(&requestIdValid);
    if (!requestIdValid || requestId != m_activeCompletionRequest)
        return true;

    QStringList suggestions;
    const QString payload = match.captured(2);
    if (!payload.isEmpty())
    {
        for (const QString &encoded : payload.split(QLatin1Char(','), Qt::SkipEmptyParts))
        {
            const QByteArray decoded = QByteArray::fromBase64(
                encoded.toLatin1(), QByteArray::Base64UrlEncoding);
            const QString suggestion = QString::fromUtf8(decoded);
            if (!suggestion.isEmpty())
                suggestions.append(suggestion);
        }
    }

    if (m_commandCompletions != suggestions)
    {
        m_commandCompletions = suggestions;
        emit commandCompletionsChanged();
    }
    return true;
}

QString ServerRunner::filterCompletionBridgeOutput(const QString &text)
{
    m_completionOutputBuffer += text;
    QString visibleOutput;
    qsizetype newline = -1;
    while ((newline = m_completionOutputBuffer.indexOf(QLatin1Char('\n'))) >= 0)
    {
        const QString line = m_completionOutputBuffer.left(newline);
        m_completionOutputBuffer.remove(0, newline + 1);
        if (!consumeCompletionBridgeLine(line))
            visibleOutput += line + QLatin1Char('\n');
    }

    constexpr qsizetype maxPendingOutput = 64 * 1024;
    if (m_completionOutputBuffer.size() > maxPendingOutput)
    {
        const qsizetype flushSize = m_completionOutputBuffer.size() - 4096;
        visibleOutput += m_completionOutputBuffer.left(flushSize);
        m_completionOutputBuffer.remove(0, flushSize);
    }
    return visibleOutput;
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
    readOutput();
    if (!m_completionOutputBuffer.isEmpty())
    {
        const QString trailingOutput = m_completionOutputBuffer;
        m_completionOutputBuffer.clear();
        if (!consumeCompletionBridgeLine(trailingOutput))
        {
            updatePlayersFromListOutput(trailingOutput);
            appendConsole(trailingOutput);
        }
    }
    if (m_completionBridgeReady)
    {
        m_completionBridgeReady = false;
        emit completionBridgeReadyChanged();
    }
    if (!m_commandCompletions.isEmpty())
    {
        m_commandCompletions.clear();
        emit commandCompletionsChanged();
    }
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
        else if (metadata.type.compare(QStringLiteral("spigot"), Qt::CaseInsensitive) == 0)
        {
            const QStringList candidates =
                QDir(m_serverFolder).entryList({QStringLiteral("spigot-*.jar")}, QDir::Files,
                                               QDir::Name);
            if (candidates.isEmpty())
            {
                appendConsole("Error: BuildTools did not create a Spigot server JAR\n");
                emit runningChanged();
                return;
            }
            metadata.jar = candidates.constFirst();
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
        m_completionOutputBuffer.clear();
        if (m_completionBridgeReady)
        {
            m_completionBridgeReady = false;
            emit completionBridgeReadyChanged();
        }
        if (!m_commandCompletions.isEmpty())
        {
            m_commandCompletions.clear();
            emit commandCompletionsChanged();
        }
        m_processPurpose = ProcessPurpose::None;
        setPlayersOffline();
        m_usageTimer.stop();
    }
    emit runningChanged();
}

void ServerRunner::updateNetworkUsage(
    const QHash<QString, QPair<quint64, quint64>> &counters, bool available)
{
    if (!available)
    {
        const bool changed = m_networkUsageAvailable || m_downloadSpeedBytesPerSec != 0 ||
                             m_uploadSpeedBytesPerSec != 0;
        m_networkUsageAvailable = false;
        m_downloadSpeedBytesPerSec = 0;
        m_uploadSpeedBytesPerSec = 0;
        m_previousNetworkCounters.clear();
        m_networkSampleTimer.invalidate();
        if (changed)
            emit networkUsageChanged();
        return;
    }

    if (!m_networkSampleTimer.isValid())
    {
        m_previousNetworkCounters = counters;
        m_networkSampleTimer.start();
        const bool changed = !m_networkUsageAvailable || m_downloadSpeedBytesPerSec != 0 ||
                             m_uploadSpeedBytesPerSec != 0;
        m_networkUsageAvailable = true;
        m_downloadSpeedBytesPerSec = 0;
        m_uploadSpeedBytesPerSec = 0;
        if (changed)
            emit networkUsageChanged();
        return;
    }

    const qint64 elapsedMs = m_networkSampleTimer.restart();
    if (elapsedMs <= 0)
        return;

    quint64 receivedDelta = 0;
    quint64 sentDelta = 0;
    for (auto current = counters.cbegin(); current != counters.cend(); ++current)
    {
        const auto previous = m_previousNetworkCounters.constFind(current.key());
        if (previous == m_previousNetworkCounters.cend())
        {
            receivedDelta += current.value().first;
            sentDelta += current.value().second;
            continue;
        }
        if (current.value().first >= previous.value().first)
            receivedDelta += current.value().first - previous.value().first;
        else
            receivedDelta += current.value().first;
        if (current.value().second >= previous.value().second)
            sentDelta += current.value().second - previous.value().second;
        else
            sentDelta += current.value().second;
    }
    m_previousNetworkCounters = counters;

    const qint64 downloadSpeed = static_cast<qint64>((receivedDelta * 1000) / elapsedMs);
    const qint64 uploadSpeed = static_cast<qint64>((sentDelta * 1000) / elapsedMs);
    if (!m_networkUsageAvailable || downloadSpeed != m_downloadSpeedBytesPerSec ||
        uploadSpeed != m_uploadSpeedBytesPerSec)
    {
        m_networkUsageAvailable = true;
        m_downloadSpeedBytesPerSec = downloadSpeed;
        m_uploadSpeedBytesPerSec = uploadSpeed;
        emit networkUsageChanged();
    }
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
    QSet<qint64> serverProcessIds{launcherPid};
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
            serverProcessIds.insert(process.pid);
        }
    }

    TcpCounters tcpCounters;
    const bool tcpCountersAvailable =
        m_processPurpose == ProcessPurpose::Server &&
        readServerTcpCounters(serverProcessIds, tcpCounters);
    updateNetworkUsage(tcpCounters, tcpCountersAvailable);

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

    TcpCounters tcpCounters;
    const bool tcpCountersAvailable =
        m_processPurpose == ProcessPurpose::Server &&
        readServerTcpCounters(serverPids, tcpCounters);
    updateNetworkUsage(tcpCounters, tcpCountersAvailable);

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
