<h1 align="center">PsiphonOverXray</h1>

<p align="center">
  Route your traffic through Xray or sing-box — optionally chained through a Psiphon tunnel.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-macOS%20%7C%20Windows%20%7C%20Linux-blue" alt="Platform">
  <img src="https://img.shields.io/badge/Qt-6.12-41CD52?logo=qt&logoColor=white" alt="Qt 6">
  <img src="https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white" alt="C++17">
  <img src="https://img.shields.io/badge/UI-QML%20%2F%20Qt%20Quick-orange" alt="QML UI">
  <img src="https://img.shields.io/badge/license-Apache--2.0-blue" alt="License">
</p>

---

PsiphonOverXray is a cross-platform desktop app (macOS, Windows and Linux, built
with Qt 6) that applies a system-wide proxy backed by
[Xray](https://github.com/XTLS/Xray-core) or [sing-box](https://github.com/SagerNet/sing-box).
Pick any config from a subscription (or add a single link/JSON), hit **Connect**, and
optionally pick a **Psiphon region** — your traffic then flows through Psiphon with the
selected Xray/sing-box outbound as its upstream, so the exit country can be the Psiphon's
region while the transport stays your own server.

```
┌──────────────┐   system proxy    ┌─────────────┐  UpstreamProxyURL  ┌──────────────────────┐
│  your apps   │ ────────────────▶ │  Psiphon    │ ─────────────────▶ │ Xray / sing-box      │
│              │   SOCKS 1081      │  (region)   │    SOCKS 18080     │ (your outbound)      │ ──▶ 🌍 internet
└──────────────┘                   └─────────────┘                    └──────────────────────┘
        │                                    ▲ optional — with Psiphon off, the system proxy
        └────────────────────────────────────┘ uses the engine port (18080) directly
```

## ✨ Features

- **One-click connect** — a single Connect/Disconnect button starts the engine and
  applies the system proxy (macOS `networksetup`, Windows registry + WinINet,
  Linux GNOME `gsettings`).
- **Subscriptions & single configs** — import a subscription URL (Base64 payloads
  decoded automatically) or paste a single URI / full Xray/sing-box JSON. Subscriptions
  appear as groups; single configs stand alone. Right-click to ping, update or delete.
- **Xray + sing-box engines** — VLESS, VMess, Trojan, Shadowsocks, HTTP, SOCKS via Xray;
  Hysteria2, TUIC, AnyTLS via sing-box.
- **Psiphon chaining** — 25 egress regions (US, DE, CA, FR, GB, IT, NL, FI, …). Switching
  region while connected restarts the tunnel live; reconnecting restores the previously
  selected region automatically.
- **Live session stats** — connection duration and download/upload totals and rates for
  the traffic that actually passed through the engine/tunnel.
- **Real-delay ping** — configs are tested with a real request through a temporary engine
  (real-delay measurement), regions through a real Psiphon tunnel request; results show
  in a dedicated Ping column with color coding and red/bold timeouts. The active region is
  pinged automatically when its tunnel connects.
- **Modern QML interface** — Qt Quick UI with automatic light/dark theme following the OS.
- **Bilingual** — English UI by default, full Persian (RTL) translation via standard Qt
  Linguist (`.ts`/`.qm`), switchable in Settings.
- **Tray resident** — closing the window hides to the tray (menu bar on macOS, system
  tray elsewhere); quitting cleanly stops all processes and removes the system proxy.
  Clicking the Dock/tray icon while connected shows the live connection state.

## 📦 Requirements

- macOS, Windows or Linux with Qt 6.12+ and CMake 3.16+ to build from source.
- Linux packages (deb/rpm/portable zip) require glibc 2.35 or newer on x86_64 and 2.39 or newer on ARM64 (Ubuntu 22.04+/Debian 12+ on x86_64, Ubuntu 24.04+ on ARM64); older distributions need a source build with their distro Qt.
- The helper binaries in `resources/`, matching your host OS and architecture:
  - `xray` — official [Xray-core](https://github.com/XTLS/Xray-core) release for your platform
  - `sing-box` — official [sing-box](https://github.com/SagerNet/sing-box) release for your platform
  - `psiphon-tunnel-core` — built from the [official Psiphon tunnel-core](https://github.com/Psiphon-Inc/psiphon-tunnel-core) source with Go for your platform (keep the binary name `psiphon-tunnel-core`)

> The helper binaries are not committed to git (see `.gitignore`); place the builds for
> your OS/architecture in `resources/` before building — the build copies them next to
> the executable (into the app bundle on macOS) automatically.

## 🔨 Build

```bash
# Point these at your Qt / CMake installation (example: macOS paths)
export PATH="/path/to/Qt/6.12.1/macos/bin:/path/to/CMake.app/Contents/bin:$PATH"
QT=/path/to/Qt/6.12.1/macos

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT"
cmake --build build -j 6
```

Then deploy Qt runtime libraries for your platform:

```bash
# macOS — embed Qt frameworks + QML modules into a standalone bundle
# (-qmldir=qml is required so macdeployqt copies the QML modules)
$QT/bin/macdeployqt build/PsiphonOverXray.app -qmldir=qml
cp -f resources/xray resources/sing-box resources/psiphon-tunnel-core \
      build/PsiphonOverXray.app/Contents/Resources/
chmod +x build/PsiphonOverXray.app/Contents/Resources/{xray,sing-box,psiphon-tunnel-core}
codesign --force --deep -s - build/PsiphonOverXray.app

# Windows — helpers in resources\ (*.exe + wintun.dll/libcronet.dll) are copied
# next to the executable by the build automatically; deploy the Qt runtime with:
windeployqt build\Release\PsiphonOverXray.exe --qmldir=qml --compiler-runtime

# Linux — ship the Qt .so libraries alongside the binary with the helpers
# in the same directory, or install the .deb/.rpm packages.
```

## 🚀 Usage

1. Click **Add** and import a **Subscription** URL, or add a **Single config**
   (URI link or Xray/sing-box JSON).
2. Select a config (marked with ✓) and press **Connect** — the engine starts and the
   system proxy is applied (on macOS you may be asked for admin approval; Windows and
   Linux need no elevation).
3. Optionally turn on **Psiphon**, pick a region on its page; the proxy switches to the
   tunnel automatically. Right-click any config/region to ping it.
4. **Disconnect** (or quit from the tray) stops everything and removes the system proxy.

## 🗂 Project structure

```
qml/main.qml               Slim root window: theme, page hosting, error dialog
qml/pages/                 MainPage (configs + connect hero), PsiphonPage, LogPage
qml/components/            PButton, Card, StatusPill, ThemedDialog
src/main.cpp               Entry point; loads the QML UI
src/AppController.*        Single QML controller (orchestration + QML-facing API)
src/LibraryManager.*       Config library state and persistence
src/TunManager.*           TUN mode (all platforms), pre-core lifecycle, interface DNS
src/tun/                   Per-OS TUN backends (Mac/Linux/Windows) + SingBox/Tun2Proxy/Xray tunnel engines
src/LinkConverter.*        Share-link & JSON → outbound conversion
src/XrayConfigBuilder.*    Xray client config generation
src/SingBoxConfigBuilder.* sing-box client config generation
src/PsiphonConfigBuilder.* Psiphon config from the official template
src/SubscriptionManager.*  Subscription fetch & parsing
src/PingManager.*          Real-delay config ping (temporary engine probes)
src/ProcessManager.*       Engine/Psiphon/TUN process lifecycle
src/SystemProxy.*          macOS networksetup / Windows registry / Linux gsettings
src/RegionCatalog.*        Psiphon regions & fixed ports (SOCKS 1081 / engine 18080)
translations/              Persian .ts (Qt Linguist)
resources/                 Helper binaries (not in git)
```

State (library, selections, language, window geometry) is persisted with `QSettings`
in the platform-standard location (plist on macOS, registry on Windows,
`~/.config` on Linux).

## ⚠️ Limitations

- This is a **system proxy** integration, not a native VPN/Network Extension —
  traffic that ignores the system proxy will bypass the tunnel. A **TUN mode**
  (privileged sing-box pre-core owning a `utun100` interface) exists on macOS,
  Linux (launched via `pkexec`/`sudo`) and Windows (launched elevated via UAC;
  needs `wintun.dll` next to `sing-box`); it asks for administrator approval on
  every TUN start on Linux/Windows.
- One Psiphon tunnel runs at a time (fixed ports 1081/8081).
- Helper binaries must match your OS/architecture and are not shipped in git.

## 🙏 Credits

- [Xray-core](https://github.com/XTLS/Xray-core) — proxy engine
- [sing-box](https://github.com/SagerNet/sing-box) — proxy engine (Hysteria2/TUIC/AnyTLS)
- [Psiphon](https://github.com/Psiphon-Inc/psiphon-tunnel-core) — censorship circumvention tunnel
- Built with [Qt](https://www.qt.io/) 6 / QML

## 📄 License

PsiphonOverXray itself is licensed under the [Apache License 2.0](LICENSE).

The distributables bundle third-party binaries that keep their own licenses — see [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt): [Xray](https://github.com/XTLS/Xray-core) (MPL-2.0), [sing-box](https://github.com/SagerNet/sing-box) (GPL-3.0-or-later), [psiphon-tunnel-core](https://github.com/Psiphon-Labs/psiphon-tunnel-core) (GPL-3.0), [tun2proxy](https://github.com/tun2proxy/tun2proxy) (MIT) and the Qt runtime (LGPL-3.0, open-source build). The Windows installer presents the Apache-2.0 text for acceptance during setup and installs the third-party notices alongside the app.
