#!/usr/bin/env bash
# Build + deploy PsiphonOverXray (macOS primary; Linux and Windows supported).
#
# The build tree ($BUILD_DIR, default ./build) and the distributable
# artifacts ($DIST_DIR, default ./dist) are separate: build/ holds the
# compiled bundle/executable, dist/ receives the finished DMG (macOS),
# Inno Setup installer (Windows) and/or Linux packages.
#
# Before configuring, helper binaries are ensured in resources/:
# xray, sing-box and tun2proxy are fetched from their official releases
# when missing; psiphon-tunnel-core (no prebuilt download exists) is
# built from the official Psiphon source with Go when missing.
#
# Usage:
#   scripts/build-deploy.sh [--configure] [--skip-tests] [--skip-deploy]
#                           [--allow-missing-helpers] [--launch-test]
#                           [--no-dmg] [--no-setup | --setup]
#                           [--deb] [--rpm] [--appimage] [--packages]
#
# Platform deliverables:
#   macOS    DMG (app + Applications shortcut, custom background from
#            packaging/macos/) in dist/ unless --no-dmg.
#   Windows  Inno Setup installer from packaging/windows/ (requires ISCC;
#            attempted by default when found, --setup makes it mandatory,
#            --no-setup skips it).
#   Linux    packages only when requested: --deb, --rpm, --appimage,
#            or --packages for all three.
#
# Environment overrides:
#   QT_PREFIX   Qt installation prefix (default: derived from qmake on PATH;
#               this machine's SDK path is only a fallback)
#   BUILD_DIR   build directory (default: ./build)
#   DIST_DIR    distributable artifacts directory (default: ./dist)
#   BUILD_TYPE  CMake build type (default: Release)
#   JOBS        parallel jobs (default: sysctl/nproc, fallback 4)
#   XRAY_VERSION / SINGBOX_VERSION / TUN2PROXY_VERSION
#               releases to fetch when the binaries are missing (defaults:
#               v26.12.22 / 1.14.10 / 0.8.10)
#   PSIPHON_BRANCH  branch of Psiphon-Labs/psiphon-tunnel-core to build
#               when the core binary is missing (default: master)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
DIST_DIR="${DIST_DIR:-$ROOT/dist}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
cd "$ROOT"

CONFIGURE=0
SKIP_TESTS=0
SKIP_DEPLOY=0
ALLOW_MISSING_HELPERS=0
LAUNCH_TEST=0
NO_DMG=0
NO_SETUP=0
REQUIRE_SETUP=0
MAKE_DEB=0
MAKE_RPM=0
MAKE_APPIMAGE=0
for arg in "$@"; do
    case "$arg" in
        --configure) CONFIGURE=1 ;;
        --skip-tests) SKIP_TESTS=1 ;;
        --skip-deploy) SKIP_DEPLOY=1 ;;
        --allow-missing-helpers) ALLOW_MISSING_HELPERS=1 ;;
        --launch-test) LAUNCH_TEST=1 ;;
        --no-dmg) NO_DMG=1 ;;
        --no-setup) NO_SETUP=1 ;;
        --setup) REQUIRE_SETUP=1 ;;
        --deb) MAKE_DEB=1 ;;
        --rpm) MAKE_RPM=1 ;;
        --appimage) MAKE_APPIMAGE=1 ;;
        --packages) MAKE_DEB=1; MAKE_RPM=1; MAKE_APPIMAGE=1 ;;
        -h|--help)
            sed -n '2,45p' "$0"
            exit 0
            ;;
        *)
            echo "Unknown option: $arg (try --help)" >&2
            exit 2
            ;;
    esac
done

OS="$(uname -s)"
ARCH_RAW="$(uname -m)"
case "$OS" in
    Darwin) PLATFORM=macos ;;
    Linux) PLATFORM=linux ;;
    MINGW*|MSYS*|CYGWIN*) PLATFORM=windows ;;
    *)
        echo "build-deploy.sh supports macOS, Linux and Windows (Git Bash/MSYS2) hosts (got $OS)." >&2
        exit 1
        ;;
esac
case "$ARCH_RAW" in
    arm64|aarch64|ARM64) ARCH=arm64 ;;
    x86_64|amd64|AMD64) ARCH=x86_64 ;;
    *) ARCH="$ARCH_RAW" ;;
esac
EXE_EXT=""
[ "$PLATFORM" = windows ] && EXE_EXT=".exe"
PYBIN="$(command -v python3 || command -v python || true)"
if [ -z "$PYBIN" ]; then
    echo "python3 (or python) is required to unpack fetched helper binaries." >&2
    exit 1
fi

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
            if [ -x "$cand/bin/qmake" ] || [ -x "$cand/bin/qmake.exe" ]; then
                QT_PREFIX="$cand"
                break
            fi
        done
    fi
fi
if [ -z "${QT_PREFIX:-}" ] || { [ ! -x "$QT_PREFIX/bin/qmake" ] && [ ! -x "$QT_PREFIX/bin/qmake.exe" ]; }; then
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
echo "== PsiphonOverXray ${VERSION:-?} | platform=$PLATFORM/$ARCH | Qt=$QT_PREFIX | jobs=$JOBS"

# --- Helper binaries (not in git): fetch or build when missing -------------
# xray, sing-box and tun2proxy come from their official releases;
# psiphon-tunnel-core has no prebuilt download and is built from the
# official Psiphon source with Go. All of this runs BEFORE configure so
# CMake's POST_BUILD copy rules also pick the files up.
HELPERS=(xray$EXE_EXT sing-box$EXE_EXT psiphon-tunnel-core$EXE_EXT)
OPTIONAL_HELPERS=(tun2proxy$EXE_EXT)

fetch_archive() { # <url> <dest-substring-name> <dest-path>
    local url="$1" member="$2" dest="$3" tmp bin
    tmp="$(mktemp -d)"
    local archive="$tmp/archive"
    case "$url" in
        *.zip)
            curl -fsSL --http1.1 --retry 5 --retry-all-errors -o "$archive.zip" "$url" \
                && "$PYBIN" -c 'import sys,zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' "$archive.zip" "$tmp" || true
            ;;
        *.tar.gz|*.tgz)
            curl -fsSL --http1.1 --retry 5 --retry-all-errors -o "$archive.tar.gz" "$url" \
                && tar -xzf "$archive.tar.gz" -C "$tmp" || true
            ;;
    esac
    bin="$(find "$tmp" -name "$member" -type f | head -1)"
    if [ -n "$bin" ] && cp "$bin" "$dest"; then
        [ "$PLATFORM" = windows ] || chmod +x "$dest"
        rm -rf "$tmp"
        return 0
    fi
    rm -rf "$tmp"
    return 1
}

fetch_xray() {
    [ -f "resources/xray$EXE_EXT" ] && return 0
    local ver="${XRAY_VERSION:-v26.12.22}" asset=""
    case "$PLATFORM/$ARCH" in
        macos/arm64) asset="Xray-macos-arm64-v8a.zip" ;;
        macos/x86_64) asset="Xray-macos-64.zip" ;;
        linux/arm64) asset="Xray-linux-arm64-v8a.zip" ;;
        linux/x86_64) asset="Xray-linux-64.zip" ;;
        windows/arm64) asset="Xray-windows-arm64-v8a.zip" ;;
        windows/x86_64) asset="Xray-windows-64.zip" ;;
        *) echo "WARNING: unsupported platform/arch for xray fetch: $PLATFORM/$ARCH" >&2; return 1 ;;
    esac
    local url="https://github.com/XTLS/Xray-core/releases/download/${ver}/${asset}"
    echo "== Fetching xray ${ver} (${asset}) -> resources/xray$EXE_EXT"
    fetch_archive "$url" "xray$EXE_EXT" "resources/xray$EXE_EXT" \
        || { echo "WARNING: failed to fetch xray from $url" >&2; return 1; }
}

fetch_singbox() {
    [ -f "resources/sing-box$EXE_EXT" ] && return 0
    local ver="${SINGBOX_VERSION:-1.14.10}" asset=""
    case "$PLATFORM/$ARCH" in
        macos/arm64) asset="sing-box-${ver}-darwin-arm64.tar.gz" ;;
        macos/x86_64) asset="sing-box-${ver}-darwin-amd64.tar.gz" ;;
        linux/arm64) asset="sing-box-${ver}-linux-arm64.tar.gz" ;;
        linux/x86_64) asset="sing-box-${ver}-linux-amd64.tar.gz" ;;
        windows/arm64) asset="sing-box-${ver}-windows-arm64.zip" ;;
        windows/x86_64) asset="sing-box-${ver}-windows-amd64.zip" ;;
        *) echo "WARNING: unsupported platform/arch for sing-box fetch: $PLATFORM/$ARCH" >&2; return 1 ;;
    esac
    local url="https://github.com/SagerNet/sing-box/releases/download/v${ver}/${asset}"
    echo "== Fetching sing-box ${ver} (${asset}) -> resources/sing-box$EXE_EXT"
    fetch_archive "$url" "sing-box$EXE_EXT" "resources/sing-box$EXE_EXT" \
        || { echo "WARNING: failed to fetch sing-box from $url" >&2; return 1; }
}

ensure_tun2proxy() {
    [ -f "resources/tun2proxy$EXE_EXT" ] && return 0
    if [ "$PLATFORM" = windows ]; then
        echo "== tun2proxy is unsupported on Windows; skipping fetch."
        return 0
    fi
    local ver="${TUN2PROXY_VERSION:-0.8.10}" asset=""
    case "$PLATFORM/$ARCH" in
        macos/arm64) asset="tun2proxy-aarch64-apple-darwin.zip" ;;
        macos/x86_64) asset="tun2proxy-x86_64-apple-darwin.zip" ;;
        linux/arm64) asset="tun2proxy-aarch64-unknown-linux-musl.zip" ;;
        linux/x86_64) asset="tun2proxy-x86_64-unknown-linux-musl.zip" ;;
        *) echo "WARNING: unsupported arch for tun2proxy fetch: $PLATFORM/$ARCH" >&2; return 1 ;;
    esac
    local url="https://github.com/tun2proxy/tun2proxy/releases/download/v${ver}/${asset}"
    echo "== Fetching tun2proxy ${ver} (${asset}) -> resources/tun2proxy"
    # The release zip wraps the binary as tun2proxy-bin.
    if fetch_archive "$url" "tun2proxy-bin" "resources/tun2proxy"; then
        return 0
    fi
    echo "WARNING: failed to fetch tun2proxy from $url" >&2
    return 1
}

# psiphon-tunnel-core: build from the official source with Go when missing.
# Source tarball is cached under $BUILD_DIR/psiphon-core-src between runs.
build_psiphon_core() {
    local dst="resources/psiphon-tunnel-core$EXE_EXT"
    [ -f "$dst" ] && return 0
    if ! command -v go >/dev/null 2>&1; then
        echo "WARNING: Go toolchain not found; cannot build psiphon-tunnel-core from source." >&2
        echo "Install Go (https://go.dev/dl/) or place the binary at $dst manually." >&2
        return 1
    fi
    local branch="${PSIPHON_BRANCH:-master}"
    local cache="$BUILD_DIR/psiphon-core-src"
    local srcdir=""
    if [ -d "$cache/psiphon-tunnel-core-$branch/ConsoleClient" ]; then
        srcdir="$cache/psiphon-tunnel-core-$branch"
    else
        mkdir -p "$cache"
        echo "== Downloading psiphon-tunnel-core source (${branch})"
        if curl -fsSL --http1.1 --retry 5 --retry-all-errors \
                -o "$cache/src.tar.gz" \
                "https://github.com/Psiphon-Labs/psiphon-tunnel-core/archive/refs/heads/${branch}.tar.gz" \
            && tar -xzf "$cache/src.tar.gz" -C "$cache"; then
            srcdir="$cache/psiphon-tunnel-core-$branch"
        elif command -v git >/dev/null 2>&1; then
            echo "== Tarball download failed; falling back to git clone"
            git clone --depth 1 --branch "$branch" \
                https://github.com/Psiphon-Labs/psiphon-tunnel-core "$cache/psiphon-tunnel-core-$branch" \
                && srcdir="$cache/psiphon-tunnel-core-$branch" || true
        fi
    fi
    if [ -z "$srcdir" ] || [ ! -d "$srcdir/ConsoleClient" ]; then
        echo "WARNING: could not obtain psiphon-tunnel-core source." >&2
        return 1
    fi
    echo "== Building psiphon-tunnel-core from source -> $dst"
    if (cd "$srcdir" && CGO_ENABLED=0 go build -trimpath -o "$ROOT/$dst" ./ConsoleClient); then
        [ "$PLATFORM" = windows ] || chmod +x "$ROOT/$dst"
        return 0
    fi
    echo "WARNING: psiphon-tunnel-core build failed." >&2
    return 1
}

fetch_xray || true
fetch_singbox || true
build_psiphon_core || true

MISSING_HELPERS=()
for h in "${HELPERS[@]}"; do
    [ -f "resources/$h" ] || MISSING_HELPERS+=("$h")
done
if [ "${#MISSING_HELPERS[@]}" -gt 0 ]; then
    echo "WARNING: missing helper binaries in resources/: ${MISSING_HELPERS[*]}" >&2
    echo "xray/sing-box are fetched automatically above when downloadable;" >&2
    echo "psiphon-tunnel-core is built from source above when Go is available." >&2
    if [ "$ALLOW_MISSING_HELPERS" -ne 1 ]; then
        echo "Aborting deploy check; rerun with --allow-missing-helpers to build anyway." >&2
        exit 1
    fi
fi
# tun2proxy must ship in the bundle on macOS/Linux (the tun2proxy TUN engine
# needs it at runtime); on Windows it is unsupported and skipped.
if ! ensure_tun2proxy; then
    if [ "$ALLOW_MISSING_HELPERS" -ne 1 ]; then
        echo "Aborting: tun2proxy is required in the bundle; place it at resources/tun2proxy manually or rerun with --allow-missing-helpers." >&2
        exit 1
    fi
    echo "WARNING: continuing without tun2proxy (--allow-missing-helpers)." >&2
fi

# --- Packaging helpers ------------------------------------------------------

make_dmg() { # macOS: DMG with app + Applications shortcut + background art
    local dmg="$DIST_DIR/PsiphonOverXray-${VERSION}-macos-${ARCH}.dmg"
    local stage tmpdmg
    stage="$(mktemp -d)"
    tmpdmg="$BUILD_DIR/PsiphonOverXray-tmp.dmg"
    echo "== Creating DMG staging tree"
    mkdir -p "$stage/.background"
    cp packaging/macos/dmg-background.png packaging/macos/dmg-background@2x.png "$stage/.background/"
    cp -R "$APP" "$stage/"
    ln -s /Applications "$stage/Applications"
    rm -f "$tmpdmg"
    hdiutil create -volname PsiphonOverXray -srcfolder "$stage" -fs HFS+ -format UDRW -ov "$tmpdmg" >/dev/null
    # Attach WITHOUT -mountpoint: with one, Finder names the disk after the
    # mountpoint folder and the layout script below cannot find it by
    # volume name. Default mount is /Volumes/PsiphonOverXray.
    local volpath="/Volumes/PsiphonOverXray"
    hdiutil attach "$tmpdmg" -nobrowse >/dev/null
    # Position icons + background (best-effort: Finder automation may need
    # permission; without it the DMG still contains app + shortcut + art).
    if ! osascript <<'EOF'
tell application "Finder"
    tell disk "PsiphonOverXray"
        open
        set current view of container window to icon view
        set toolbar visible of container window to false
        set statusbar visible of container window to false
        set bounds of container window to {0, 0, 760, 560}
        set icon size of the icon view options of the container window to 128
        set arrangement of the icon view options of the container window to not arranged
        set background picture of the icon view options of the container window to file ".background:dmg-background.png"
        set position of item "PsiphonOverXray.app" of container window to {190, 215}
        set position of item "Applications" of container window to {570, 215}
        close container window
    end tell
end tell
EOF
    then
        echo "WARNING: Finder DMG layout automation failed; shipping plain DMG layout." >&2
    fi
    sleep 2
    hdiutil detach "$volpath" >/dev/null
    echo "== Converting DMG -> $dmg"
    mkdir -p "$DIST_DIR"
    hdiutil convert "$tmpdmg" -format UDZO -imagekey zlib-level=9 -ov -o "$dmg" >/dev/null
    codesign --force -s - "$dmg" 2>/dev/null || true
    rm -rf "$tmpdmg" "$stage"
    echo "== DMG ready: $dmg"
}

find_iscc() {
    if command -v iscc >/dev/null 2>&1; then
        command -v iscc
        return 0
    fi
    local cand
    for cand in "/c/Program Files (x86)/Inno Setup 6/ISCC.exe" \
                "/c/Program Files/Inno Setup 6/ISCC.exe" \
                "/c/ProgramData/chocolatey/bin/iscc.exe"; do
        if [ -f "$cand" ]; then
            echo "$cand"
            return 0
        fi
    done
    return 1
}

make_windows_setup() { # Windows: Inno Setup installer into dist/
    local iscc
    iscc="$(find_iscc || true)"
    if [ -z "$iscc" ]; then
        if [ "$REQUIRE_SETUP" -eq 1 ]; then
            echo "ERROR: --setup requested but Inno Setup (ISCC.exe) not found." >&2
            echo "Install Inno Setup 6 (https://jrsoftware.org/isinfo.php) or add ISCC.exe to PATH." >&2
            return 1
        fi
        echo "WARNING: ISCC (Inno Setup) not found; skipping Windows installer (use --setup to require it)." >&2
        return 0
    fi
    mkdir -p "$DIST_DIR"
    echo "== Building Inno Setup installer (ISCC: $iscc)"
    "$iscc" "/DAppVersion=$VERSION" "/DSrcDir=$WIN_OUT_DIR" "/DOutDir=$DIST_DIR" "/DSetupArch=$ARCH" \
        "$ROOT/packaging/windows/PsiphonOverXray.iss"
    echo "== Setup ready: $DIST_DIR/PsiphonOverXray-${VERSION}-setup-${ARCH}.exe"
}

# Shared Linux staging tree (usr/ layout) for deb/rpm/AppImage.
stage_linux_tree() { # <root>
    local root="$1"
    local libdir="$root/usr/lib/psiphonoverxray"
    rm -rf "$root"
    mkdir -p "$libdir/lib" "$root/usr/bin" \
        "$root/usr/share/applications" \
        "$root/usr/share/icons/hicolor/128x128/apps" \
        "$root/usr/share/icons/hicolor/256x256/apps" \
        "$root/usr/share/icons/hicolor/512x512/apps"
    install -m 0755 "$EXE" "$libdir/PsiphonOverXray"
    local h
    for h in "${HELPERS[@]}" "${OPTIONAL_HELPERS[@]}"; do
        [ -f "$BUILD_DIR/$h" ] && install -m 0755 "$BUILD_DIR/$h" "$libdir/$h"
    done
    # Qt runtime libraries (transitive deps of the executable).
    ldd "$EXE" | awk '/=> \//{print $3} /^[ \t]*\//{print $1}' | sort -u | while read -r lib; do
        [ -f "$lib" ] && cp -L "$lib" "$libdir/lib/" || true
    done
    # Qt plugins + QML modules from the Qt prefix.
    if [ -d "$QT_PREFIX/plugins" ]; then
        mkdir -p "$libdir/plugins"
        cp -R "$QT_PREFIX/plugins/platforms" "$libdir/plugins/" 2>/dev/null || true
        cp -R "$QT_PREFIX/plugins/imageformats" "$libdir/plugins/" 2>/dev/null || true
        cp -R "$QT_PREFIX/plugins/tls" "$libdir/plugins/" 2>/dev/null || true
        cp -R "$QT_PREFIX/plugins/xcbglintegrations" "$libdir/plugins/" 2>/dev/null || true
    fi
    [ -d "$QT_PREFIX/qml" ] && cp -R "$QT_PREFIX/qml" "$libdir/qml"
    # Desktop entry + icons.
    install -m 0644 packaging/linux/psiphonoverxray.desktop "$root/usr/share/applications/"
    local sz
    for sz in 128x128 256x256 512x512; do
        install -m 0644 "icons/hicolor/$sz/apps/psiphonoverxray.png" \
            "$root/usr/share/icons/hicolor/$sz/apps/psiphonoverxray.png"
    done
    # Launcher wrapper: bundled Qt runtime + modules, no system Qt needed.
    cat > "$root/usr/bin/psiphonoverxray" <<'WRAP'
#!/bin/sh
PLEXEC_DIR=/usr/lib/psiphonoverxray
export LD_LIBRARY_PATH="$PLEXEC_DIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$PLEXEC_DIR/plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
export QML2_IMPORT_PATH="$PLEXEC_DIR/qml${QML2_IMPORT_PATH:+:$QML2_IMPORT_PATH}"
exec "$PLEXEC_DIR/PsiphonOverXray" "$@"
WRAP
    chmod 0755 "$root/usr/bin/psiphonoverxray"
}

make_deb() {
    command -v dpkg-deb >/dev/null 2>&1 || { echo "ERROR: dpkg-deb not found (install dpkg-dev)." >&2; return 1; }
    local root="$BUILD_DIR/linux-pkg/root" deb_arch
    case "$ARCH" in
        x86_64) deb_arch=amd64 ;;
        arm64) deb_arch=arm64 ;;
        *) echo "ERROR: unsupported deb arch $ARCH" >&2; return 1 ;;
    esac
    echo "== Staging Linux tree for deb"
    stage_linux_tree "$root"
    mkdir -p "$root/DEBIAN"
    cat > "$root/DEBIAN/control" <<EOF
Package: psiphonoverxray
Version: $VERSION
Section: net
Priority: optional
Architecture: $deb_arch
Maintainer: PsiphonOverXray developers
Depends: libgl1, libegl1, libxkbcommon0, libdbus-1-3, libfontconfig1
Description: Route traffic through Xray or sing-box, optionally via Psiphon
 Desktop app that routes system traffic through Xray or sing-box,
 optionally chained through a Psiphon tunnel for the chosen exit region.
EOF
    mkdir -p "$DIST_DIR"
    local out="$DIST_DIR/psiphonoverxray_${VERSION}_${deb_arch}.deb"
    dpkg-deb --root-owner-group --build "$root" "$out"
    echo "== deb ready: $out"
}

make_rpm() {
    command -v rpmbuild >/dev/null 2>&1 || { echo "ERROR: rpmbuild not found (install rpm-build)." >&2; return 1; }
    local root="$BUILD_DIR/linux-pkg/root"
    echo "== Staging Linux tree for rpm"
    stage_linux_tree "$root"
    local topdir="$BUILD_DIR/rpmbuild"
    mkdir -p "$topdir"/{BUILD,RPMS,SOURCES,SPECS,SRPMS}
    POX_STAGE="$root" POX_VERSION="$VERSION" rpmbuild -bb \
        --define "_topdir $topdir" \
        "$ROOT/packaging/linux/psiphonoverxray.spec"
    mkdir -p "$DIST_DIR"
    find "$topdir/RPMS" -name 'psiphonoverxray-*.rpm' -exec cp -f {} "$DIST_DIR/" \;
    echo "== rpm ready in $DIST_DIR"
}

make_appimage() {
    if [ "$PLATFORM" != linux ]; then
        echo "ERROR: AppImage generation needs a Linux host." >&2
        return 1
    fi
    local tool_arch
    case "$ARCH" in
        x86_64) tool_arch=x86_64 ;;
        arm64) tool_arch=aarch64 ;;
        *) echo "ERROR: AppImage generation unsupported on arch $ARCH." >&2; return 1 ;;
    esac
    local tools="$BUILD_DIR/tools" appdir="$BUILD_DIR/AppDir" linuxdeployqt="$BUILD_DIR/tools/linuxdeployqt-$tool_arch.AppImage"
    mkdir -p "$tools"
    if [ ! -x "$linuxdeployqt" ]; then
        echo "== Fetching linuxdeployqt ($tool_arch)"
        curl -fsSL --http1.1 --retry 5 --retry-all-errors -o "$linuxdeployqt" \
            "https://github.com/linuxdeploy/linuxdeployqt/releases/download/continuous/linuxdeployqt-$tool_arch.AppImage" \
            && chmod +x "$linuxdeployqt" || { echo "ERROR: linuxdeployqt download failed." >&2; return 1; }
    fi
    echo "== Staging AppDir for AppImage"
    rm -rf "$appdir"
    mkdir -p "$appdir/usr/bin" "$appdir/usr/share/applications" \
        "$appdir/usr/share/icons/hicolor/512x512/apps"
    install -m 0755 "$EXE" "$appdir/usr/bin/PsiphonOverXray"
    local h
    for h in "${HELPERS[@]}" "${OPTIONAL_HELPERS[@]}"; do
        [ -f "$BUILD_DIR/$h" ] && install -m 0755 "$BUILD_DIR/$h" "$appdir/usr/bin/$h"
    done
    install -m 0644 packaging/linux/psiphonoverxray.desktop "$appdir/usr/share/applications/"
    install -m 0644 icons/hicolor/512x512/apps/psiphonoverxray.png \
        "$appdir/usr/share/icons/hicolor/512x512/apps/psiphonoverxray.png"
    local extra=() gen_args=("$appdir/usr/bin/PsiphonOverXray" "-qmldir=$ROOT/qml" "-appimage")
    for h in "${HELPERS[@]}" "${OPTIONAL_HELPERS[@]}"; do
        [ -f "$appdir/usr/bin/$h" ] && gen_args+=("-executable=$appdir/usr/bin/$h")
    done
    mkdir -p "$DIST_DIR"
    (cd "$DIST_DIR" && "$linuxdeployqt" --appimage-extract-and-run "${gen_args[@]}")
    local produced
    produced="$(find "$DIST_DIR" -maxdepth 1 -name 'PsiphonOverXray*.AppImage' | head -1)"
    if [ -n "$produced" ]; then
        local named="$DIST_DIR/PsiphonOverXray-${VERSION}-$ARCH.AppImage"
        [ "$produced" != "$named" ] && mv -f "$produced" "$named"
        echo "== AppImage ready: $named"
    else
        echo "ERROR: linuxdeployqt did not produce an AppImage in $DIST_DIR." >&2
        return 1
    fi
}

# --- Configure --------------------------------------------------------------
if [ "$CONFIGURE" -eq 1 ] || [ ! -f "$BUILD_DIR/CMakeCache.txt" ]; then
    echo "== Configuring (CMAKE_PREFIX_PATH=$QT_PREFIX, $BUILD_TYPE)"
    cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE="$BUILD_TYPE" -DCMAKE_PREFIX_PATH="$QT_PREFIX"
fi

# --- Build ------------------------------------------------------------------
echo "== Building"
if [ "$PLATFORM" = windows ]; then
    cmake --build "$BUILD_DIR" --config "$BUILD_TYPE" -j "$JOBS"
else
    cmake --build "$BUILD_DIR" -j "$JOBS"
fi

# --- Tests ------------------------------------------------------------------
if [ "$SKIP_TESTS" -ne 1 ]; then
    echo "== Running tests"
    if [ "$PLATFORM" = windows ]; then
        ctest --test-dir "$BUILD_DIR" -C "$BUILD_TYPE" --output-on-failure
    else
        ctest --test-dir "$BUILD_DIR" --output-on-failure
    fi
fi

# --- Deploy -----------------------------------------------------------------
APP="$BUILD_DIR/PsiphonOverXray.app"
EXE="$BUILD_DIR/PsiphonOverXray"
WIN_OUT_DIR="$BUILD_DIR/$BUILD_TYPE"
[ "$PLATFORM" = windows ] && EXE="$WIN_OUT_DIR/PsiphonOverXray.exe"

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
elif [ "$PLATFORM" = windows ]; then
    [ -x "$EXE" ] || { echo "Executable not found: $EXE" >&2; exit 1; }
    if [ "$SKIP_DEPLOY" -ne 1 ]; then
        if command -v windeployqt >/dev/null 2>&1; then
            echo "== Deploying Qt runtime next to the executable (windeployqt -qmldir=qml)"
            windeployqt "$EXE" --qmldir=qml
        else
            echo "WARNING: windeployqt not found on PATH; Qt runtime deployment skipped." >&2
        fi
        echo "== Copying helper binaries next to the executable"
        for h in "${HELPERS[@]}" "${OPTIONAL_HELPERS[@]}"; do
            if [ -f "resources/$h" ]; then
                cp -f "resources/$h" "$WIN_OUT_DIR/$h"
            fi
        done
        for dll in wintun.dll libcronet.dll; do
            [ -f "resources/$dll" ] && cp -f "resources/$dll" "$WIN_OUT_DIR/$dll"
        done
    fi
    TARGET="$EXE"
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

# --- Packaging (distributables into $DIST_DIR) ------------------------------
if [ "$SKIP_DEPLOY" -ne 1 ]; then
    if [ "$PLATFORM" = macos ] && [ "$NO_DMG" -ne 1 ]; then
        make_dmg
    fi
    if [ "$PLATFORM" = windows ] && [ "$NO_SETUP" -ne 1 ]; then
        make_windows_setup
    fi
    if [ "$PLATFORM" = linux ]; then
        if [ "$MAKE_DEB" -eq 1 ] || [ "$MAKE_RPM" -eq 1 ] || [ "$MAKE_APPIMAGE" -eq 1 ]; then
            [ "$MAKE_DEB" -eq 1 ] && make_deb
            [ "$MAKE_RPM" -eq 1 ] && make_rpm
            [ "$MAKE_APPIMAGE" -eq 1 ] && make_appimage
        else
            echo "NOTE: no Linux package selected (use --deb, --rpm, --appimage or --packages)."
        fi
    fi
fi

echo "== Done: $TARGET"
echo "== Distributables in $DIST_DIR:"
ls -lh "$DIST_DIR" 2>/dev/null | grep -v '^total' || echo "  (none)"
