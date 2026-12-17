#include "servermetadata.hpp"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QSettings>

#include <lua.hpp>

namespace
{
const QByteArray ManagedBegin = "-- GRASSY-MANAGED-BEGIN\n";
const QByteArray ManagedEnd = "-- GRASSY-MANAGED-END\n";
const QByteArray LauncherBegin = "-- GRASSY-LAUNCHER-BEGIN\n";
const QByteArray LauncherEnd = "-- GRASSY-LAUNCHER-END\n";

QByteArray launcherScript()
{
    return R"lua(-- GRASSY-LAUNCHER-BEGIN
if ... == "--grassy-config-only" then return config end

local windows = package.config:sub(1, 1) == "\\"
local separator = windows and "\\" or "/"
local serverDirectory = (arg[0] or ""):match("^(.*)[/\\][^/\\]+$") or "."
local function exists(path)
    if not path:match("^[/\\]") and not path:match("^%a:[/\\]") then
        path = serverDirectory .. separator .. path
    end
    local file = io.open(path, "rb")
    if not file then return false end
    file:close()
    return true
end
local function quote(value)
    value = tostring(value)
    if windows then return '"' .. value:gsub('"', '\\"') .. '"' end
    return "'" .. value:gsub("'", "'\\''") .. "'"
end
local function run(arguments)
    local command = (windows and "cd /d " or "cd ") .. quote(serverDirectory) ..
                    " && " .. quote(config.launch.java_binary)
    for _, argument in ipairs(arguments) do
        command = command .. " " .. quote(argument)
    end
    print("Executing: " .. command)
    local success, _, code = os.execute(command)
    if success ~= true and success ~= 0 and code ~= 0 then os.exit(code or 1) end
end

local serverType = config.server.type:lower()
local argsFile = config.launch.args_file
if serverType == "forge" and argsFile == "" then
    local argsName = windows and "win_args.txt" or "unix_args.txt"
    argsFile = "libraries/net/minecraftforge/forge/" .. config.server.minecraft_version ..
               "-" .. config.server.loader_version .. "/" .. argsName
end
local installer, installerArguments, installedArtifact
if serverType == "forge" then
    installer = "forge-installer.jar"
    installerArguments = {"-jar", installer, "--installServer"}
    installedArtifact = argsFile
elseif serverType == "fabric" then
    installer = "fabric-installer.jar"
    installerArguments = {"-jar", installer, "server", "-mcversion",
                          config.server.minecraft_version, "-loader",
                          config.server.loader_version, "-downloadMinecraft"}
    installedArtifact = "fabric-server-launch.jar"
end
if installer and not exists(installedArtifact) then
    assert(exists(installer), installer .. " not found")
    print("Installing " .. serverType .. " server")
    run(installerArguments)
    assert(exists(installedArtifact), "installer output was not created")
end
local arguments = {}
for _, argument in ipairs(config.launch.jvm_arguments or {}) do
    arguments[#arguments + 1] = argument
end
local jar = config.launch.jar
if serverType == "fabric" and exists("fabric-server-launch.jar") and not exists(jar) then
    jar = "fabric-server-launch.jar"
end
if argsFile ~= "" then
    assert(exists(argsFile), "JVM arguments file not found: " .. argsFile)
    arguments[#arguments + 1] = "@" .. argsFile
else
    assert(exists(jar), "server JAR not found: " .. jar)
    table.insert(arguments, 1, "-Xmx" .. config.launch.maximum_memory)
    table.insert(arguments, 1, "-Xms" .. config.launch.minimum_memory)
    arguments[#arguments + 1] = "-jar"
    arguments[#arguments + 1] = jar
end
for _, argument in ipairs(config.launch.server_arguments or {"nogui"}) do
    arguments[#arguments + 1] = argument
end
run(arguments)
-- GRASSY-LAUNCHER-END
)lua";
}

QString luaError(lua_State *state)
{
    const char *message = lua_tostring(state, -1);
    return message ? QString::fromUtf8(message) : QStringLiteral("unknown Lua error");
}

void removeGlobal(lua_State *state, const char *name)
{
    lua_pushnil(state);
    lua_setglobal(state, name);
}

void instructionLimitHook(lua_State *state, lua_Debug *)
{
    auto **remaining = static_cast<qsizetype **>(lua_getextraspace(state));
    if (!remaining || !*remaining)
        return;

    **remaining -= 1000;
    if (**remaining <= 0)
        luaL_error(state, "grassy-meta.lua exceeded its instruction limit");
}

QString readStringField(lua_State *state, int table, const char *key, const QString &fallback,
                        QString &error)
{
    lua_getfield(state, table, key);
    QString value = fallback;
    if (!lua_isnil(state, -1))
    {
        if (lua_type(state, -1) == LUA_TSTRING)
            value = QString::fromUtf8(lua_tostring(state, -1));
        else
            error = QStringLiteral("grassy-meta.lua field '%1' must be a string.")
                        .arg(QString::fromLatin1(key));
    }
    lua_pop(state, 1);
    return value;
}

bool readBoolField(lua_State *state, int table, const char *key, bool fallback, QString &error)
{
    lua_getfield(state, table, key);
    bool value = fallback;
    if (!lua_isnil(state, -1))
    {
        if (lua_isboolean(state, -1))
            value = lua_toboolean(state, -1) != 0;
        else
            error = QStringLiteral("grassy-meta.lua field '%1' must be a boolean.")
                        .arg(QString::fromLatin1(key));
    }
    lua_pop(state, 1);
    return value;
}

void readStringArrayField(lua_State *state, int table, const char *key, QStringList &values,
                          QString &error)
{
    lua_getfield(state, table, key);
    if (lua_istable(state, -1))
    {
        values.clear();
        const int array = lua_absindex(state, -1);
        const size_t count = lua_rawlen(state, array);
        for (size_t index = 1; index <= count; ++index)
        {
            lua_rawgeti(state, array, static_cast<lua_Integer>(index));
            if (lua_type(state, -1) == LUA_TSTRING)
                values.append(QString::fromUtf8(lua_tostring(state, -1)));
            else
                error = QStringLiteral("grassy-meta.lua field '%1' must contain only strings.")
                            .arg(QString::fromLatin1(key));
            lua_pop(state, 1);
        }
    }
    else if (!lua_isnil(state, -1))
    {
        error = QStringLiteral("grassy-meta.lua field '%1' must be a table.")
                    .arg(QString::fromLatin1(key));
    }
    lua_pop(state, 1);
}

QByteArray luaString(const QString &value)
{
    QByteArray result("\"");
    const QByteArray utf8 = value.toUtf8();
    for (unsigned char character : utf8)
    {
        switch (character)
        {
        case '"':
            result += "\\\"";
            break;
        case '\\':
            result += "\\\\";
            break;
        case '\n':
            result += "\\n";
            break;
        case '\r':
            result += "\\r";
            break;
        case '\t':
            result += "\\t";
            break;
        default:
            if (character < 0x20)
                result += QStringLiteral("\\%1").arg(character, 3, 10, QLatin1Char('0')).toLatin1();
            else
                result += static_cast<char>(character);
            break;
        }
    }
    result += '"';
    return result;
}

QByteArray luaStringList(const QStringList &values)
{
    QByteArray result("{");
    for (qsizetype index = 0; index < values.size(); ++index)
    {
        if (index > 0)
            result += ", ";
        result += luaString(values.at(index));
    }
    result += '}';
    return result;
}

QByteArray managedConfig(const ServerMetadata &metadata)
{
    QByteArray config = "local config = {\n";
    config += "    server = { type = " + luaString(metadata.type) +
              ", minecraft_version = " + luaString(metadata.minecraftVersion) + ",\n";
    config += "        loader_version = " + luaString(metadata.loaderVersion) +
              ", installer_version = " + luaString(metadata.installerVersion) + " },\n";
    config += QStringLiteral("    state = { installed = %1, installed_at = ")
                  .arg(metadata.installed ? QStringLiteral("true") : QStringLiteral("false"))
                  .toUtf8() +
              luaString(metadata.installedAt) + " },\n";
    config += "    launch = { args_file = " + luaString(metadata.argsFile) +
              ", jar = " + luaString(metadata.jar) + ", java_binary = " +
              luaString(metadata.javaBinary) + ",\n";
    config += "        minimum_memory = " + luaString(metadata.minimumMemory) +
              ", maximum_memory = " + luaString(metadata.maximumMemory) + ",\n";
    config += "        jvm_arguments = " + luaStringList(metadata.jvmArguments) +
              ", server_arguments = " + luaStringList(metadata.serverArguments) + " },\n";
    config += "}\n";
    return config;
}

QString legacyMetadataPath(const QString &folder)
{
    return QDir(folder).filePath(QStringLiteral("grassy-meta.ini"));
}

QString luaMetadataPath(const QString &folder)
{
    return QDir(folder).filePath(QStringLiteral("grassy-meta.lua"));
}

ServerMetadata readLegacyMetadata(const QString &folder)
{
    ServerMetadata metadata;
    QSettings settings(legacyMetadataPath(folder), QSettings::IniFormat);
    metadata.type = settings.value(QStringLiteral("server/type"), metadata.type).toString();
    metadata.minecraftVersion =
        settings.value(QStringLiteral("server/minecraft_version")).toString();
    metadata.loaderVersion = settings.value(QStringLiteral("server/loader_version")).toString();
    metadata.installerVersion =
        settings.value(QStringLiteral("server/installer_version")).toString();
    metadata.installed =
        settings.value(QStringLiteral("state/installed"), metadata.installed).toBool();
    metadata.installedAt = settings.value(QStringLiteral("state/installed_at")).toString();
    metadata.argsFile = settings.value(QStringLiteral("launch/args_file")).toString();
    metadata.jar = settings.value(QStringLiteral("launch/jar"), metadata.jar).toString();
    metadata.javaBinary =
        settings.value(QStringLiteral("launch/java_binary"), metadata.javaBinary).toString();
    metadata.minimumMemory =
        settings.value(QStringLiteral("launch/minimum_memory"), metadata.minimumMemory).toString();
    metadata.maximumMemory =
        settings.value(QStringLiteral("launch/maximum_memory"), metadata.maximumMemory).toString();
    return metadata;
}

void openRestrictedLibraries(lua_State *state)
{
    luaL_requiref(state, LUA_GNAME, luaopen_base, 1);
    lua_pop(state, 1);
    luaL_requiref(state, LUA_TABLIBNAME, luaopen_table, 1);
    lua_pop(state, 1);
    luaL_requiref(state, LUA_STRLIBNAME, luaopen_string, 1);
    lua_pop(state, 1);
    luaL_requiref(state, LUA_MATHLIBNAME, luaopen_math, 1);
    lua_pop(state, 1);
    luaL_requiref(state, LUA_UTF8LIBNAME, luaopen_utf8, 1);
    lua_pop(state, 1);

    for (const char *name :
         {"dofile", "loadfile", "load", "collectgarbage", "coroutine", "require"})
        removeGlobal(state, name);
}
} // namespace

ServerMetadata readServerMetadata(const QString &serverFolder)
{
    const QString path = luaMetadataPath(serverFolder);
    if (!QFile::exists(path))
        return readLegacyMetadata(serverFolder);

    ServerMetadata metadata;
    lua_State *state = luaL_newstate();
    if (!state)
    {
        metadata.error = QStringLiteral("Could not create Lua state.");
        return metadata;
    }

    openRestrictedLibraries(state);
    qsizetype remainingInstructions = 1'000'000;
    *static_cast<qsizetype **>(lua_getextraspace(state)) = &remainingInstructions;
    lua_sethook(state, instructionLimitHook, LUA_MASKCOUNT, 1000);

    const QByteArray encodedPath = QFile::encodeName(path);
    if (luaL_loadfile(state, encodedPath.constData()) != LUA_OK)
    {
        metadata.error = QStringLiteral("Could not load grassy-meta.lua: %1").arg(luaError(state));
        lua_close(state);
        return metadata;
    }
    lua_pushliteral(state, "--grassy-config-only");
    if (lua_pcall(state, 1, 1, 0) != LUA_OK)
    {
        metadata.error = QStringLiteral("Could not load grassy-meta.lua: %1").arg(luaError(state));
        lua_close(state);
        return metadata;
    }

    if (!lua_istable(state, -1))
    {
        metadata.error = QStringLiteral("grassy-meta.lua must return a configuration table.");
        lua_close(state);
        return metadata;
    }

    const int config = lua_absindex(state, -1);
    lua_getfield(state, config, "server");
    if (!lua_istable(state, -1))
    {
        metadata.error = QStringLiteral("grassy-meta.lua must return a 'server' table.");
        lua_close(state);
        return metadata;
    }
    const int server = lua_absindex(state, -1);
    metadata.type = readStringField(state, server, "type", metadata.type, metadata.error);
    metadata.minecraftVersion = readStringField(state, server, "minecraft_version",
                                                metadata.minecraftVersion, metadata.error);
    metadata.loaderVersion =
        readStringField(state, server, "loader_version", metadata.loaderVersion, metadata.error);
    metadata.installerVersion = readStringField(state, server, "installer_version",
                                                metadata.installerVersion, metadata.error);
    lua_pop(state, 1);

    lua_getfield(state, config, "state");
    if (lua_istable(state, -1))
    {
        const int stateTable = lua_absindex(state, -1);
        metadata.installed =
            readBoolField(state, stateTable, "installed", metadata.installed, metadata.error);
        metadata.installedAt = readStringField(state, stateTable, "installed_at",
                                               metadata.installedAt, metadata.error);
    }
    lua_pop(state, 1);

    lua_getfield(state, config, "launch");
    if (!lua_istable(state, -1))
    {
        metadata.error = QStringLiteral("grassy-meta.lua must return a 'launch' table.");
        lua_close(state);
        return metadata;
    }
    const int launch = lua_absindex(state, -1);
    metadata.argsFile =
        readStringField(state, launch, "args_file", metadata.argsFile, metadata.error);
    metadata.jar = readStringField(state, launch, "jar", metadata.jar, metadata.error);
    metadata.javaBinary =
        readStringField(state, launch, "java_binary", metadata.javaBinary, metadata.error);
    metadata.minimumMemory =
        readStringField(state, launch, "minimum_memory", metadata.minimumMemory, metadata.error);
    metadata.maximumMemory =
        readStringField(state, launch, "maximum_memory", metadata.maximumMemory, metadata.error);
    readStringArrayField(state, launch, "jvm_arguments", metadata.jvmArguments, metadata.error);
    readStringArrayField(state, launch, "server_arguments", metadata.serverArguments,
                         metadata.error);
    lua_close(state);
    return metadata;
}

bool writeServerMetadata(const QString &serverFolder, const ServerMetadata &metadata)
{
    const QString path = luaMetadataPath(serverFolder);
    QByteArray contents;
    QFile file(path);
    if (QFile::exists(path))
    {
        if (!file.open(QIODevice::ReadOnly))
            return false;
        contents = file.readAll();
        file.close();

        const qsizetype begin = contents.indexOf(ManagedBegin);
        const qsizetype end =
            begin < 0 ? -1 : contents.indexOf(ManagedEnd, begin + ManagedBegin.size());
        if (begin < 0 || end < 0)
        {
            qWarning().noquote() << "Cannot update grassy-meta.lua without managed markers:"
                                 << path;
            return false;
        }
        contents.replace(begin + ManagedBegin.size(), end - begin - ManagedBegin.size(),
                         managedConfig(metadata));

        const qsizetype launcherBegin = contents.indexOf(LauncherBegin);
        const qsizetype launcherEnd =
            launcherBegin < 0
                ? -1
                : contents.indexOf(LauncherEnd, launcherBegin + LauncherBegin.size());
        if (launcherBegin >= 0 && launcherEnd >= 0)
        {
            contents.replace(launcherBegin, launcherEnd + LauncherEnd.size() - launcherBegin,
                             launcherScript());
        }
        else
        {
            const qsizetype updatedEnd = contents.indexOf(ManagedEnd);
            const qsizetype legacyReturn =
                contents.indexOf("return config", updatedEnd + ManagedEnd.size());
            if (legacyReturn >= 0)
                contents.replace(legacyReturn, contents.size() - legacyReturn, launcherScript());
            else
                contents += "\n" + launcherScript();
        }

        if (!contents.startsWith("#!/usr/bin/env lua\n"))
            contents.prepend("#!/usr/bin/env lua\n");
    }
    else
    {
        contents = "#!/usr/bin/env lua\n";
        contents += "-- Grassy server settings. The app updates the managed section below.\n";
        contents += ManagedBegin;
        contents += managedConfig(metadata);
        contents += ManagedEnd;
        contents += "\n-- Add custom Lua settings here; `config` is available.\n";
        contents += launcherScript();
    }

    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly) || output.write(contents) != contents.size() ||
        !output.commit())
        return false;

#ifndef Q_OS_WIN
    QFileDevice::Permissions permissions = QFile::permissions(path);
    permissions |= QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther;
    if (!QFile::setPermissions(path, permissions))
    {
        qWarning().noquote() << "Could not make grassy-meta.lua executable:" << path;
        return false;
    }
#endif

    const QString legacyPath = legacyMetadataPath(serverFolder);
    if (QFile::exists(legacyPath) && !QFile::remove(legacyPath))
    {
        qWarning().noquote() << "Could not remove legacy metadata file:" << legacyPath;
        return false;
    }
    return true;
}
