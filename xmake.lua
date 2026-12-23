add_rules("mode.debug", "mode.release")
add_rules("plugin.compile_commands.autoupdate", {outputdir = ".", lsp = "clangd"})

set_project("grassy")
set_version("0.1.0")
set_defaultmode("debug")

set_languages("c++20")

local mingw_qt = "/opt/mingw/qt-sdk/6.11.2/mingw_64"
local linux_qt = "/usr/lib/qt6"
local mingw_runtime = "/usr/x86_64-w64-mingw32/bin"
local is_mingw = is_plat("mingw")

if is_plat("linux") then
    set_config("qt", linux_qt)
elseif is_plat("mingw") then
    set_toolchains("mingw")
    add_syslinks("psapi", "iphlpapi")
end

target("puclua")
    set_kind("static")
    add_files("third_party/lua-5.4.8/src/*.c|lua.c|luac.c|onelua.c")
    add_includedirs("third_party/lua-5.4.8/src", {public = true})
    add_defines("LUA_COMPAT_5_2", "LUA_COMPAT_5_1")

local function grassy_common()
    add_rules("qt.quickapp")
    add_deps("puclua")
    add_frameworks("QtNetwork", "QtQuickControls2", "QtWidgets")
    add_files("src/**.hpp")
    add_files("src/**.cpp")
    add_files("src/qml.qrc")
    add_files("src/paper_bridge.qrc")
    add_defines("QT_QML_DEBUG", { mode = "debug" })

end

target("grassy")
    grassy_common()
    add_ldflags("-mconsole", { mode = "debug" })
    before_build(function(target)
        if is_mingw then
            local qt_root = get_config("qt") or ""
            local windows_qt_header = path.join(
                qt_root, "include", "QtGui", "qwindowdefs_win.h"
            )
            if not os.isfile(windows_qt_header) then
                raise("Invalid MinGW Qt SDK. Configure with --qt=" .. mingw_qt)
            end
        end

        os.execv("xmake", {"lua", "scripts/generate_qml_qrc.lua"})
        if is_mingw then
            target:data_set("qt.moc", path.absolute("scripts/moc-mingw.sh"))
            target:data_set("qt.rcc", path.absolute("scripts/rcc-no-compress.sh"))
        end
    end)

local function build_linux(mode, execv)
    local configure = {
        "f", "-v", "-c", "-p", "linux", "-m", mode,
        "--qt=" .. linux_qt,
        "-a", "x86_64",
    }
    local status = execv("xmake", configure)
    if status ~= 0 then
        raise("Linux configuration failed")
    end

    status = execv("xmake", {"build", "-v", "grassy"})
    if status ~= 0 then
        raise("Linux build failed")
    end

    if mode == "release" then
        local build_dir = path.join("build", "linux", "x86_64", mode)
        status = execv("bash", {
            path.absolute("scripts/package_linux.sh"),
            path.absolute(build_dir),
            path.absolute(path.join(build_dir, "grassy")),
            linux_qt,
        })
        if status ~= 0 then
            raise("AppImage packaging failed")
        end
    end
end

task("linux")
    set_menu({
        usage = "xmake linux",
        description = "Build Linux; release mode also creates an AppImage",
    })
    on_run(function()
        build_linux(get_config("mode") or "debug", os.execv)
    end)

task("mingw")
    set_menu({
        usage = "xmake mingw",
        description = "Configure, build, and stage the Windows MinGW target",
    })
    on_run(function()
        local mode = get_config("mode") or "debug"
        local build_dir = path.join("build", "mingw", "x86_64", mode)
        local dist_dir = path.join(build_dir, "dist")

        local configure = {
            "f", "-v", "-c", "-p", "mingw",
            "-m", mode,
            "--mingw=/usr",
            "--qt=" .. mingw_qt,
            "--qt_host=/usr/lib/qt6",
            "-a", "x86_64",
        }
        local status = os.execv("xmake", configure)
        if status ~= 0 then
            raise("MinGW configuration failed")
        end

        status = os.execv("xmake", {"build", "-v", "grassy"})
        if status ~= 0 then
            raise("MinGW build failed")
        end

        os.rm(dist_dir)
        os.mkdir(dist_dir)

        local function copy_files(source_dir, pattern, destination)
            for _, file in ipairs(os.files(path.join(source_dir, pattern))) do
                local relative_file = path.relative(file, source_dir)
                local destination_file = path.join(destination, relative_file)
                os.mkdir(path.directory(destination_file))
                os.cp(file, destination_file)
            end
        end

        copy_files(build_dir, "grassy.exe", dist_dir)
        copy_files(".", "qt.conf", dist_dir)
        -- Keep every Qt-side dependency beside the executable.  The Qt
        -- libraries are the obvious ones, but the SDK also ships DLLs such
        -- as d3dcompiler_47.dll and opengl32sw.dll that can be needed by
        -- Qt Quick on a clean Windows installation.
        copy_files(path.join(mingw_qt, "bin"), "*.dll", dist_dir)
        copy_files(mingw_runtime, "libgcc_s_seh-1.dll", dist_dir)
        copy_files(mingw_runtime, "libstdc++-6.dll", dist_dir)
        copy_files(mingw_runtime, "libwinpthread-1.dll", dist_dir)
        copy_files(path.join(mingw_qt, "qml"), "**", path.join(dist_dir, "qml"))
        copy_files(path.join(mingw_qt, "plugins"), "**", path.join(dist_dir, "plugins"))
    end)

task("appimage")
    set_menu({
        usage = "xmake appimage",
        description = "Build a self-contained x86_64 AppImage",
    })
    on_run(function()
        build_linux("release", os.execv)
    end)
