#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
temporary="$(mktemp -d)"
trap 'rm -rf "$temporary"' EXIT

mkdir -p "$temporary/classes"
javac --release 8 -Xlint:-options -d "$temporary/classes" \
    "$root/stubs/org/bukkit/plugin/java/JavaPlugin.java" \
    "$root/src/dev/grassy/bridge/GrassyPaperBridge.java" \
    "$root/src/dev/grassy/bridge/GrassyPaperAdapter.java"

jar --create --file "$root/grassy-completion-bridge.jar" \
    -C "$temporary/classes" dev/grassy/bridge \
    -C "$root" plugin.yml
