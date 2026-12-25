#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

class ModrinthManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString serverFolder READ serverFolder WRITE setServerFolder NOTIFY serverFolderChanged)
    Q_PROPERTY(QString minecraftVersion READ minecraftVersion NOTIFY serverContextChanged)
    Q_PROPERTY(QString loader READ loader NOTIFY serverContextChanged)
    Q_PROPERTY(QString projectType READ projectType WRITE setProjectType NOTIFY filtersChanged)
    Q_PROPERTY(QVariantList projectTypes READ projectTypes CONSTANT)
    Q_PROPERTY(QVariantList projects READ projects NOTIFY projectsChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

  public:
    explicit ModrinthManager(QObject *parent = nullptr);

    QString serverFolder() const;
    QString minecraftVersion() const;
    QString loader() const;
    QString projectType() const;
    QVariantList projectTypes() const;
    QVariantList projects() const;
    bool searching() const;
    QString statusMessage() const;

    Q_INVOKABLE void setServerFolder(const QString &folder);
    Q_INVOKABLE void setProjectType(const QString &type);
    Q_INVOKABLE void setMinecraftVersion(const QString &version);
    Q_INVOKABLE void setLoader(const QString &loader);
    Q_INVOKABLE void search(const QString &query);
    Q_INVOKABLE void installProject(const QString &projectId);

  signals:
    void serverFolderChanged();
    void serverContextChanged();
    void filtersChanged();
    void projectsChanged();
    void searchingChanged();
    void statusMessageChanged();
    void installed(const QString &fileName);

  private:
    void refreshServerContext();
    void fetchProjectVersions(const QString &projectId);

    QString m_serverFolder;
    QString m_minecraftVersion;
    QString m_loader;
    QString m_projectType;
    QVariantList m_projects;
    bool m_searching = false;
    QString m_statusMessage;
    QNetworkAccessManager m_network;
};
