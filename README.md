<p align="center">
  <img src="PsiphonOverXray.svg" alt="PsiphonOverXray icon" width="128">
</p>

<h1 align="center">PsiphonOverXray</h1>

<p align="center">
  Route your Mac's traffic through Xray or sing-box — optionally chained through a Psiphon tunnel.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-macOS%20(arm64)-blue" alt="Platform">
  <img src="https://img.shields.io/badge/Qt-6.12-41CD52?logo=qt&logoColor=white" alt="Qt 6">
  <img src="https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white" alt="C++17">
  <img src="https://img.shields.io/badge/UI-QML%20%2F%20Qt%20Quick-orange" alt="QML UI">
  <img src="https://img.shields.io/badge/license-unspecified-lightgrey" alt="License">
</p>

---

PsiphonOverXray is a macOS desktop app that applies a system-wide proxy backed by
[Xray](https://github.com/XTLS/Xray-core) or [sing-box](https://github.com/SagerNet/sing-box).
Pick any config from a subscription (or add a single link/JSON), hit **Connect**, and
optionally pick a **Psiphon region** — your traffic then flows through Psiphon with the
selected Xray/sing-box outbound as its upstream, so the exit country can be the Psiphon's
region while the transport stays your own server.

```
┌──────────────┐   system proxy    ┌─────────────┐  UpstreamProxyURL  ┌──────────────────────┐
│  your apps   │ ────────────────▶ │  Psiphon    │ ─────────────────▶ │ Xray / sing-box      │
│  (macOS)     │   SOCKS 1081      │  (region)   │    SOCKS 18080     │ (your outbound)      │ ──▶ 🌍 internet
└──────────────┘                   └─────────────┘                    └──────────────────────┘
        │                                    ▲ optional — with Psiphon off, the system proxy
        └────────────────────────────────────┘ uses the engine port (18080) directly
```

## ✨ Features

- **One-click connect** — a single Connect/Disconnect button starts the engine and
  applies the macOS system proxy (no TUN driver needed).
- **Subscriptions & single configs** — import a subscription URL (Base64 payloads
  decoded automatically) or paste a single URI / full Xray/sing-box JSON. Subscriptions
  appear as groups; single configs stand alone. Right-click to ping, update or delete.
- **Xray + sing-box engines** — VLESS, VMess, Trojan, Shadowsocks, HTTP, SOCKS via Xray;
  Hysteria2, TUIC, AnyTLS via sing-box.
- **Psiphon chaining** — 25 egress regions (US, DE, CA, FR, GB, IT, NL, FI, …). Switching
  region while connected restarts the tunnel live.
- **Real-delay ping** — configs are tested with a real request through a temporary engine
  (like v2rayN's Real Delay), regions through a real Psiphon tunnel request; results show
  in a dedicated Ping column with color coding and red/bold timeouts. The active region is
  pinged automatically when its tunnel connects.
- **Modern QML interface** — Qt Quick UI with automatic light/dark theme following macOS.
- **Bilingual** — English UI by default, full Persian (RTL) translation via standard Qt
  Linguist (`.ts`/`.qm`), switchable from the header.
- **Tray resident** — closing the window hides to the menu bar; quitting cleanly stops all
  processes and removes the system proxy.

## 📦 Requirements

- macOS on Apple Silicon (the bundled helper binaries are `darwin/arm64`).
- To build from source: Qt 6.12+, CMake 3.16+, and the helper binaries in `resources/`:
  - `xray` — official [Xray-core](https://github.com/XTLS/Xray-core) darwin/arm64 release
  - `sing-box` — official [sing-box](https://github.com/SagerNet/sing-box) darwin/arm64 release
  - `psiphon-tunnel-core` — built from the [official Psiphon tunnel-core](https://github.com/Psiphon-Inc/psiphon-tunnel-core) source with Go (no official macOS arm64 binary is published)

> The helper binaries are not committed to git (see `.gitignore`); place them in
> `resources/` before building — the build copies them into the app bundle automatically.

## 🔨 Build

```bash
# Point these at your Qt / CMake installation
export PATH="/path/to/Qt/6.12.1/macos/bin:/path/to/CMake.app/Contents/bin:$PATH"
QT=/path/to/Qt/6.12.1/macos

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT"
cmake --build build -j 6

# Embed Qt frameworks + QML modules into a standalone bundle
$QT/bin/macdeployqt build/PsiphonOverXray.app -qmldir=qml
cp -f resources/xray resources/sing-box resources/psiphon-tunnel-core \
      build/PsiphonOverXray.app/Contents/Resources/
chmod +x build/PsiphonOverXray.app/Contents/Resources/{xray,sing-box,psiphon-tunnel-core}
codesign --force --deep -s - build/PsiphonOverXray.app
```

> ℹ️ `-qmldir=qml` is required so `macdeployqt` copies the QML modules
> (QtQuick, Controls, …) into the bundle.

## 🚀 Usage

1. Click **Add** and import a **Subscription** URL, or add a **Single config**
   (URI link or Xray/sing-box JSON).
2. Select a config (marked with ✓) and press **Connect** — the engine starts and the
   macOS system proxy is applied (you may be asked for admin approval).
3. Optionally turn on **Psiphon** and pick a region; the proxy switches to the tunnel
   automatically. Right-click any config/region to ping it.
4. **Disconnect** (or quit from the tray) stops everything and removes the system proxy.

## 🗂 Project structure

```
qml/main.qml               Modern QML interface (since 0.3.0)
src/mainwindow.*           Controller/logic (hidden widget window stays for compatibility)
src/LinkConverter.*        Share-link & JSON → outbound conversion
src/XrayConfigBuilder.*    Xray client config generation
src/SingBoxConfigBuilder.* sing-box client config generation
src/PsiphonConfigBuilder.* Psiphon config from the official template
src/SubscriptionManager.*  Subscription fetch & parsing
src/ProcessManager.*       Engine/Psiphon process lifecycle
src/SystemProxy.*          macOS networksetup (Windows/Linux impls included)
src/RegionCatalog.*        Psiphon regions & fixed ports (SOCKS 1081 / engine 18080)
translations/              Persian .ts (Qt Linguist)
resources/                 Helper binaries (not in git)
```

State (library, selections, language) is persisted with `QSettings` under
`~/Library/Preferences/local.PsiphonOverXray.plist`.

## ⚠️ Limitations

- This is a **system proxy** integration (macOS System Proxy via `networksetup`),
  not a TUN — traffic that ignores the system proxy will bypass the tunnel.
  A true TUN mode would require a privileged helper and is not implemented.
- Applying the macOS system proxy requires admin approval (a password prompt).
- One Psiphon tunnel runs at a time (fixed ports 1081/8081).
- Helper binaries target macOS arm64.

## 🙏 Credits

- [Xray-core](https://github.com/XTLS/Xray-core) — proxy engine
- [sing-box](https://github.com/SagerNet/sing-box) — proxy engine (Hysteria2/TUIC/AnyTLS)
- [Psiphon](https://github.com/Psiphon-Inc/psiphon-tunnel-core) — censorship circumvention tunnel
- Built with [Qt](https://www.qt.io/) 6 / QML

## 📄 License

No license file has been added yet; please check back or contact the author before reuse.
