#include "serverdownloader.hpp"

#include "../core/servermetadata.hpp"
#include "../core/utils.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QUrlQuery>
#include <algorithm>

/*
 * Server download URLs and version discovery:
 *
 * - Minecraft versions come from Mojang's version_manifest_v2.json. The selected
 *   version entry points to a second JSON document, whose downloads.server.url
 *   contains the official server JAR URL.
 * - Fabric versions are discovered from Fabric's loader API. Its server URL is
 *   constructed as:
 *   https://meta.fabricmc.net/v2/versions/loader/{MC}/{LOADER}/{INSTALLER}/server/jar
 * - Forge publishes one Maven metadata XML document. We read its <versions>
 *   entries, keep only versions beginning with "{MC_VERSION}-", and strip that
 *   prefix for display. The selected Forge version is then combined with the
 *   Minecraft version as:
 *   https://maven.minecraftforge.net/net/minecraftforge/forge/
 *   {MC_VERSION}-{FORGE_VERSION}/forge-{MC_VERSION}-{FORGE_VERSION}-installer.jar
 *   The downloaded installer is intentionally not executed here. It is saved
 *   beside the server; the first server launch runs it through QProcess.
 */

ServerDownloader::ServerDownloader(QObject *parent) : QObject(parent) {}

void ServerDownloader::fetchJson(const QUrl &url,
                                  std::function<void(const QJsonDocument &)> callback)
{
    QNetworkReply *reply = m_network.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, callback]
            {
        if (reply->error() != QNetworkReply::NoError)
        {
            reportError(reply);
            return;
        }
        const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());
        reply->deleteLater();
        callback(document);
    });
}

void ServerDownloader::refresh()
{
    fetchJson(
        QUrl(QStringLiteral("https://piston-meta.mojang.com/mc/game/version_manifest_v2.json")),
        [this](const QJsonDocument &document)
        {
            QStringList versions;
            for (const QJsonValue &value :
                 document.object()[QStringLiteral("versions")].toArray())
            {
                const QJsonObject version = value.toObject();
                if (version[QStringLiteral("type")].toString() == QStringLiteral("release"))
                    versions.append(version[QStringLiteral("id")].toString());
            }
            m_minecraftVersions = versions;
            emit minecraftVersionsChanged(versions);
        });

    fetchInstallerVersions();
}

void ServerDownloader::refreshPaperVersions()
{
    QNetworkRequest request(QUrl(QStringLiteral("https://fill.papermc.io/v3/projects/paper/versions")));
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Grassy/0.1.0 (https://github.com/mhashirshahzad/grassy-qt)"));
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this,
            [this, reply]
            {
                if (reply->error() != QNetworkReply::NoError)
                {
                    reportError(reply);
                    return;
                }
                const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());
                reply->deleteLater();
                QStringList versions;
                for (const QJsonValue &entry :
                     document.object().value(QStringLiteral("versions")).toArray())
                {
                    const QJsonObject version = entry.toObject().value(QStringLiteral("version")).toObject();
                    if (version.value(QStringLiteral("support")).toObject()
                            .value(QStringLiteral("status")).toString() == QStringLiteral("SUPPORTED"))
                        versions.append(version.value(QStringLiteral("id")).toString());
                }
                emit paperVersionsChanged(versions);
            });
}

void ServerDownloader::refreshSpigotVersions()
{
    fetchJson(
        QUrl(QStringLiteral("https://piston-meta.mojang.com/mc/game/version_manifest_v2.json")),
        [this](const QJsonDocument &document)
        {
            QStringList versions;
            for (const QJsonValue &value :
                 document.object().value(QStringLiteral("versions")).toArray())
            {
                const QJsonObject version = value.toObject();
                if (version.value(QStringLiteral("type")).toString() == QStringLiteral("release"))
                    versions.append(version.value(QStringLiteral("id")).toString());
            }
            emit spigotVersionsChanged(versions);
        });
}

void ServerDownloader::refreshLoaders(const QString &minecraftVersion)
{
    fetchFabricLoaders(minecraftVersion);
}

void ServerDownloader::refreshForgeVersions(const QString &minecraftVersion)
{
    fetchForgeVersions(minecraftVersion);
}

void ServerDownloader::fetchForgeVersions(const QString &minecraftVersion)
{
    QNetworkReply *reply = m_network.get(QNetworkRequest(QUrl(QStringLiteral(
        "https://maven.minecraftforge.net/releases/net/minecraftforge/forge/maven-metadata.xml"))));
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, minecraftVersion]
            {
        if (reply->error() != QNetworkReply::NoError)
        {
            reportError(reply);
            return;
        }

        const QByteArray data = reply->readAll();
        reply->deleteLater();
        QXmlStreamReader xml(data);
        const QString prefix = minecraftVersion + QLatin1Char('-');
        QStringList versions;
        while (!xml.atEnd())
        {
            xml.readNext();
            if (!xml.isCharacters() || xml.isWhitespace())
                continue;
            const QString fullVersion = xml.text().toString();
            if (fullVersion.startsWith(prefix))
                versions.append(fullVersion.mid(prefix.size()));
        }
        if (xml.hasError())
        {
            emit failed(QStringLiteral("Could not read Forge version metadata."));
            return;
        }
        versions.removeDuplicates();
        std::sort(versions.begin(), versions.end(), std::greater<QString>());
        emit forgeVersionsChanged(versions);
    });
}

void ServerDownloader::fetchInstallerVersions()
{
    QNetworkReply *reply = m_network.get(QNetworkRequest(
        QUrl(QStringLiteral("https://maven.fabricmc.net/net/fabricmc/fabric-installer/"))));
    connect(reply, &QNetworkReply::finished, this,
            [this, reply]
            {
        if (reply->error() != QNetworkReply::NoError)
        {
            reportError(reply);
            return;
        }
        const QString html = QString::fromUtf8(reply->readAll());
        reply->deleteLater();
        QStringList versions;
                static const QRegularExpression pattern(
                    QStringLiteral(R"(href="([0-9]+\.[0-9]+\.[0-9]+)/")"));
        auto matches = pattern.globalMatch(html);
        while (matches.hasNext())
            versions.append(matches.next().captured(1));
        versions.removeDuplicates();
        emit installerVersionsChanged(versions);
    });
}

void ServerDownloader::fetchFabricLoaders(const QString &minecraftVersion)
{
    fetchJson(QUrl(QStringLiteral("https://meta.fabricmc.net/v2/versions/loader/%1")
                      .arg(minecraftVersion)),
              [this](const QJsonDocument &document)
              {
                  QStringList versions;
                  for (const QJsonValue &value : document.array())
                  {
                      const QString version = value.toObject()[QStringLiteral("loader")]
                                                  .toObject()[QStringLiteral("version")]
                                  .toString();
                      if (!version.isEmpty())
                          versions.append(version);
                  }
                  versions.removeDuplicates();
                  emit loaderVersionsChanged(versions);
              });
}

void ServerDownloader::fetchMinecraftServer(const QString &version)
{
    fetchJson(
        QUrl(QStringLiteral("https://piston-meta.mojang.com/mc/game/version_manifest_v2.json")),
        [this, version](const QJsonDocument &document)
        {
            for (const QJsonValue &value : document.object()[QStringLiteral("versions")].toArray())
                  {
                      const QJsonObject item = value.toObject();
                      if (item[QStringLiteral("id")].toString() != version)
                          continue;
                      fetchJson(QUrl(item[QStringLiteral("url")].toString()),
                          [this, version](const QJsonDocument &metadata)
                          {
                              const QString url = metadata.object()[QStringLiteral("downloads")]
                                                      .toObject()[QStringLiteral("server")]
                                                      .toObject()[QStringLiteral("url")]
                                                    .toString();
                                    downloadJar(QUrl(url), version);
                                });
                      return;
                  }
                  emit failed(QStringLiteral("Minecraft version was not found."));
              });
}

void ServerDownloader::download(const QString &kind, const QString &minecraftVersion,
                                const QString &loaderVersion, const QString &installerVersion)
{
    if (minecraftVersion.isEmpty())
    {
        emit failed(QStringLiteral("Select a Minecraft version."));
        return;
    }
    if (kind == QStringLiteral("Minecraft"))
    {
        fetchMinecraftServer(minecraftVersion);
        return;
    }
    if (kind == QStringLiteral("Fabric") && !loaderVersion.isEmpty() && !installerVersion.isEmpty())
    {
        const QUrl url(QStringLiteral("https://maven.fabricmc.net/net/fabricmc/fabric-installer/%1/"
                           "fabric-installer-%1.jar")
                           .arg(installerVersion));
        const QString folderName = QStringLiteral("fabric_%1").arg(minecraftVersion);
        const QString folder = QDir(getServersDir()).filePath(folderName);
        ServerMetadata metadata;
        metadata.type = QStringLiteral("fabric");
        metadata.minecraftVersion = minecraftVersion;
        metadata.loaderVersion = loaderVersion;
        metadata.installerVersion = installerVersion;
        metadata.installed = false;
        if (!QDir().mkpath(folder) || !writeServerMetadata(folder, metadata))
        {
            emit failed(QStringLiteral("Could not prepare the Fabric server folder."));
            return;
        }
        downloadFabricInstaller(url, folderName, minecraftVersion, loaderVersion);
        return;
    }
    if (kind == QStringLiteral("Forge") && !loaderVersion.isEmpty())
    {
        const QString fullVersion = minecraftVersion + QLatin1Char('-') + loaderVersion;
        const QUrl url(
            QStringLiteral("https://maven.minecraftforge.net/net/minecraftforge/forge/%1/"
                           "forge-%1-installer.jar")
                           .arg(fullVersion));
        const QString folderName = QStringLiteral("forge_%1").arg(minecraftVersion);
        const QString folder = QDir(getServersDir()).filePath(folderName);
        ServerMetadata metadata;
        metadata.type = QStringLiteral("forge");
        metadata.minecraftVersion = minecraftVersion;
        metadata.loaderVersion = loaderVersion;
        metadata.installerVersion = QString();
        metadata.installed = false;
        if (!QDir().mkpath(folder) || !writeServerMetadata(folder, metadata))
        {
            emit failed(QStringLiteral("Could not prepare the Forge server folder."));
            return;
        }
        downloadForgeInstaller(url, folderName);
        return;
    }
    emit failed(kind == QStringLiteral("Forge")
                    ? QStringLiteral("Select a Forge version.")
                    : QStringLiteral("Select a Fabric loader version."));
}

void ServerDownloader::downloadPaper(const QString &minecraftVersion)
{
    if (minecraftVersion.isEmpty())
    {
        emit failed(QStringLiteral("Select a Minecraft version."));
        return;
    }

    const QUrl latestUrl(QStringLiteral("https://fill.papermc.io/v3/projects/paper/versions/%1/builds/latest")
                             .arg(minecraftVersion));
    QNetworkRequest request(latestUrl);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Grassy/0.1.0 (https://github.com/mhashirshahzad/grassy-qt)"));
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this](qint64 received, qint64 total)
            { emit progressChanged(total > 0 ? static_cast<double>(received) / total : 0); });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, minecraftVersion]
            {
                if (reply->error() != QNetworkReply::NoError)
                {
                    reportError(reply);
                    return;
                }

                const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());
                reply->deleteLater();
                const QUrl jarUrl(document.object()
                                      .value(QStringLiteral("downloads"))
                                      .toObject()
                                      .value(QStringLiteral("server:default"))
                                      .toObject()
                                      .value(QStringLiteral("url"))
                                      .toString());
                if (!jarUrl.isValid())
                {
                    emit failed(QStringLiteral("Paper did not provide a server JAR for this version."));
                    return;
                }

                const QString folderName = QStringLiteral("paper_%1").arg(minecraftVersion);
                const QString folder = QDir(getServersDir()).filePath(folderName);
                ServerMetadata metadata;
                metadata.type = QStringLiteral("paper");
                metadata.minecraftVersion = minecraftVersion;
                metadata.jar = QStringLiteral("server.jar");
                metadata.installed = true;
                if (!QDir().mkpath(folder) || !writeServerMetadata(folder, metadata))
                {
                    emit failed(QStringLiteral("Could not prepare the Paper server folder."));
                    return;
                }

                QNetworkReply *jarReply = m_network.get(QNetworkRequest(jarUrl));
                connect(jarReply, &QNetworkReply::downloadProgress, this,
                        [this](qint64 received, qint64 total)
                        { emit progressChanged(total > 0 ? static_cast<double>(received) / total : 0); });
                connect(jarReply, &QNetworkReply::finished, this,
                        [this, jarReply, folder, folderName]
                        {
                            if (jarReply->error() != QNetworkReply::NoError)
                            {
                                reportError(jarReply);
                                return;
                            }
                            QFile jar(QDir(folder).filePath(QStringLiteral("server.jar")));
                            const QByteArray data = jarReply->readAll();
                            jarReply->deleteLater();
                            if (!jar.open(QIODevice::WriteOnly) || jar.write(data) != data.size())
                            {
                                emit failed(QStringLiteral("Could not write the Paper server JAR."));
                                return;
                            }
                            emit progressChanged(1);
                            emit completed(folderName);
                        });
            });
}

void ServerDownloader::downloadSpigot(const QString &minecraftVersion)
{
    if (minecraftVersion.isEmpty())
    {
        emit failed(QStringLiteral("Select a Minecraft version."));
        return;
    }

    const QString folderName = QStringLiteral("spigot_%1").arg(minecraftVersion);
    const QString folder = QDir(getServersDir()).filePath(folderName);
    ServerMetadata metadata;
    metadata.type = QStringLiteral("spigot");
    metadata.minecraftVersion = minecraftVersion;
    metadata.jar = QStringLiteral("spigot-%1.jar").arg(minecraftVersion);
    metadata.installed = false;
    if (!QDir().mkpath(folder) || !writeServerMetadata(folder, metadata))
    {
        emit failed(QStringLiteral("Could not prepare the Spigot server folder."));
        return;
    }

    const QUrl buildToolsUrl(QStringLiteral("https://hub.spigotmc.org/jenkins/job/BuildTools/lastSuccessfulBuild/artifact/target/BuildTools.jar"));
    QNetworkReply *reply = m_network.get(QNetworkRequest(buildToolsUrl));
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this](qint64 received, qint64 total)
            { emit progressChanged(total > 0 ? static_cast<double>(received) / total : 0); });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, folder, folderName]
            {
                if (reply->error() != QNetworkReply::NoError)
                {
                    reportError(reply);
                    return;
                }
                QFile buildTools(QDir(folder).filePath(QStringLiteral("BuildTools.jar")));
                const QByteArray data = reply->readAll();
                reply->deleteLater();
                if (!buildTools.open(QIODevice::WriteOnly) || buildTools.write(data) != data.size())
                {
                    emit failed(QStringLiteral("Could not write BuildTools.jar."));
                    return;
                }
                emit progressChanged(1);
                emit completed(folderName);
            });
}

void ServerDownloader::downloadForgeInstaller(const QUrl &url, const QString &folderName)
{
    if (!url.isValid())
    {
        emit failed(QStringLiteral("The Forge download URL is invalid."));
        return;
    }
    const QString folder = QDir(getServersDir()).filePath(folderName);
    if (!QDir().mkpath(folder))
    {
        emit failed(QStringLiteral("Could not create the server folder."));
        return;
    }

    QNetworkReply *reply = m_network.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total)
            { emit progressChanged(total > 0 ? static_cast<double>(received) / total : 0); });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, folder, folderName]
            {
        if (reply->error() != QNetworkReply::NoError)
        {
            reportError(reply);
            return;
        }

                const QString installerPath =
                    QDir(folder).filePath(QStringLiteral("forge-installer.jar"));
        QFile installer(installerPath);
        if (!installer.open(QIODevice::WriteOnly) || installer.write(reply->readAll()) < 0)
        {
            emit failed(QStringLiteral("Could not write the Forge installer."));
            reply->deleteLater();
            return;
        }
        installer.close();
        reply->deleteLater();
        emit progressChanged(1);
        emit completed(folderName);
    });
}

void ServerDownloader::downloadFabricInstaller(const QUrl &url, const QString &folderName,
                                               const QString &minecraftVersion,
                                               const QString &loaderVersion)
{
    const QString folder = QDir(getServersDir()).filePath(folderName);
    if (!QDir().mkpath(folder))
    {
        emit failed(QStringLiteral("Could not create the server folder."));
        return;
    }

    QNetworkReply *reply = m_network.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total)
            { emit progressChanged(total > 0 ? static_cast<double>(received) / total : 0); });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, folder, folderName, minecraftVersion, loaderVersion]
            {
                if (reply->error() != QNetworkReply::NoError)
                {
                    reportError(reply);
                    return;
                }
                QFile installer(QDir(folder).filePath(QStringLiteral("fabric-installer.jar")));
                const QByteArray installerData = reply->readAll();
                reply->deleteLater();
                if (!installer.open(QIODevice::WriteOnly) ||
                    installer.write(installerData) != installerData.size())
                {
                    emit failed(QStringLiteral("Could not write the Fabric installer files."));
                    return;
                }
                emit progressChanged(1);
                emit completed(folderName);
            });
}

void ServerDownloader::downloadJar(const QUrl &url, const QString &folderName)
{
    if (!url.isValid())
    {
        emit failed(QStringLiteral("The server download URL is invalid."));
        return;
    }
    const QString folder = QDir(getServersDir()).filePath(folderName);
    if (!QDir().mkpath(folder))
    {
        emit failed(QStringLiteral("Could not create the server folder."));
        return;
    }

    QNetworkReply *reply = m_network.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total)
            { emit progressChanged(total > 0 ? static_cast<double>(received) / total : 0); });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, folder, folderName]
            {
        if (reply->error() != QNetworkReply::NoError)
        {
            reportError(reply);
            return;
        }
        QFile file(QDir(folder).filePath(QStringLiteral("server.jar")));
        if (!file.open(QIODevice::WriteOnly) || file.write(reply->readAll()) < 0)
        {
            emit failed(QStringLiteral("Could not write server.jar."));
            reply->deleteLater();
            return;
        }
        file.close();
        ServerMetadata metadata;
        metadata.type = QStringLiteral("official");
        metadata.installed = true;
                if (!writeServerMetadata(folder, metadata))
        {
                    emit failed(QStringLiteral("Could not create the server metadata."));
            reply->deleteLater();
            return;
        }
        reply->deleteLater();
        emit progressChanged(1);
        emit completed(folderName);
    });
}

void ServerDownloader::reportError(QNetworkReply *reply)
{
    emit failed(reply->errorString());
    reply->deleteLater();
}
