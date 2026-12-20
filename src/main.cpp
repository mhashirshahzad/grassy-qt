#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QKeyEvent>
#include <QTimer>
#include <cstdio>
#include <cstring>
#include <functional>
#include <utility>
#include <QQmlContext>
#include <QQmlApplicationEngine>
#include <QtQuickControls2/QQuickStyle>
#include <QtQml/qqml.h>
#include <lua.hpp>

#include "models/serverfiltermodel.hpp"
#include "models/servermodel.hpp"
#include "runner/serverrunner.hpp"
#include "downloader/serverdownloader.hpp"
#include "core/utils.hpp"
#include "core/logging.hpp"

namespace
{
class QmlReloadFilter final : public QObject
{
  public:
    explicit QmlReloadFilter(std::function<void()> reload, QObject *parent = nullptr)
        : QObject(parent), m_reload(std::move(reload))
    {
    }

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        Q_UNUSED(watched);
        if (event->type() == QEvent::KeyPress)
        {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_R &&
                keyEvent->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier))
            {
                m_reload();
                return true;
            }
        }
        return false;
    }

  private:
    std::function<void()> m_reload;
};

int runLuaScript(int argc, char *argv[])
{
    lua_State *state = luaL_newstate();
    if (!state)
    {
        std::fputs("grassy: could not create Lua state\n", stderr);
        return 1;
    }

    luaL_openlibs(state);
    lua_createtable(state, argc - 3, 0);
    lua_pushstring(state, argv[2]);
    lua_rawseti(state, -2, 0);
    for (int index = 3; index < argc; ++index)
    {
        lua_pushstring(state, argv[index]);
        lua_rawseti(state, -2, index - 2);
    }
    lua_setglobal(state, "arg");

    if (luaL_loadfile(state, argv[2]) != LUA_OK ||
        lua_pcall(state, 0, LUA_MULTRET, 0) != LUA_OK)
    {
        const char *message = lua_tostring(state, -1);
        std::fprintf(stderr, "grassy: %s\n", message ? message : "unknown Lua error");
        lua_close(state);
        return 1;
    }

    lua_close(state);
    return 0;
}
} // namespace

int main(int argc, char *argv[])
{
    if (argc > 1 && std::strcmp(argv[1], "--run-lua") == 0)
    {
        if (argc < 3)
        {
            std::fputs("usage: grassy --run-lua <script.lua>\n", stderr);
            return 2;
        }
        return runLuaScript(argc, argv);
    }

#ifdef Q_OS_WIN
    qInstallMessageHandler(
        [](QtMsgType, const QMessageLogContext &, const QString &message)
        {
            const QByteArray utf8Message = message.toUtf8();
            std::fwrite(utf8Message.constData(), 1, utf8Message.size(), stderr);
            std::fputc('\n', stderr);
            std::fflush(stderr);
        });
#endif
    GRASSY_INFO() << "Running grassy...";
    QApplication app(argc, argv);
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    // Use Qt's platform-specific config location for settings.ini and themes/.
    app.setOrganizationName("grassy");
    app.setApplicationName("grassy");

    QQmlApplicationEngine engine;
    QList<QQmlError> loadErrors;
    Utils utils;
    utils.refreshPublicIp();
    ServerModel serverModel;
    ServerFilterModel filteredServerModel;
    filteredServerModel.setSourceModel(&serverModel);

    engine.rootContext()->setContextProperty(QStringLiteral("utils"), &utils);
    engine.rootContext()->setContextProperty(QStringLiteral("serverModel"), &filteredServerModel);
    qmlRegisterType<ServerRunner>("Grassy", 1, 0, "ServerRunner");
    qmlRegisterType<ServerDownloader>("Grassy", 1, 0, "ServerDownloader");
    QObject::connect(&engine, &QQmlApplicationEngine::warnings,
                     [&loadErrors](const QList<QQmlError> &warnings)
                     {
                         loadErrors.append(warnings);
                         for (const QQmlError &warning : warnings)
                             qWarning().noquote() << warning.toString();
                     });
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated,
                     [](QObject *object, const QUrl &url)
                     {
                         if (!object)
                             qWarning() << "Failed to create QML object:" << url;
                     });
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty())
    {
        qCritical() << "QML root object was not created";
        for (const QQmlError &error : loadErrors)
            qCritical().noquote() << error.toString();
        return -1;
    }

#ifdef QT_QML_DEBUG
    auto *reloadFilter = new QmlReloadFilter(
        [&engine]
        {
            const QList<QObject *> roots = engine.rootObjects();
            for (QObject *root : roots)
                root->deleteLater();

            engine.clearComponentCache();
            QTimer::singleShot(0, &engine,
                               [&engine] { engine.load(QUrl(QStringLiteral("qrc:/Main.qml"))); });
        },
        &app);
    app.installEventFilter(reloadFilter);
#endif

    return app.exec();
}
