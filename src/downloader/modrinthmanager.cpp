#include "modrinthmanager.hpp"

#include "../core/servermetadata.hpp"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QSaveFile>
#include <QUrl>
#include <QUrlQuery>

namespace
{
QNetworkRequest modrinthRequest(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Grassy/0.1.0 (https://github.com/mhashirshahzad/grassy-qt)"));
    request.setRawHeader("Accept", "application/json");
    return request;
}
}

ModrinthManager::ModrinthManager(QObject *parent) : QObject(parent) {}

QString ModrinthManager::serverFolder() const { return m_serverFolder; }
QString ModrinthManager::minecraftVersion() const { return m_minecraftVersion; }
QString ModrinthManager::loader() const { return m_loader; }
QString ModrinthManager::projectType() const { return m_projectType; }
QVariantList ModrinthManager::projectTypes() const
{
    return QVariantList{QStringLiteral("Any"), QStringLiteral("Mods"),
                        QStringLiteral("Plugins"), QStringLiteral("Modpacks")};
}
QVariantList ModrinthManager::projects() const { return m_projects; }
bool ModrinthManager::searching() const { return m_searching; }
QString ModrinthManager::statusMessage() const { return m_statusMessage; }

void ModrinthManager::setServerFolder(const QString &folder)
{
    if (m_serverFolder == folder)
        return;
    m_serverFolder = folder;
    refreshServerContext();
    emit serverFolderChanged();
}

void ModrinthManager::setProjectType(const QString &type)
{
    QString normalized = type.trimmed().toLower();
    if (normalized == QStringLiteral("mods") || normalized == QStringLiteral("mod"))
        normalized = QStringLiteral("mod");
    else if (normalized == QStringLiteral("plugins") || normalized == QStringLiteral("plugin"))
        normalized = QStringLiteral("plugin");
    else if (normalized == QStringLiteral("modpacks") || normalized == QStringLiteral("modpack"))
        normalized = QStringLiteral("modpack");
    else
        normalized.clear();

    if (m_projectType == normalized)
        return;
    m_projectType = normalized;
    emit filtersChanged();
}

void ModrinthManager::setMinecraftVersion(const QString &version)
{
    const QString normalized = version.trimmed();
    if (m_minecraftVersion == normalized)
        return;
    m_minecraftVersion = normalized;
    emit serverContextChanged();
}

void ModrinthManager::setLoader(const QString &loader)
{
    const QString normalized = loader.trimmed().toLower();
    if (m_loader == normalized)
        return;
    m_loader = normalized;
    emit serverContextChanged();
}

void ModrinthManager::refreshServerContext()
{
    m_minecraftVersion.clear();
    m_loader.clear();
    if (!m_serverFolder.isEmpty())
    {
        const ServerMetadata metadata = readServerMetadata(m_serverFolder);
        m_minecraftVersion = metadata.minecraftVersion;
        const QString type = metadata.type.toLower();
        if (type == QStringLiteral("fabric") || type == QStringLiteral("forge") ||
            type == QStringLiteral("quilt") || type == QStringLiteral("neoforge"))
            m_loader = type;
        else if (type == QStringLiteral("paper") || type == QStringLiteral("spigot") ||
                 type == QStringLiteral("purpur") || type == QStringLiteral("bukkit"))
            m_loader = type == QStringLiteral("bukkit") ? QStringLiteral("bukkit")
                                                        : type;
        else
            m_loader = QString();
    }
    emit serverContextChanged();
}

void ModrinthManager::search(const QString &query)
{
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty())
    {
        m_projects.clear();
        emit projectsChanged();
        m_statusMessage.clear();
        emit statusMessageChanged();
        return;
    }

    m_searching = true;
    emit searchingChanged();
    m_statusMessage = QStringLiteral("Searching Modrinth...");
    emit statusMessageChanged();

    QUrl url(QStringLiteral("https://api.modrinth.com/v2/search"));
    QUrlQuery parameters;
    parameters.addQueryItem(QStringLiteral("query"), trimmed);
    parameters.addQueryItem(QStringLiteral("limit"), QStringLiteral("30"));
    parameters.addQueryItem(QStringLiteral("index"), QStringLiteral("relevance"));

    QList<QByteArray> facetGroups;
    if (!m_minecraftVersion.isEmpty())
        facetGroups.append(QByteArrayLiteral("[\"versions:") +
                          m_minecraftVersion.toUtf8() + QByteArrayLiteral("\"]"));
    if (!m_loader.isEmpty())
        facetGroups.append(QByteArrayLiteral("[\"categories:") + m_loader.toUtf8() +
                          QByteArrayLiteral("\"]"));
    if (!m_projectType.isEmpty())
        facetGroups.append(QByteArrayLiteral("[\"project_type:") + m_projectType.toUtf8() +
                          QByteArrayLiteral("\"]"));
    if (!facetGroups.isEmpty())
        parameters.addQueryItem(QStringLiteral("facets"),
                                QStringLiteral("[%1]").arg(QString::fromUtf8(facetGroups.join(','))));
    url.setQuery(parameters);

    QNetworkReply *reply = m_network.get(modrinthRequest(url));
    connect(reply, &QNetworkReply::finished, this,
            [this, reply]
            {
                m_searching = false;
                emit searchingChanged();
                if (reply->error() != QNetworkReply::NoError)
                {
                    m_statusMessage = QStringLiteral("Search failed: %1").arg(reply->errorString());
                    emit statusMessageChanged();
                    reply->deleteLater();
                    return;
                }

                const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());
                reply->deleteLater();
                m_projects.clear();
                const QJsonArray hits = document.object().value(QStringLiteral("hits")).toArray();
                for (const QJsonValue &value : hits)
                {
                    const QJsonObject hit = value.toObject();
                    const QString projectType = hit.value(QStringLiteral("project_type")).toString();
                    if (!m_projectType.isEmpty() && projectType != m_projectType)
                        continue;
                    if (m_projectType.isEmpty() && !m_loader.isEmpty())
                    {
                        const bool pluginServer = m_loader == QStringLiteral("paper") ||
                                                 m_loader == QStringLiteral("spigot") ||
                                                 m_loader == QStringLiteral("bukkit") ||
                                                 m_loader == QStringLiteral("purpur");
                        if (pluginServer && projectType != QStringLiteral("plugin") &&
                            projectType != QStringLiteral("mod"))
                            continue;
                        if (!pluginServer && projectType != QStringLiteral("mod") &&
                            projectType != QStringLiteral("modpack"))
                            continue;
                    }
                    m_projects.append(QVariantMap{
                        {QStringLiteral("id"), hit.value(QStringLiteral("project_id")).toString()},
                        {QStringLiteral("slug"), hit.value(QStringLiteral("slug")).toString()},
                        {QStringLiteral("title"), hit.value(QStringLiteral("title")).toString()},
                        {QStringLiteral("description"), hit.value(QStringLiteral("description")).toString()},
                        {QStringLiteral("iconUrl"), hit.value(QStringLiteral("icon_url")).toString()},
                        {QStringLiteral("downloads"), hit.value(QStringLiteral("downloads")).toInt()},
                        {QStringLiteral("projectType"), projectType},
                    });
                }
                m_statusMessage = m_projects.isEmpty()
                                      ? QStringLiteral("No compatible projects found.")
                                      : QString();
                emit statusMessageChanged();
                emit projectsChanged();
            });
}

void ModrinthManager::fetchProjectVersions(const QString &projectId)
{
    QUrl url(QStringLiteral("https://api.modrinth.com/v2/project/%1/version").arg(projectId));
    QUrlQuery parameters;
    if (!m_minecraftVersion.isEmpty())
        parameters.addQueryItem(QStringLiteral("game_versions"),
                                QStringLiteral("[\"%1\"]").arg(m_minecraftVersion));
    if (!m_loader.isEmpty())
        parameters.addQueryItem(QStringLiteral("loaders"),
                                QStringLiteral("[\"%1\"]").arg(m_loader));
    url.setQuery(parameters);

    QNetworkReply *reply = m_network.get(modrinthRequest(url));
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, projectId]
            {
                if (reply->error() != QNetworkReply::NoError)
                {
                    m_statusMessage = QStringLiteral("Could not find a compatible version: %1")
                                          .arg(reply->errorString());
                    emit statusMessageChanged();
                    reply->deleteLater();
                    return;
                }

                const QJsonArray versions = QJsonDocument::fromJson(reply->readAll()).array();
                reply->deleteLater();
                if (versions.isEmpty())
                {
                    m_statusMessage = QStringLiteral("No compatible version found for %1.")
                                          .arg(m_minecraftVersion);
                    emit statusMessageChanged();
                    return;
                }

                const QJsonObject version = versions.first().toObject();
                QUrl primaryUrl;
                QString fileName;
                for (const QJsonValue &fileValue : version.value(QStringLiteral("files")).toArray())
                {
                    const QJsonObject file = fileValue.toObject();
                    if (file.value(QStringLiteral("primary")).toBool())
                    {
                        primaryUrl = QUrl(file.value(QStringLiteral("url")).toString());
                        fileName = file.value(QStringLiteral("filename")).toString();
                        break;
                    }
                }

                if (!primaryUrl.isValid() && !version.value(QStringLiteral("files")).toArray().isEmpty())
                {
                    const QJsonObject file = version.value(QStringLiteral("files")).toArray()
                                                 .first().toObject();
                    primaryUrl = QUrl(file.value(QStringLiteral("url")).toString());
                    fileName = file.value(QStringLiteral("filename")).toString();
                }

                if (!primaryUrl.isValid() || fileName.isEmpty())
                {
                    m_statusMessage = QStringLiteral("The selected project has no downloadable JAR.");
                    emit statusMessageChanged();
                    return;
                }

                const bool pluginServer = m_loader == QStringLiteral("paper") ||
                                         m_loader == QStringLiteral("spigot") ||
                                         m_loader == QStringLiteral("bukkit") ||
                                         m_loader == QStringLiteral("purpur");
                const QString targetDirectory = pluginServer ? QStringLiteral("plugins")
                                                             : QStringLiteral("mods");
                QDir().mkpath(QDir(m_serverFolder).filePath(targetDirectory));
                const QString destination = QDir(m_serverFolder).filePath(targetDirectory + QLatin1Char('/') + fileName);

                m_statusMessage = QStringLiteral("Downloading %1...").arg(fileName);
                emit statusMessageChanged();

                QNetworkReply *download = m_network.get(modrinthRequest(primaryUrl));
                connect(download, &QNetworkReply::finished, this,
                        [this, download, destination, fileName]
                        {
                            if (download->error() != QNetworkReply::NoError)
                            {
                                m_statusMessage = QStringLiteral("Download failed: %1")
                                                      .arg(download->errorString());
                                emit statusMessageChanged();
                                download->deleteLater();
                                return;
                            }
                            const QByteArray data = download->readAll();
                            download->deleteLater();
                            QSaveFile output(destination);
                            if (!output.open(QIODevice::WriteOnly) ||
                                output.write(data) != data.size() || !output.commit())
                            {
                                m_statusMessage = QStringLiteral("Could not write %1.").arg(fileName);
                                emit statusMessageChanged();
                                return;
                            }
                            m_statusMessage = QStringLiteral("Installed %1.").arg(fileName);
                            emit statusMessageChanged();
                            emit installed(fileName);
                        });
            });
}

void ModrinthManager::installProject(const QString &projectId)
{
    if (m_serverFolder.isEmpty())
    {
        m_statusMessage = QStringLiteral("No server folder selected.");
        emit statusMessageChanged();
        return;
    }
    if (projectId.isEmpty())
    {
        m_statusMessage = QStringLiteral("No project selected.");
        emit statusMessageChanged();
        return;
    }
    fetchProjectVersions(projectId);
}
