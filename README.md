# Grassy
Grassy - is just a minecraft server runner for the everyday person.

###### Downloading
Go to the releases page and download for your OS:
https://github.com/mhashirshahzad/grassy-qt/releases/latest

###### Requirements 
> [!NOTE]
> If you are using the AppImage or the static releases, they come bundled with the libraries (except java, since u need that for MC)
- Qt6
- opengl
- libc++
- java (installed and in path)

---
Notes to use this repository

# Developing :O
To compile you will need:
- cpp compiler (g++, clang++, mingw)
- xmake 
- Qt6 dev stuff 
- Qt6 libraries (.so and .dll)
- Lua (for debugging, altough lua is embedded into it too)

## Project layout

```text
src/**.cpp
contains all the backend code

qml/**.qml
contains the frontend

third_party/**
contains lua code which is embeded

scripts/**
contains utils to be used with or by xmake

```

## Build and run

Xmake uses debug mode by default for this project:

```sh
xmake
xmake run
```

For an optimized release build, select release mode when configuring, then
build:

```sh
xmake f -m release
xmake build
```

Switch back to the fast debug build with:

```sh
xmake f -m debug
```

## Windows build
Use the `mingw` task to cross-compile and stage the executable with its Qt and
MinGW runtime files:

```sh
xmake mingw
```

The task uses the Qt target SDK at
`/opt/mingw/qt-sdk/6.11.2/mingw_64` and the host Qt tools at
`/usr/lib/qt6`. Wine is used to run the matching Qt 6.11.2 MOC/RCC tools from
the target SDK. The staged application is written to
`build/mingw/x86_64/<mode>/dist`.

For manual configuration, pass the target SDK directory itself, not its parent:

```sh
xmake f -p mingw \
    --qt=/opt/mingw/qt-sdk/6.11.2/mingw_64 \
    --qt_host=/usr/lib/qt6 \
    -a x86_64
xmake build
```

## Shell integration
Xmake includes dynamic completion for tasks, options, targets, and project
configuration. Enable Xmake's shell integration once:

```sh
xmake update --integrate
```

Restart Fish, or source the profile installed by Xmake, to activate
completion for `xmake`.
