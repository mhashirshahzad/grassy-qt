#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 3 ]]; then
    echo "Usage: package_linux.sh BUILD_DIR EXECUTABLE QT_ROOT" >&2
    exit 2
fi

build_dir="$(cd "$1" && pwd)"
executable="$(realpath "$2")"
qt_root="$(realpath "$3")"
repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
appdir="$build_dir/grassy.AppDir"

if [[ ! -f "$executable" ]]; then
    echo "Linux executable not found: $executable" >&2
    exit 1
fi

linuxdeploy="$repo_root/third_party/linuxdeploy-x86_64.AppImage"
appimagetool="$repo_root/third_party/appimagetool-x86_64.AppImage"
if [[ ! -f "$linuxdeploy" ]]; then
    echo "Bundled linuxdeploy not found: $linuxdeploy" >&2
    exit 1
fi

if [[ ! -f "$appimagetool" ]]; then
    echo "Bundled appimagetool not found: $appimagetool" >&2
    exit 1
fi

if [[ ! -d "$qt_root/plugins" || ! -d "$qt_root/qml" ]]; then
    echo "Qt plugins or QML modules not found under: $qt_root" >&2
    exit 1
fi

wayland_found=false
for plugin in libqwayland.so libqwayland-egl.so libqwayland-generic.so; do
    if [[ -f "$qt_root/plugins/platforms/$plugin" ]]; then
        wayland_found=true
    fi
done
if [[ "$wayland_found" != true ]]; then
    echo "Qt Wayland platform plugins are not installed; this package will not support Wayland." >&2
fi

chmod +x "$linuxdeploy"
chmod +x "$appimagetool"

rm -rf -- "$appdir"
mkdir -p "$appdir/usr/bin"
cp "$repo_root/scripts/grassy/AppRun" "$appdir/AppRun"
cp "$repo_root/scripts/grassy/grassy.desktop" "$appdir/grassy.desktop"
cp "$repo_root/scripts/grassy/grassy-icon.png" "$appdir/grassy.png"
cp "$repo_root/qt.conf" "$appdir/usr/bin/qt.conf"
cp -a "$qt_root/plugins" "$appdir/usr/bin/plugins"
cp -a "$qt_root/qml" "$appdir/usr/bin/qml"
chmod +x "$appdir/AppRun"

export NO_STRIP=1

args=(
    --appdir "$appdir"
    --executable "$executable"
    --deploy-deps-only "$appdir/usr/bin/plugins"
    --deploy-deps-only "$appdir/usr/bin/qml"
    --desktop-file "$appdir/grassy.desktop"
    --icon-file "$appdir/grassy.png"
    --custom-apprun "$repo_root/scripts/grassy/AppRun"
)

declare -A bundled_platform_libraries=()
for plugin in "$qt_root"/plugins/platforms/libqxcb.so \
              "$qt_root"/plugins/platforms/libqwayland*.so; do
    [[ -f "$plugin" ]] || continue
    while IFS= read -r library; do
        case "$(basename "$library")" in
            libX11*.so*|libxcb*.so*|libwayland*.so*)
                if [[ -z "${bundled_platform_libraries[$library]:-}" ]]; then
                    args+=(--library "$library")
                    bundled_platform_libraries["$library"]=1
                fi
                ;;
        esac
    done < <(ldd "$plugin" | awk '$2 == "=>" && $3 ~ /^\// { print $3 }')
done

"$linuxdeploy" --appimage-extract-and-run "${args[@]}"

"$appimagetool" --appimage-extract-and-run \
    "$appdir" "$build_dir/grassy-x86_64.AppImage"
