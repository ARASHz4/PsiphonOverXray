# PsiphonOverXray — Agent Guide

Desktop macOS app (Qt 6 / C++17) that routes system traffic through an Xray or
sing-box outbound, optionally chained through a Psiphon tunnel for the chosen
exit region. Current version: **1.0.0** (branch `main`).

## Runtime flow

1. The user imports configs, either by subscription URL or as single configs
   (see "Config library" below).
2. The app fetches the subscription, Base64-decodes it when needed, and lists
   the share links (`vless://`, `vmess://`, `trojan://`, `ss://`, ...).
3. The selected config's link is converted into an Xray/sing-box outbound at
   connect time. The engine listens on local SOCKS `127.0.0.1:18080`.
4. **Connect** starts only the engine (Xray or sing-box) and applies the macOS
   system proxy. Selecting a Psiphon region then starts (or restarts) a
   `psiphon-tunnel-core` process whose `UpstreamProxyURL` points at the engine
   SOCKS, and the system proxy port switches to Psiphon's SOCKS `1081`.
   With Psiphon off, the system proxy stays on the engine port `18080` and the
   exit country is the selected config's server country.
5. On macOS the system proxy is set with `networksetup` (Wi-Fi service first,
   admin approval via `osascript`). No Native VPN / Network Extension is used,
   and no Apple Developer account is required. That flow is a *system proxy*;
   TUN mode (since 0.3.5, see the TUN section below) additionally runs a
   privileged sing-box pre-core helper for the `utun100` interface.

## Project structure

```
CMakeLists.txt
AGENTS.md                  this file
README.md                  GitHub-facing project description
resources.qrc              embeds qml/main.qml + app icon SVG
PsiphonOverXray.svg        icon source (.icns/.ico/PNG generated from it)
qml/
  main.qml                 slim root Window: theme props, page hosting, error dialog
  layout/
    AppShell.qml           persistent sidebar + StackLayout route table
                           (0 home / 1 Psiphon / 2 log / 3 settings / 4 about; screens
                           kept alive, go() switches currentRoute — after
                           ps5upload's AppShell/react-router/KeptScreens pattern)
    Sidebar.qml            brand header, nav rows, status pill, Settings
                           (collapses to an icon rail below ~640px)
    NavButton.qml          one sidebar route row (icon + label, pill select)
  pages/
    MainPage.qml           config list, Connect, TUN row, status (signals open other pages)
    PsiphonPage.qml        region list page (no Back button: the persistent
                           sidebar navigates Home from every route)
    LogPage.qml            log page (same, no Back button)
    SettingsPage.qml       settings page (route 3; category rail + detail
                           panes with selectable cards)
    AboutPage.qml          about page (route 4; app icon/name/version,
                           description, bundled-tool versions)
  components/
    PButton.qml            custom button (explicit colors, style-independent)
    Card.qml               themed card surface
    StatusPill.qml         status pill
    ThemedDialog.qml       theme-colored modal dialog shell (default-property content)
    ThemedMenu.qml         theme-colored Menu shell (pair with ThemedMenuItem)
    ThemedMenuItem.qml     theme-colored MenuItem, RTL-aware label alignment
                           (stock Basic item text is palette-colored and
                           left-aligned: invisible in dark theme)
    SubscriptionDialog.qml "Add subscription" dialog (ThemedDialog-based)
    ConfigDialog.qml       "Config" dialog (ThemedDialog-based; paste
                           button + multi-config text parsing)
    Theme.qml              typed theme tokens (single instance in main.qml;
                           components declare `required property Theme theme`)
    ThemedSwitch.qml       themed on/off switch (track+knob, RTL-aware knob)
    EmptyState.qml         centered empty-list block (icon/title/message/action)
translations/
  psiphonoverxray_fa.ts    Persian translation (standard Qt Linguist)
src/
  main.cpp                 entry point; loads the QML UI, version from Version.h
  AppController.*          the single QML controller (QObject): cross-manager
                           orchestration + the QML-facing API (legacy
                           MainWindow/widget UI removed in 0.3.44–0.3.47);
                           self-contained pieces were extracted in 0.3.75:
  PsiphonManager.*         Psiphon tunnel lifecycle (selected/active country,
                           start/restart, country ping test, auto-ping)
  EngineConfigService.*    main + ping-test engine config file writing
  TrayManager.*            tray icon/menu (strings supplied by AppController)
  WindowStateManager.*     main-window geometry persist/restore (debounced)
  DockReopen.*             macOS Dock-click reopen swizzle (no-op elsewhere)
  LogBuffer.h              log text behind the logText property, mirrored to
                           app.log in the support dir (appended with a session
                           header, rotated at ~2MB, truncated by Clear)
  LibraryManager.*         config library state (entries/links/selection/ping
                           texts/collapsed groups) + JSON persistence
  TunManager.*             TUN mode/engine state, pre-core lifecycle
                           orchestration (sing-box selector / tun2proxy / xray)
                           and outbound bind injection; config generation and
                           engine-specific route/DNS policy live in the tunnel
                           engines below, platform primitives in the backends:
  tun/TunnelEngine.*       shared base/interface for TUN engine impls (moved
                           code keeps the "TunManager" tr context)
  tun/SingBoxTunnel.*      sing-box selector pre-core (utun100, runtime
                           engine|psiphon selector, scoped DNS)
  tun/Tun2ProxyTunnel.*    tun2proxy TUN engine (no runtime selector;
                           restarted on Psiphon toggles)
  tun/XrayTunnel.*         Xray TUN-inbound pre-core (forwards to engine or
                           Psiphon SOCKS chosen at config generation)
  tun/TunBackend.*         per-OS tunnel backend interface + factory and the
                           launch state shared with ProcessManager
  tun/MacTunBackend.*      macOS TUN: sudo helper/daemonizer, scutil DNS,
                           legacy DNS restore, foreign-utun check
  tun/LinuxTunBackend.*    Linux TUN: pkexec/sudo launch, resolvectl DNS
  tun/WindowsTunBackend.*  Windows TUN: UAC-elevated launch, netsh DNS
                           (one backend class per OS since 0.3.77; the code
                           inside is the exact former #if-branch code)
  RegionCatalog.*          supported Psiphon regions and fixed ports
  AppSettings.*            QSettings persistence
  SubscriptionManager.*    subscription fetch + Base64/link parsing
  LinkConverter.*          share-link / JSON -> outbound conversion (Xray & sing-box)
  XrayConfigBuilder.*      Xray client config generation
  SingBoxConfigBuilder.*   sing-box client config generation
  PsiphonConfigBuilder.*   Psiphon config from the official template
  PingManager.*            real-delay config ping (temp engine, probe, sequencing)
  TrafficMonitor.*         live session byte counters (Xray StatsService API,
                           nettop fallback; pure parsers unit-tested)
  ProcessManager.*         Xray / sing-box / Psiphon process lifecycle
  SystemProxy.*            macOS (networksetup) / Windows (registry) / Linux (gsettings)
  Language.h               language enum + i18n helpers
resources/                 helper binaries (git-ignored, copied next to the
                           executable / into the bundle at build, see CMake):
  xray[.exe]               official build for the host OS/arch
  sing-box[.exe]           official build for the host OS/arch
  psiphon-tunnel-core[.exe] built from official Psiphon source with Go
  tun2proxy[.exe]          TUN helper (unsupported on Windows)
  wintun.dll, libcronet.dll Windows-only runtime DLLs (sing-box TUN /
                           psiphon-tunnel-core), copied next to the exe
```

## Internationalization (standard Qt)

- UI strings use `tr()` / the single-arg `trText(en)` helper with English
  source strings only — **no Persian text anywhere in code or comments**;
  Persian lives solely in `translations/psiphonoverxray_fa.ts` (this
  includes log messages, which go through the same `trText` path).
  QML strings use `qsTr(...)` (context `main` in the `.ts` file).
- The build runs `qt_add_translations` + `lrelease`; the `.qm` is embedded in
  the bundle (`:/i18n/`).
- Language switching uses `QTranslator` (`AppController::applyLanguage`) and the
  choice is persisted under the `language` settings key.
- RTL (standard Qt recipe): the fa `.ts` declares `QT_LAYOUT_DIRECTION`
  = `RTL` in the `QGuiApplication` context, `applyLanguage` calls
  `QGuiApplication::setLayoutDirection`, and the QML **content roots**
  (`mainFlick`, `psiphonPage`, `logPage`, `ThemedDialog` — not the
  `Window` itself, which is not an Item and does not propagate to its
  content item) bind `LayoutMirroring.enabled` with
  `childrenInherit: true`. Empirically `Qt.application.layoutDirection`
  did not flip to RTL on this platform despite `setLayoutDirection`, so
  the QML bindings key off `appController.language === "fa"` instead
  (verified live in an isolated offscreen QML test, including runtime
  toggling); `setLayoutDirection` is kept for native Controls.
  Widget-only `setLayoutDirection` calls do not affect QML.
  x-coordinate positioning (switch knobs) is not mirrored by Qt — those
  bindings XOR with the layout direction explicitly.
- App version single source: `project VERSION` in `CMakeLists.txt`, generated
  into `Version.h`, the bundle `Info.plist` and the About page (the version
  number is displayed only there).

## Build

One-shot build + test + deploy + sign: `scripts/build-deploy.sh`
(`--help` for flags; `--launch-test` adds a 5-second launch smoke test).
Build tree (`build/`, CMake) and distributables (`dist/`) are separate
folders (`BUILD_DIR`/`DIST_DIR` overridable). Before configuring, the
script ensures every helper binary in `resources/`: official `xray`,
`sing-box` and `tun2proxy` releases are fetched when missing (versions
pinned in the script, env overridable; tun2proxy is skipped on Windows),
and `psiphon-tunnel-core` — which has no prebuilt download — is built
from the official Psiphon source with Go (`go build ./ConsoleClient`)
taken from the **latest GitHub release tag** of
`Psiphon-Labs/psiphon-tunnel-core` (not the moving `master` head;
`PSIPHON_TAG`/`PSIPHON_BRANCH` override), source tarball cached under
`build/psiphon-core-src/`; needs `go` and network the first time. Packaging (into `dist/`): macOS gets a DMG by
default (app + `/Applications` shortcut, custom background from
`packaging/macos/dmg-background*.png`, Finder-automated icon layout;
`--no-dmg` skips); Windows gets an Inno Setup installer from
`packaging/windows/PsiphonOverXray.iss` (sidebar art
`wizard-sidebar.bmp`, needs ISCC; `--setup` makes it mandatory,
`--no-setup` skips); Linux packages are opt-in per run with `--deb`,
`--rpm`, `--zip` or `--packages` (all three; `.desktop`/spec live in
`packaging/linux/`). The zip is a portable bundle: the app plus its
bundled Qt runtime (libs/plugins/QML) and the helper binaries
(xray/sing-box/psiphon-tunnel-core/tun2proxy) side by side, run via the
relocatable `psiphonoverxray` launcher script — no system Qt needed.

CI/CD: `.github/workflows/build.yml` runs on the same version-tag pushes
as the release pipeline (cmake build + `ctest` on all three OSes; plain
branch pushes and PRs do not trigger it). `.github/workflows/release.yml` is
the packaging pipeline: pushing a tag `vX.Y.Z` matching the CMake
`project VERSION` (enforced) runs `scripts/build-deploy.sh` for both
architectures on every OS (macOS arm64 via `macos-latest` + Intel via
`macos-15-intel`, Windows x64 + ARM64 via `windows-11-arm`, Linux x64 via
`ubuntu-22.04` + ARM64 via `ubuntu-24.04-arm` (x64 pinned to the oldest
runner for the lowest glibc baseline, 2.35 — the label retires 2027-04-17,
move it to a `container: ubuntu:22.04` build before then; arm64 stays on
24.04 because the arm64 Qt binaries are built there and their tools need
glibc 2.38/libstdc++ 3.4.32, so they do not run on 22.04);
both workflows take the exact Qt version
from the `QT_VERSION` env var at the top of the file, passed to
`install-qt-action`'s `version` input — bump it there to upgrade CI's Qt
(release jobs also install Go via `setup-go` from the `GO_VERSION` env
var there, needed to build `psiphon-tunnel-core` from source; the same
env block sets `XRAY_VERSION`, `SINGBOX_VERSION`, `TUN2PROXY_VERSION`
and `PSIPHON_TAG` — each is either an exact version/tag to download
from that tool's GitHub releases, or `latest` to resolve the newest
release at build time; all are passed through to `build-deploy.sh`);
artifact file names all follow `PsiphonOverXray-<version>-<os>-<arch>`
(arch: `arm64`/`x64`; the Windows installer puts `-installer-` before
the arch, e.g. `PsiphonOverXray-1.0.0-windows-installer-arm64.exe`;
Linux also ships a portable zip per arch and Windows a portable zip per
arch — app + bundled Qt/MSVC runtime + helper binaries, no install
needed), caches
the git-ignored helper binaries
+ psiphon source between runs, and attaches every `dist/` artifact to
the GitHub Release for the tag. Manual `workflow_dispatch` runs only
build and upload workflow artifacts (no release). The macOS DMG's
Finder layout automation is best-effort in CI (plain layout fallback).

This repo is public: **no machine-specific absolute paths** (user home,
local SDK locations) in source, scripts or docs — locate Qt/CMake from
PATH (`qmake`/`cmake`) or env vars (`QT_PREFIX`), as
`scripts/build-deploy.sh` does. Manual equivalent, with Qt's `bin` dir on
PATH:

```bash
QT="$(dirname "$(dirname "$(command -v qmake)")")"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT"
cmake --build build -j 6
```

Unit tests (`tests/test_core.cpp`, Qt Test, `CTest` target `core`): pure
parsing/conversion logic only (region catalog, link conversion, session-only
settings, traffic-sample parsers) — no network or child processes. Run with
`ctest --test-dir build` after configuring.

Helper binaries from `resources/` are copied into
`PsiphonOverXray.app/Contents/Resources/` automatically. For a standalone
deploy bundle:

```bash
$QT/bin/macdeployqt build/PsiphonOverXray.app -qmldir=qml   # -qmldir is REQUIRED for QML modules
cp -f resources/xray resources/sing-box resources/psiphon-tunnel-core \
      build/PsiphonOverXray.app/Contents/Resources/
chmod +x build/PsiphonOverXray.app/Contents/Resources/{xray,sing-box,psiphon-tunnel-core}
codesign --force --deep -s - build/PsiphonOverXray.app
```

Windows deploy (since 0.3.121): the CMake post-build step copies
`resources/*.exe` (+ `wintun.dll`/`libcronet.dll`) next to the executable
automatically (Linux: extensionless helpers next to the binary, where
`ProcessManager::findBinary` looks; macOS: into the bundle as above) — only
the Qt runtime remains manual (`windeployqt build\Release\PsiphonOverXray.exe
--qmldir=qml --compiler-runtime` — the flag ships the MSVC runtime DLLs
next to the exe so a clean Windows box without the VC++ Redistributable
can still launch; `scripts/build-deploy.sh` passes it).
`.github/workflows/build.yml` runs build + `ctest` on
Windows/Linux/macOS runners; helper binaries are git-ignored and absent in
CI, which the conditional copy tolerates.

## QML UI (0.3.0, on `main`)

- The main UI is `qml/main.qml` (Qt Quick Controls): automatic light/dark
  theme from the system palette, top-to-bottom flow — configs → Connect →
  Psiphon region list → status pills → log. All QML files carry
  `pragma ComponentBehavior: Bound` and `.qmllint.ini` keeps
  `UnqualifiedAccess=warning` with zero warnings (outer access is
  id-qualified, delegates declare required properties).
- `AppController` (plain QObject, no widget window) is the single QML
  controller (injected by main.cpp as the root window's initial
  `appController` property via `QQmlComponent::createWithInitialProperties`,
  then forwarded as a required property — no context property): it owns all logic and
  the `Q_PROPERTY` / `Q_INVOKABLE` surface — config/region models, ping
  results, connection state, log text. QML is the only UI. **Every method QML calls must be
  `Q_INVOKABLE`** (including property setters used as functions and
  `pingSelected`) — a plain method silently fails from QML with
  "is not a function" and the control looks dead. Likewise, errors on
  QML-initiated paths must go through `errorOccurred` (the QML dialog),
  never `QMessageBox` — its parent widget window is hidden, so the dialog
  never appears and the button looks frozen. Language switching must call
  `QQmlEngine::retranslate()` (engine handed over via `setQmlEngine` from
  `main.cpp`) or QML `qsTr` bindings keep the old language. Settings
  (appearance + tunnel engine + language) are a full routed page
  (`SettingsPage`, route 3, opened from the sidebar ⚙ row) — a category
  rail plus detail panes of selectable cards, applied immediately with no
  OK/Close; theme is a `themeMode` property (`system` follows the palette).
  The main page is wrapped in a `Flickable` with a vertical `ScrollBar`
  (window minimum is 360×480 — verified by offscreen renders down to
  360px wide with layout intact, switch labels clip below ~340&#8202;; overflow
  scrolls instead of clipping);
  the log lives on its own full-window page (`logPage`, same overlay
  pattern as `psiphonPage`) with a Clear button (`clearLog()`).
- `main.cpp` sets the **Basic** control style via
  `QQuickStyle::setStyle("Basic")` (fully customizable, unlike the
  OS-native styles which ignore `background`/`contentItem`). Dialogs are
  real `Dialog` controls (`ThemedDialog` shell: themed background,
  `Popup.CloseOnEscape` only — scrim clicks do not dismiss), inputs are
  real `TextField`/`TextArea` controls with themed backgrounds
  (`fieldBgColor`/`fieldBorderColor`), and `PButton` is a styled
  `Button` with theme-driven background/contentItem. Trade-off: controls
  no longer follow OS-native appearance (menus/scrollbars use the Basic
  look; menu backgrounds are themed explicitly).
- `main.cpp` adds QML import paths (bundle `../Resources/qml` for deployed
  builds, `QLibraryInfo::Qml2ImportsPath` as dev fallback). Without
  `macdeployqt -qmldir=qml` the bundle has no QML modules and the app exits
  immediately with "module is not installed".
- Closing the QML window hides it to the tray; full quit goes through the
  tray menu (see below).

## Persistence (QSettings)

Everything is stored with `QSettings` (organization/name set in `main.cpp`):

| Key | Contents |
|---|---|
| `libraryEntries` | JSON config library: `[{type:subscription,url,links:[...]}, {type:single,payload}]` |
| `subscriptionUrl` | last imported subscription URL |
| `configLinks` | last fetched flat link list (legacy flat view) |
| `selectedConfigIndex` | selected config index in the flat list |
| `regionCode` | selected Psiphon region code (authoritative; not just an index) |
| `usePsiphon` / `tunMode` / `systemProxyMode` | session-only switches (Psiphon/TUN/system proxy): **not persisted** — always off after a fresh launch, kept only in memory during a run. The selected Psiphon country (`regionCode`, defaulting to the first country) IS persisted |
| `language` | UI language (`fa` / `en`) |
| `themeMode` | UI theme (`system` / `light` / `dark`, default system) |
| `tunEngine` | TUN engine (`tun2proxy` (default) / `singbox` / `xray`) |
| `windowX/Y/Width/Height/Maximized` | main window geometry + maximized flag (QWindow has no saveGeometry; restored at startup, saved debounced on change and at quit; maximized keeps the last normal geometry) |

On every successful fetch the new links replace the previous ones and are
saved. On startup the saved URL/configs are reloaded into the UI.

## Regions and ports

25 currently supported Psiphon regions (from the AvailableEgressRegions
notice), in app order with newly supported regions appended:

```
US, DE, CA, FR, GB, IT, NL, FI, NO, DK, JP, CH, ES, PL, SE, AT, IN, CZ, AU, BE, ID, IE, RO, RS, SG
```

- Only one Psiphon runs at a time, so ports are fixed for all regions:
  SOCKS `1081`, HTTP `8081`.
- Engine SOCKS (Xray/sing-box): `18080`. Temporary ping-test engines:
  `18123`..`18130` (base + per-job slot, up to 8 parallel pings).
- Changing the region while running restarts Psiphon live with the new
  region config.
- The system proxy port follows the real state: Psiphon running → `1081`,
  otherwise engine directly → `18080`.

## Config library and protocols

- One **Add** button/menu (no tabs): "Subscription" and "Single config".
- Everything shows in one shared list:
  - each subscription = a parent group (not selectable) with its fetched
    configs as children;
  - each single config = a standalone item.
- Re-fetching a subscription appends a new group (existing entries untouched).
  The group context menu also has "Update subscription", which refetches the
  same URL and replaces only that group's links; the user's selection is
  preserved by config identity where possible.
- **Config**: paste free-form text — one or more supported URIs and/or
  Xray/sing-box JSON objects anywhere in it (channel posts with prose
  headers/footers work: `LinkConverter::extractConfigPayloads` scans the
  whole text, validates each candidate, dedupes exact repeats, and skips
  everything else). Each found config becomes its own library entry,
  validated and persisted; for full JSON, the first non-direct outbound
  is taken.
- Changing the selected config while connected restarts the engine (and
  Psiphon, when on) live. `onConfigChanged` must call `updateStatus()`
  before its early returns — otherwise the QML highlight only refreshes
  on the 1s poll and selection feels laggy/dead.
- Protocols via Xray: VLESS, VMess, Trojan, Shadowsocks, HTTP, SOCKS.
  Protocols via sing-box (`resources/sing-box` + `SingBoxConfigBuilder`):
  Hysteria2, TUIC, AnyTLS. Both engines listen on SOCKS `18080`.
- HTTP-camouflage links (`headerType=http`) always get complete headers
  (Host defaulting host → SNI → server host, plus User-Agent /
  Accept-Encoding / Connection / Pragma), matching common client templates.
- Xray outbound settings are generated in the **flat** format
  (`settings.address/port/id/...` directly). Xray >= 26.12 removed the
  classic `settings.vnext[]`/`settings.servers[]` wrappers and fails to
  start with them (engine exits instantly, UI drops back to disconnected);
  the flat form is accepted by older Xray builds too (verified against
  26.11.9 and 26.12.22 for all six protocols). `XrayConfigBuilder`
  normalizes classic-format outbounds from imported JSON to flat.
- TLS SNI workaround: when a link's `sni` differs from its (domain) hostname,
  the hostname is sent as `serverName` and the certificate is verified
  against the SNI via `verifyPeerCertByName` (some servers reset connections
  when that SNI is sent directly).

## Context menus (config list / region list)

- On a config: "Ping this config", "Delete".
- On a subscription group: "Ping all in this subscription" (parallel over
  children), "Update subscription", "Delete subscription" (whole group).
- Delete updates the list and storage (`libraryEntries`); selection moves to
  the nearest remaining config and is applied live if the engine is running.
  Deleting the last config also stops the engines.
- On a region: "Ping this region".

## Ping system (real delay)

- Config ping is **not** raw TCP: a temporary engine (Xray/sing-box) starts
  with the config's outbound on a dedicated SOCKS port and a real
  `https://www.gstatic.com/generate_204` request goes through it (real-delay
  measurement). Region ping sends a real request through the Psiphon
  tunnel on `1081`.
- Bulk ping (all configs / one subscription) runs **in parallel**: up to
  `PingManager::kMaxConcurrent` (8) test engines at once, each on its own
  port (`18123`+slot) with its own per-port config file
  (`ping-<port>-xray|singbox-config.json`), the rest queued. A port stays
  reserved until its engine process has actually exited (async terminate,
  kill after 3s), so slots never collide with a dying predecessor.
- After spawning the test engine, wait for its SOCKS5 greeting (poll every
  50ms until it answers) before sending the request —
  firing immediately races Xray startup (~100ms) and fails every Xray ping
  with ConnectionRefused. Then do two GETs and keep the minimum, with one
  retry on failure.
- Standard timeouts: config `5000ms`, region `10000ms`.
- While a ping runs, its row shows a blue "Pinging…" text (set at ping
  start via `setConfigPingText`, replaced by the result at the end);
  same for region rows.
- Results go into the separate **Ping** column of the same list (not glued to
  the name). Colors: green `<300ms`, orange `<1000ms`, red `>=1000ms`;
  timeout is shown red + bold as "Timeout" (localized), other failures as
  "Failed". The selected config is marked with ✓ next to its name.
- Region ping (button or right-click) temporarily connects that region,
  measures it, and restores the active region afterwards. The selected
  region is also pinged automatically once the tunnel reports connected
  (`ConnectedServerRegion`), with a 20s fallback timer; a manual ping of a
  freshly started region waits ~12s for the tunnel to come up.
- **Gotcha:** the config-ping completion handler must take the reply from the
  `finished(QNetworkReply*)` signal argument — `sender()` is the
  `QNetworkAccessManager`, not the reply — and must also handle a reply that
  finishes synchronously inside `get()`. Otherwise results vanish silently.

## Connection button, tray and quit behavior

- Single **Connect/Disconnect** toggle: Connect = start engine + apply
  system proxy on the active port; Disconnect = stop engine/Psiphon + remove
  system proxy. Starting Psiphon (region selection) while connected switches
  the applied proxy port to `1081` automatically.
- There is no connection-mode selector: flow is always
  engine connect → pick Psiphon region. In QML the regions live on a
  separate full-window page (`psiphonPage`, opened by the "Connect to
  Psiphon" button, which is disabled until the engine is running); picking
  a region there activates/restarts the tunnel. The page's own switch
  still gates the list (`usePsiphon && running`).
- Closing the window (red button): the app hides to the tray (menu-bar icon)
  and keeps running; processes stay alive. Double-clicking the tray icon
  brings the window back, as does clicking the Dock icon (handled by
  swizzling `applicationShouldHandleReopen:hasVisibleWindows:` on Qt's
  NSApplication delegate — Qt has no public reopen API).
- "Quit completely" from the tray menu (or Cmd+Q): Xray/sing-box and Psiphon
  are terminated first, the system proxy is removed if applied, then the app
  exits (`shutdownCleanly`).
- `SystemProxy` implementations: macOS via `networksetup` (admin approval),
  Windows via HKCU Internet Settings registry + WinINet notify (no admin),
  Linux via `gsettings org.gnome.system.proxy` (no root).

## TUN mode and password-less system proxy (since 0.3.5)

- **macOS system proxy tries direct `networksetup` first**:
  on an admin account with system-wide-preferences sharing enabled this
  needs no password prompt. Only on authorization failure does it fall back
  to the elevated `osascript` shell.
- **TUN mode** (`tunMode` is session-only like the other switches: never
  persisted, always off on a fresh launch — see the Persistence table)
  replaces the system proxy. The switch is locked (dimmed/disabled) until
  the engine is running; enabling it mid-session rewrites the engine
  config (bind injection) and restarts engine/Psiphon before the pre-core
  starts (see below). Disconnecting also turns the switch off (in memory
  only), so the next Connect always starts in system-proxy mode unless
  TUN is enabled again after connecting.
  All traffic enters a `utun100` interface owned by a second,
  elevated sing-box "pre-core" (`tun-pre-config.json`), which forwards to a
  selector outbound — `engine` (main engine SOCKS 18080) or `psiphon`
  (SOCKS 1081) — switched at runtime via its control API on `19090`
  (`RegionCatalog::kTunApiPort`), so Psiphon toggles never restart it.
  The main engine stays unprivileged and works for every protocol.
- Anti-loop: in TUN mode the main outbound gets `bind_interface` (sing-box)
  or `streamSettings.sockopt.interface` (Xray) set to the Wi-Fi device, so
  the engine's own egress bypasses the utun. The pre-core's loopback
  outbounds are never captured by the utun routes. Do **not** set
  `route.auto_detect_interface` on the pre-core: it binds every outbound
  (including the loopback SOCKS ones) to the physical interface and dials
  to 127.0.0.1 fail with "can't assign requested address" — bind only the
  pre-core's `direct` outbound instead. Toggling TUN on while connected
  must rewrite the engine config (to inject the bind) and restart the
  engine (and Psiphon) before starting the pre-core, with rollback to
  system proxy on failure. Elevated waits pump events in chunks (never a
  plain long `waitForFinished`) or the window freezes during the prompt;
  `m_tunTransition` guards reentrant Connect/TUN clicks meanwhile.
- The pre-core is launched via `osascript ... with administrator
  privileges` (one approval per TUN connect) as a true daemon: a small
  python3 double-fork+setsid script (`tun-daemonize.py`, written next to
  the log) execs sing-box detached from the shell and writes its pid to
  `tun-core.pid`. Plain `nohup ... &` does **not** work here — macOS
  nohup under osascript fails with "can't detach from console" and the
  core dies with the shell (no utun is ever created). The pid is mirrored
  to `tun.pid` (re-adopted on startup); output appends to `tun-core.log`.
  On Linux (since 0.3.76) the same pre-core config is launched through
  `pkexec` (plain `sudo` fallback), owned by QProcess like the macOS sudo
  path; on Windows (since 0.3.76) it is launched elevated via UAC
  (`ShellExecuteExW` runas) and tracked by pid (no output capture;
  sing-box needs `wintun.dll` next to its binary). The macOS paths above
  are unchanged by the port. Since 0.3.77 each OS has its own tunnel
  backend class (`src/tun/MacTunBackend`, `LinuxTunBackend`,
  `WindowsTunBackend` behind the `TunBackend` interface; code moved
  verbatim — `ProcessManager`/`TunManager` only delegate). One shared
  backend instance (owned by `ProcessManager`) is handed to `TunManager`
  by `AppController` via `setTunBackend`. There is no password-less helper on
  Linux/Windows yet: expect one elevation prompt per TUN start (and one
  more for the per-interface DNS cleanup when it was applied). tun2proxy
  TUN works on Linux; on Windows it returns an explicit unsupported
  error (use the sing-box engine). The system proxy is never applied
  while TUN mode is on. Note: another TUN client running at the same time (auto_route
  in both) fights over the default routes — only one TUN can own the
  table at a time; `startTunPreCore` refuses to start (with an error
  dialog) when the default route already points at a foreign utun.
- **Password-less TUN start/stop:** on first TUN use, a one-time elevated
  setup installs a root-owned copy of sing-box at
  `/usr/local/lib/psiphonoverxray/sing-box` plus a narrow sudoers rule
  (visudo-validated, version-stamped `-rm7`). Since 0.3.122 the run
  commands are pinned to the exact shapes the app uses — `sing-box run -c
  *tun-pre-config.json`, `xray run -c *tun-xray-pre-config.json` (fixed
  config file names; the per-user support-dir prefix, which contains
  spaces, stays a leading wildcard), the three sudo probes as exact
  entries (`run --help` / `--version` / `version`), and tun2proxy with its
  fixed flag list for both proxy ports (18080/1081) — while
  `route`/`kill`/`networksetup` keep their broader patterns because their
  argument sequences are built dynamically (route sequences, pids, DNS
  lists) and narrowing them would risk the password-less flow. The
  installed copy (+ stamps) **and the sudoers file itself** are deleted
  again on clean quit (`shutdownCleanly` → `removeInstalledHelper`:
  helper files first, then `/etc/sudoers.d/psiphonoverxray` last, each via
  its own wildcard-free exact-argv `/bin/rm -f` sudoers rule), so no
  standing copy or rule persists between runs; the next TUN start
  recreates both with one elevated prompt (`tunSudoReadyFor` fails on the
  missing copy/stamp). Installs from before the sudoers-file rm rule
  simply fail that last removal and get the file overwritten on their next
  helper rebuild.
  After that the pre-core runs as a
  QProcess-owned `sudo -n` child and stops via terminate/sudo-kill — no
  prompt on connect, disconnect or re-enable. If the helper is missing
  (or the bundled sing-box version changed) the osascript daemonizer
  fallback above is used. Setup is guaranteed single-prompt per TUN
  enable: `ensureTunSudoers` pre-checks the VERSION stamp against the
  bundled binary (and sudo probes) before start and rebuilds the helper
  in that one prompt on mismatch; if the rebuild still fails, the start
  aborts instead of prompting again via the daemonizer fallback
  (`allowElevatedFallback`). The pam_tid step runs last in the install
  script and best-effort — its failure never aborts the core install.
  Trade-off: NOPASSWD sudo for a root-owned
  binary is a standing privilege for the user account for as long as the
  helper is installed (removed on clean quit; a crash can leave copy +
  rule until the next run).
- **DNS in TUN mode:** the pre-core hijacks port-53 traffic
  (`hijack-dns` rule before the private-direct rule) and resolves via
  DoH (1.1.1.1, `detour: proxy`) inside the tunnel (`.local` via the
  system resolver), with stack `system` and `dns_mode: disabled` — the
  1.14 native/hijack DNS modes point Apple interface DNS at the tunnel
  address, which never answers and kills all resolution. Hijacking alone
  does not fix scoped system-resolver queries (they exit via en0 to the
  LAN resolver). On macOS (since 0.3.108, all engines) the app instead
  captures resolver traffic by **host routes**: it reads the currently
  configured IPv4 DNS servers (`scutil --dns`, read-only) and adds a
  `-host` route for each via the tunnel gateway (sudo `route`), removed
  on stop/disconnect/quit — no DNS setting (service or scoped) is ever
  modified, and the hijack/virtual/dns-outbound answerers above handle
  the queries once they enter the tunnel. For the sing-box engine on
  macOS the app additionally installs the default route via the tunnel
  gateway itself (same `setupTunRoutes` machinery as tun2proxy, removed
  after sing-box stops) instead of relying solely on sing-box
  `auto_route`, which on some macOS versions captured DNS but leaked
  main traffic via en0. Linux/Windows keep their
  scoped-DNS mechanisms (`resolvectl` / elevated `netsh`). It never rewrites the
  Wi-Fi service DNS (removed in 0.3.31 after repeated breakage; the
  legacy restore path remains only to clean `tun-dns-backup.txt`
  leftovers, using the literal `empty` token). Linux equivalent:
  `resolvectl dns utun100 172.28.0.2` + `resolvectl domain utun100 '~.'`
  via pkexec/sudo (reverted with `resolvectl revert`); Windows: elevated
  `netsh interface ip set dnsservers name="utun100" static 172.28.0.2`
  (reverted to dhcp). Default-interface detection for the anti-loop bind:
  macOS `networksetup`/`route`, Linux `ip route show default`,
  Windows `Get-NetRoute` InterfaceAlias.
- **Tunnel engine choice** (Settings, persisted `tunEngine`):
  `tun2proxy` (default, first option in Settings), `singbox`
  (selector-based pre-core above), or
  `xray` (its own TUN inbound as pre-core: XrayTunnel generates a
  utun100 config with explicit private CIDRs -> direct, everything else
  -> engine/Psiphon SOCKS chosen at config generation, so Psiphon
  toggles restart it like tun2proxy; launched through the same
  process-manager `startTun` path with helper stamp `-rm3`)
  (needs a `tun2proxy` binary — named exactly `tun2proxy` in
  `resources/`, copied into the bundle by CMake/the deploy script, or on
  PATH via Homebrew — launched as `--tun utun100
  --proxy socks5://127.0.0.1:<engine|psiphon port>
  --dns virtual --dns-addr 1.1.1.1` (macOS: deliberately WITHOUT
  `--setup` since 0.3.104 — `--setup` rewrites the Wi-Fi service DNS and
  /etc/resolv.conf and restores them imperfectly, turning DHCP-automatic
  into an explicit static entry; instead the macOS backend installs the
  default route via the tunnel gateway itself with sudo `route`
  (sudoers rule added in helper stamp `-rm2`), keeps the original
  gateway as a scoped `-ifscope` default for bound sockets, and restores
  the exact original default route on stop. No scoped DNS is set for
  tun2proxy either: its virtual DNS intercepts port-53 traffic routed
  into the tunnel and answers fake-pool IPs, while the engine-side
  lookups are covered by the forced real resolver and server-IP pinning
  below. Linux still uses `--setup`.) Verified against tun2proxy 0.8.10
  CLI; end-to-end (curl through tun2proxy -> engine -> site) verified
  in a clean test. Engine configs get a forced real resolver
  (`dns.servers: ["1.1.1.1"]` / sing-box udp 1.1.1.1) so the engine does
  not resolve its server hostname through tun2proxy's fake-IP DNS and
  then dial a 198.18.x.x address itself.
  Psiphon toggles restart it since it
  has no runtime selector). Same macOS scoped-resolver limitation
  applies to tun2proxy's virtual DNS — it only sees queries actually
  sent to it, so the leak class is OS-level, not engine-level (Xray's
  own TUN likewise does not configure system DNS on macOS).
- The one-time helper setup also enables Touch ID for sudo
  (`auth sufficient pam_tid.so` in `/etc/pam.d/sudo_local`), so the
  native admin sheet offers biometry where enrolled.

## Psiphon configuration

Each Psiphon config is generated from the official PsiphonLinux template
(the `psiphon.config` of `SpherionOS/PsiphonLinux`): `PropagationChannelId`,
`SponsorId`, `RemoteServerListUrl`, `RemoteServerListSignaturePublicKey`
(public key for verifying the server list signature). Per-instance dynamic
fields: ports, `EgressRegion`, a separate `DataRootDirectory`, and
`UpstreamProxyURL` (the engine SOCKS).

## App icons (per platform)

- Source: `PsiphonOverXray.svg` (rounded-rect artwork, transparent
  corners). Artwork since 0.3.135: diagonal blue gradient rounded square,
  white shield, bold blue "P" (the old droplet was unrelated to the app).
  `.icns` (macOS) and the `icons/hicolor` PNGs are generated from it by
  rendering at each size — the rounded-rect background is a real filled
  shape (no clipPath), so renderers without clip support stay correct and
  corners stay transparent. Regenerate all together whenever the SVG
  changes. Exception: the Windows `.ico` files are no longer generated
  from the SVG (see the Windows bullet below).
- macOS: **no `setWindowIcon`** (main.cpp) — the Dock/Finder icon stays
  the bundle `.icns` (system squircle) for the whole run; setting a
  window icon replaces the NSApplication icon at launch with a square
  pixmap. The menu-bar (tray) icon is a template/mask (tint) image
  (`QIcon::setIsMask(true)` in `TrayManager::makeIcon`): a monochrome
  shield+"P" silhouette the system tints to match the menu bar — color
  icons there are wrong (the 0.3.155 color-dot experiment was reverted
  in 0.3.156; tint is per-image, so a tinted shield with a colored dot
  cannot exist in one icon). State is encoded in the silhouette's
  opacity only (since 0.3.157, after the user rejected dot/notch
  indicators as invisible clutter): faint shield (alpha ~115) when
  disconnected, solid full-opacity shield when connected. No dot.
- Windows: `setWindowIcon(:/icons/PsiphonOverXray.ico)` (multi-size
  16..256 PNG entries) so the QML window/taskbar button has an icon; the
  exe-embedded `ICON` resource (`PsiphonOverXray.rc`) alone does not reach
  the QML window. Linux keeps the SVG window icon. Since 1.0.1 both
  Windows icons are generated from `packaging/windows/installer-icon.png`
  (512×512 RGBA: the app tile emerging from an open box, transparent
  background) instead of the SVG tile, replacing the previous plain-tile
  `.ico`: the app icon `PsiphonOverXray.ico` (embedded in the exe and
  shipped via `resources.qrc`, so shortcuts/taskbar/uninstall listings
  show it) and the installer icon
  `packaging/windows/PsiphonOverXray-installer.ico`, wired as
  `SetupIconFile` in `packaging/windows/PsiphonOverXray.iss` (the
  uninstall entry points at the exe, so it shows the embedded app icon).
  Regenerate both `.ico` files together (same 16/24/32/48/64/128/256 size
  set) whenever `installer-icon.png` changes; do not regenerate the
  Windows `.ico` from the SVG.

## Versioning and release checklist (standing rule)

The app version (`project VERSION` in `CMakeLists.txt`) is bumped **only
when the application's own source code changes** (`src/`, `qml/`, app
resources — anything that can affect how the app behaves for the user).
Changes that do not affect the app's functionality — CI/CD workflows,
build/deploy/packaging scripts, docs (`AGENTS.md`, README) — do **not**
get a version bump; commit them without touching `project VERSION`
(and build/deploy locally only to verify them). A release tag must still
match `project VERSION`, so non-app changes ride along with the next
app-code release (or the tag is moved to the latest commit).

After every **app-code** change:

1. Bump the patch version in `CMakeLists.txt` (`project VERSION`, e.g.
   `0.3.2` → `0.3.3`). Everything else (generated `Version.h`, bundle
   `Info.plist`, About page) derives from that single source. The version
   number is displayed only on the About page — not in the sidebar/MainPage
   headers or the tray tooltip.
2. Take a deploy build: `cmake --build` + `macdeployqt -qmldir=qml` + make
   sure `xray`, `sing-box` and `psiphon-tunnel-core` are inside
   `Contents/Resources` + `codesign`. Launch-test the bundle.
3. Commit the change.

## Git

- Commit after **every** change (`git add` source files + commit with a
  descriptive message).
- Binaries under `resources/` and the `build/` folder are git-ignored and
  never committed.
- Never put subscription links, UUIDs or secrets in source code or commit
  messages — they are credentials.

## Quick troubleshooting

- Xray config error: `xray run -test -config <file>`
- App runtime log: the app's own log panel (engine/Psiphon output is piped
  there).
- Process state: `pgrep -fl 'xray|psiphon'`
- Generated config files: `~/Library/Application Support/Local/PsiphonOverXray/`
- QML fails to load in the bundle ("module ... is not installed"): re-run
  `macdeployqt` with `-qmldir=qml` (see Build section).
