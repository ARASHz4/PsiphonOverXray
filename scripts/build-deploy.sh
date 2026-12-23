#!/usr/bin/env bash
# Build + deploy PsiphonOverXray (macOS primary; Linux builds without deployqt).
#
# Usage:
#   scripts/build-deploy.sh [--configure] [--skip-tests] [--skip-deploy]
#                           [--allow-missing-helpers] [--launch-test]
#
# Environment overrides:
#   QT_PREFIX   Qt installation prefix (default: derived from qmake on PATH;
#               this machine's SDK path is only a fallback)
#   BUILD_DIR   build directory (default: ./build)
#   BUILD_TYPE  CMake build type (default: Release)
#   JOBS        parallel jobs (default: sysctl/nproc, fallback 4)
#   TUN2PROXY_VERSION  tun2proxy release to fetch when resources/tun2proxy
#               is missing (default: 0.8.10)
#   XRAY_VERSION / SINGBOX_VERSION  releases to fetch when resources/xray /
#               resources/sing-box are missing (defaults: v26.12.22 / 1.14.10)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
cd "$ROOT"

CONFIGURE=0
SKIP_TESTS=0
SKIP_DEPLOY=0
ALLOW_MISSING_HELPERS=0
LAUNCH_TEST=0
for arg in "$@"; do
    case "$arg" in
        --configure) CONFIGURE=1 ;;
        --skip-tests) SKIP_TESTS=1 ;;
        --skip-deploy) SKIP_DEPLOY=1 ;;
        --allow-missing-helpers) ALLOW_MISSING_HELPERS=1 ;;
        --launch-test) LAUNCH_TEST=1 ;;
        -h|--help)
            sed -n '2,15p' "$0"
            exit 0
            ;;
        *)
            echo "Unknown option: $arg (try --help)" >&2
            exit 2
            ;;
    esac
done

OS="$(uname -s)"
case "$OS" in
    Darwin) PLATFORM=macos ;;
    Linux) PLATFORM=linux ;;
    *)
        echo "build-deploy.sh supports macOS and Linux hosts (got $OS)." >&2
        echo "On Windows use cmake + windeployqt directly (see README)." >&2
        exit 1
        ;;
esac

# --- Locate Qt / CMake -----------------------------------------------------
# Priority: $QT_PREFIX env, then qmake on PATH (the normal case once the Qt
# bin dir is on PATH), then common install locations as a fallback for
# non-interactive shells that never sourced ~/.zshrc. No machine-specific
# paths: this script is meant to run on any developer machine.
if [ -z "${QT_PREFIX:-}" ]; then
    if command -v qmake6 >/dev/null 2>&1; then
        QT_PREFIX="$(dirname "$(dirname "$(command -v qmake6)")")"
    elif command -v qmake >/dev/null 2>&1; then
        QT_PREFIX="$(dirname "$(dirname "$(command -v qmake)")")"
    else
        for cand in "$HOME"/Qt/[0-9]* "$HOME"/Qt/*/macos "$HOME"/Qt/* \
                    /opt/Qt /usr/local/Qt /opt/homebrew/opt/qt; do
            if [ -x "$cand/bin/qmake" ]; then
                QT_PREFIX="$cand"
                break
            fi
        done
    fi
fi
if [ -z "${QT_PREFIX:-}" ] || [ ! -x "$QT_PREFIX/bin/qmake" ]; then
    echo "Qt not found. Add its bin dir to PATH or set QT_PREFIX to the Qt prefix." >&2
    exit 1
fi
export PATH="$QT_PREFIX/bin:$PATH"
# Common CMake locations, only consulted when cmake is not on PATH already.
if ! command -v cmake >/dev/null 2>&1; then
    for cand in "$(dirname "$(dirname "$QT_PREFIX")")/Tools/CMake/CMake.app/Contents/bin" \
                "$HOME/Qt/Tools/CMake/CMake.app/Contents/bin" \
                "/Applications/CMake.app/Contents/bin" \
                "/opt/homebrew/bin"; do
        if [ -x "$cand/cmake" ]; then
            export PATH="$cand:$PATH"
            break
        fi
    done
fi
command -v cmake >/dev/null 2>&1 || { echo "cmake not found on PATH." >&2; exit 1; }

JOBS="${JOBS:-}"
if [ -z "$JOBS" ]; then
    JOBS="$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)"
fi

VERSION="$(sed -n 's/.*project(PsiphonOverXray VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt | head -1)"
echo "== PsiphonOverXray ${VERSION:-?} | platform=$PLATFORM | Qt=$QT_PREFIX | jobs=$JOBS"

# --- Helper binaries (not in git): fetch official releases when missing --
# xray, sing-box and tun2proxy are auto-fetched below (before configure, so
# CMake's POST_BUILD copy rules also pick them up). psiphon-tunnel-core has
# no official prebuilt download: build it from the official Psiphon source
# with Go and place it in resources/ manually (see README).
HELPERS=(xray sing-box psiphon-tunnel-core)
OPTIONAL_HELPERS=(tun2proxy)

fetch_xray() {
    [ -f resources/xray ] && return 0
    local ver="${XRAY_VERSION:-v26.12.22}" asset url tmp
    case "$PLATFORM/$(uname -m)" in
        macos/arm64|macos/aarch64) asset="Xray-macos-arm64-v8a.zip" ;;
        macos/x86_64) asset="Xray-macos-64.zip" ;;
        linux/arm64|linux/aarch64) asset="Xray-linux-arm64-v8a.zip" ;;
        linux/x86_64) asset="Xray-linux-64.zip" ;;
        *)
            echo "WARNING: unsupported platform/arch for xray fetch: $PLATFORM/$(uname -m)" >&2
            return 1
            ;;
    esac
    url="https://github.com/XTLS/Xray-core/releases/download/${ver}/${asset}"
    tmp="$(mktemp -d)"
    echo "== Fetching xray ${ver} (${asset}) -> resources/xray"
    if curl -fsSL --retry 3 -o "$tmp/xray.zip" "$url" \
        && python3 -c 'import sys,zipfile; zipfile.ZipFile(sys.argv[1]).extract("xray", sys.argv[2])' "$tmp/xray.zip" "$tmp" \
        && cp "$tmp/xray" resources/xray; then
        chmod +x resources/xray
        rm -rf "$tmp"
        return 0
    fi
    rm -rf "$tmp"
    echo "WARNING: failed to fetch xray from $url" >&2
    return 1
}

fetch_singbox() {
    [ -f resources/sing-box ] && return 0
    local ver="${SINGBOX_VERSION:-1.14.10}" asset url tmp bin
    case "$PLATFORM/$(uname -m)" in
        macos/arm64|macos/aarch64) asset="sing-box-${ver}-darwin-arm64.tar.gz" ;;
        macos/x86_64) asset="sing-box-${ver}-darwin-amd64.tar.gz" ;;
        linux/arm64|linux/aarch64) asset="sing-box-${ver}-linux-arm64.tar.gz" ;;
        linux/x86_64) asset="sing-box-${ver}-linux-amd64.tar.gz" ;;
        *)
            echo "WARNING: unsupported platform/arch for sing-box fetch: $PLATFORM/$(uname -m)" >&2
            return 1
            ;;
    esac
    url="https://github.com/SagerNet/sing-box/releases/download/v${ver}/${asset}"
    tmp="$(mktemp -d)"
    echo "== Fetching sing-box ${ver} (${asset}) -> resources/sing-box"
    if curl -fsSL --retry 3 -o "$tmp/sing-box.tar.gz" "$url" \
        && tar -xzf "$tmp/sing-box.tar.gz" -C "$tmp"; then
        bin="$(find "$tmp" -name sing-box -type f | head -1)"
        if [ -n "$bin" ] && cp "$bin" resources/sing-box; then
            chmod +x resources/sing-box
            rm -rf "$tmp"
            return 0
        fi
    fi
    rm -rf "$tmp"
    echo "WARNING: failed to fetch sing-box from $url" >&2
    return 1
}

fetch_xray || true
fetch_singbox || true

MISSING_HELPERS=()
for h in "${HELPERS[@]}"; do
    [ -f "resources/$h" ] || MISSING_HELPERS+=("$h")
done
if [ "${#MISSING_HELPERS[@]}" -gt 0 ]; then
    echo "WARNING: missing helper binaries in resources/: ${MISSING_HELPERS[*]}" >&2
    echo "xray/sing-box are fetched automatically above when downloadable;" >&2
    echo "psiphon-tunnel-core must be built from source and placed there manually (see README)." >&2
    if [ "$ALLOW_MISSING_HELPERS" -ne 1 ]; then
        echo "Aborting deploy check; rerun with --allow-missing-helpers to build anyway." >&2
        exit 1
    fi
fi
# tun2proxy must always ship in the bundle (the tun2proxy TUN engine needs
# it at runtime): fetch the official release binary when missing. This runs
# BEFORE configure so CMake's POST_BUILD copy rule picks the file up too.
# Override the version with TUN2PROXY_VERSION.
ensure_tun2proxy() {
    [ -f resources/tun2proxy ] && return 0
    local ver="${TUN2PROXY_VERSION:-0.8.10}" arch asset url tmp
    case "$(uname -m)" in
        arm64|aarch64) arch=aarch64 ;;
        x86_64|amd64) arch=x86_64 ;;
        *)
            echo "WARNING: unsupported arch $(uname -m); cannot fetch tun2proxy." >&2
            return 1
            ;;
    esac
    case "$PLATFORM" in
        macos) asset="tun2proxy-${arch}-apple-darwin.zip" ;;
        linux) asset="tun2proxy-${arch}-unknown-linux-musl.zip" ;;
        *) return 1 ;;
    esac
    url="https://github.com/tun2proxy/tun2proxy/releases/download/v${ver}/${asset}"
    tmp="$(mktemp -d)"
    echo "== Fetching tun2proxy ${ver} (${asset}) -> resources/tun2proxy"
    if curl -fsSL --retry 3 -o "$tmp/tun2proxy.zip" "$url" \
        && python3 -c 'import sys,zipfile; zipfile.ZipFile(sys.argv[1]).extract("tun2proxy-bin", sys.argv[2])' "$tmp/tun2proxy.zip" "$tmp" \
        && cp "$tmp/tun2proxy-bin" resources/tun2proxy; then
        chmod +x resources/tun2proxy
        rm -rf "$tmp"
        return 0
    fi
    rm -rf "$tmp"
    echo "WARNING: failed to fetch tun2proxy from $url" >&2
    return 1
}
if ! ensure_tun2proxy; then
    if [ "$ALLOW_MISSING_HELPERS" -ne 1 ]; then
        echo "Aborting: tun2proxy is required in the bundle; place it at resources/tun2proxy manually or rerun with --allow-missing-helpers." >&2
        exit 1
    fi
    echo "WARNING: continuing without tun2proxy (--allow-missing-helpers)." >&2
fi

# --- Configure --------------------------------------------------------------
if [ "$CONFIGURE" -eq 1 ] || [ ! -f "$BUILD_DIR/CMakeCache.txt" ]; then
    echo "== Configuring (CMAKE_PREFIX_PATH=$QT_PREFIX, $BUILD_TYPE)"
    cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE="$BUILD_TYPE" -DCMAKE_PREFIX_PATH="$QT_PREFIX"
fi

# --- Build ------------------------------------------------------------------
echo "== Building"
cmake --build "$BUILD_DIR" -j "$JOBS"

# --- Tests ------------------------------------------------------------------
if [ "$SKIP_TESTS" -ne 1 ]; then
    echo "== Running tests"
    ctest --test-dir "$BUILD_DIR" --output-on-failure
fi

# --- Deploy -----------------------------------------------------------------
APP="$BUILD_DIR/PsiphonOverXray.app"
EXE="$BUILD_DIR/PsiphonOverXray"

if [ "$PLATFORM" = macos ]; then
    [ -d "$APP" ] || { echo "Bundle not found: $APP" >&2; exit 1; }
    if [ "$SKIP_DEPLOY" -ne 1 ]; then
        echo "== Deploying Qt runtime into the bundle (macdeployqt -qmldir=qml)"
        # -qmldir=qml is REQUIRED: without it the bundle has no QML modules
        # and the app exits immediately with "module is not installed".
        "$QT_PREFIX/bin/macdeployqt" "$APP" -qmldir=qml
        echo "== Copying helper binaries into Contents/Resources"
        for h in "${HELPERS[@]}" "${OPTIONAL_HELPERS[@]}"; do
            if [ -f "resources/$h" ]; then
                cp -f "resources/$h" "$APP/Contents/Resources/$h"
                chmod +x "$APP/Contents/Resources/$h"
            fi
        done
        echo "== Signing (ad-hoc)"
        codesign --force --deep -s - "$APP"
    fi
    echo "== Bundle contents (helpers):"
    ls -lh "$APP/Contents/Resources/" | grep -E "xray|sing-box|psiphon" || echo "  (none)"
    TARGET="$APP"
else
    [ -x "$EXE" ] || { echo "Executable not found: $EXE" >&2; exit 1; }
    if [ "$SKIP_DEPLOY" -ne 1 ]; then
        echo "== Copying helper binaries next to the executable"
        mkdir -p "$BUILD_DIR/resources"
        for h in "${HELPERS[@]}" "${OPTIONAL_HELPERS[@]}"; do
            if [ -f "resources/$h" ]; then
                cp -f "resources/$h" "$BUILD_DIR/$h"
                cp -f "resources/$h" "$BUILD_DIR/resources/$h"
                chmod +x "$BUILD_DIR/$h" "$BUILD_DIR/resources/$h"
            fi
        done
        echo "NOTE: for a standalone Linux build also ship the Qt .so libraries"
        echo "      alongside the binary (linuxdeployqt/AppImage), see README."
    fi
    TARGET="$EXE"
fi

# --- Optional launch smoke test (macOS bundle) ------------------------------
if [ "$LAUNCH_TEST" -eq 1 ] && [ "$PLATFORM" = macos ]; then
    echo "== Launch smoke test (5s)"
    LOG="$(mktemp)"
    "$APP/Contents/MacOS/PsiphonOverXray" >"$LOG" 2>&1 &
    pid=$!
    sleep 5
    if kill -0 "$pid" 2>/dev/null; then
        echo "App stayed up for 5s. Log output:"
        kill "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    else
        echo "App exited early! Log output:" >&2
        cat "$LOG" >&2
        rm -f "$LOG"
        exit 1
    fi
    cat "$LOG"
    rm -f "$LOG"
fi

echo "== Done: $TARGET"
