#!/bin/sh
export WINEDEBUG=-all
exec wine /opt/mingw/qt-sdk/6.11.2/mingw_64/bin/rcc.exe --no-compress "$@"
