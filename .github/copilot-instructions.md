# Copilot instructions

## Project architecture

Grassy is a Qt 6 desktop Minecraft server manager. The UI is QML and the application/backend is C++20; Xmake builds the app and embeds QML and assets as Qt resources.

- `src/main.cpp` creates the shared `Utils`, `ServerModel`, and `ServerFilterModel` objects, exposes them to QML as `utils` and `serverModel`, registers `ServerRunner` and `ServerDownloader` as `Grassy 1.0` types, and loads `qrc:/Main.qml`.
- `src/models/` owns the server list and filesystem-backed server configuration. `ServerFilterModel` is a proxy over `ServerModel`; it supplies search filtering while forwarding server actions.
- `src/runner/ServerRunner` is instantiated by server windows and manages each Java server process through `QProcess`. Keep process interaction asynchronous and use Qt signals rather than blocking waits on the GUI thread.
- Each server's concise `grassy-meta.lua` is both its launch configuration and executable launcher (`#!/usr/bin/env lua`). Grassy executes it through its bundled PUC Lua 5.4.8 runtime using internal `--run-lua` mode and supervises it with `QProcess`; direct terminal execution uses the user's system Lua. Do not generate separate `.sh`/`.bat` launchers.
- The Players tab gets its data from `ServerRunner`: UUID names come from `usercache.json` (with `ops.json` as fallback), online state refreshes on button requests and join/leave log events using the console `/list` response, and compressed player NBT is read from `playerdata` under the `level-name` world. Manual refresh flushes the server save before rereading data. The QML view currently renders main-inventory and hotbar slots as text labels.
- `src/core/` contains shared configuration, theme, logging, metadata, script, and utility behavior; `src/downloader/` handles server downloads.
- `qml/` contains the main window, reusable components, popups, runner windows, and the `Grassy.Theme` singleton. Theme palette values come from `utils`; use `Theme` tokens for UI colors. QML module exports are declared in each module's `qmldir`.
- `scripts/generate_qml_qrc.lua` regenerates `src/qml.qrc` from QML, module metadata, icons, themes, and fonts before each build. Do not hand-maintain the generated resource list.

## Build, run, and checks

Run these commands from the repository root:

```sh
xmake
xmake run
xmake f -m release
xmake build
xmake f -m debug
xmake live-reload
```

`xmake` builds the default debug target. `xmake live-reload` watches source/resource changes and rebuilds then restarts the app; it is not QML hot reload because QML is embedded in the resource bundle.

There is currently no automated test suite or test target, so there is no single-test command. No dedicated lint target is configured. C++ formatting follows `.clang-format` (LLVM-based, four-space indentation, Allman braces); format changed C++ files with `clang-format -i <files>`. QML formatting is available through `qmlformat`; `.helix/qmlformat-stdin` is a stdin-to-formatted-output wrapper.

## Code conventions

- C++ uses C++20 and Qt naming conventions: `PascalCase` types, `camelCase` methods/variables, and `m_` private members. Headers use `#pragma once`; pass Qt types by `const` reference where appropriate.
- For mutable QML-facing `Q_PROPERTY` values, provide a `NOTIFY` signal; use `CONSTANT` for immutable values. Expose methods with `Q_INVOKABLE` only when QML needs to call them. Use QObject parenting or explicit RAII for owned allocations, and the typed Qt `connect` syntax.
- QML components should declare concrete property types, use `required property` for model delegate inputs, and communicate with other components through properties/signals rather than assumptions about globals. Keep UI colors on `Theme` tokens and follow the existing component organization.
- Keep QML property declarations, signals, layout/visual properties, child objects, states, and helper functions in the order used by existing components. Keep interaction animations brief, typically 100–180 ms.
- When adding icons, update `scripts/install_icons.lua` and run `xmake lua scripts/install_icons.lua`; the next build regenerates the resource list.
