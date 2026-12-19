# PsiphonOverXray — راهنمای ایجنت‌ها

اپ دسکتاپ macOS (Qt 6 / C++17) که ترافیک سیستم را از طریق یک کانفیگ Xray (VLESS و...) و در صورت انتخاب، از طریق تونل Psiphon رد می‌کند.

## جریان اجرا

1. کاربر لینک اشتراک (Subscription URL) را وارد می‌کند.
2. اپ اشتراک را از سرور می‌گیرد؛ اگر خروجی Base64 بود decode می‌کند و لینک‌های `vless://`، `vmess://`، `trojan://` و `ss://` را لیست می‌کند.
3. کاربر یک کانفیگ از لیست انتخاب می‌کند؛ لینک انتخاب‌شده موقع Start به outbound کانفیگ Xray تبدیل می‌شود (SOCKS لوکال `127.0.0.1:18080` ← outbound لینک انتخاب‌شده).
4. دو حالت اتصال:
   - **از طریق سایفون (پیش‌فرض):** یک پروسس `psiphon-tunnel-core` برای ریجن انتخابی اجرا می‌شود که `UpstreamProxyURL` آن SOCKS Xray است؛ پروکسی سیستم روی پورت SOCKS سایفون (1081 تا 10818) تنظیم می‌شود.
   - **مستقیم با Xray:** سایفون اجرا نمی‌شود؛ پروکسی سیستم مستقیم روی SOCKS خود Xray (18080) می‌نشیند و خروجی، کشور سرور لینک انتخابی است.
5. دکمهٔ «اعمال پروکسی سیستم» روی macOS فقط از طریق `networksetup` (با تأیید ادمین از طریق osascript) ساکس فایروال `Wi-Fi` را تنظیم می‌کند — Native VPN / Network Extension استفاده نمی‌شود و اکانت Apple Developer لازم نیست.

## ساختار

```
CMakeLists.txt
translations/
  psiphonoverxray_fa.ts   ترجمهٔ فارسی (استاندارد Qt Linguist)
src/
  main.cpp                نقطهٔ ورود QApplication (نسخهٔ اپ)
  mainwindow.ui           فرم Qt Designer (چیدمان و راست‌به‌چپ با جهت زبان)
  mainwindow.*            فقط رابط کاربری + ارکستراسیون
  RegionCatalog.*         لیست ریجن‌ها و پورت‌های ثابت
  AppSettings.*           ذخیره‌سازی QSettings
  SubscriptionManager.*   دریافت اشتراک و پارس Base64/لینک‌ها
  LinkConverter.*         تبدیل share link به outbound Xray
  XrayConfigBuilder.*     ساخت کانفیگ کلاینت Xray
  PsiphonConfigBuilder.*  ساخت کانفیگ سایفون از تمپلیت رسمی
  ProcessManager.*        مالکیت پروسس‌های Xray و سایفون (شروع/توقف/ری‌استارت)
  SystemProxy.*           پروکسی سیستم مک با networksetup
  Language.h              enum زبان و کمکی‌های چندزبانه
resources/        باینری‌های کمکی (در گیت نیستند):
  xray                    نسخهٔ رسمی darwin/arm64
  psiphon-tunnel-core     بیلدشده از سورس رسمی با Go برای darwin/arm64
```

## چندزبانه (استاندارد Qt)

- متن‌های رابط کاربری با `tr()` و سورس انگلیسی نوشته شده‌اند؛ ترجمهٔ فارسی در `translations/psiphonoverxray_fa.ts` است.
- در بیلد، `qt_add_translations` + ‏`lrelease` فایل ‎`.qm`‎ را تولید و در باندل embed می‌کنند (`:/i18n/`).
- تعویض زبان در UI با `QTranslator` (`MainWindow::applyLanguage`) انجام می‌شود و انتخاب زبان با کلید `language` در تنظیمات ذخیره می‌شود.
- آیکن اپ: `PsiphonOverXray.svg` (سورس) → ‎`PsiphonOverXray.icns`‎ در باندل (`MACOSX_BUNDLE_ICON_FILE`).
- نسخهٔ اپ در `CMakeLists.txt` (`project VERSION`) و `Info.plist` باندل (`0.2.0`) و برچسب نسخه در UI نمایش داده می‌شود.

## بیلد

Qt و CMake این ماشین روی `<qt-sdk>` نصب‌اند و در `.zshrc` به PATH اضافه شده‌اند:

```bash
export PATH="<qt-bin>:<cmake-bin>:$PATH"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="<qt-prefix>"
cmake --build build -j 6
codesign --force --deep -s - build/PsiphonOverXray.app
```

باینری‌های `resources/` موقع بیلد خودکار وارد `PsiphonOverXray.app/Contents/Resources/` می‌شوند. برای مستقل شدن باندل، فریم‌ورک‌های Qt را با `macdeployqt` داخل `.app/Contents/Frameworks` embed کن و دوباره ساین بگیر.

## ذخیره‌سازی (Persistence)

همه‌چیز با `QSettings` (پیش‌فرض سازمان/نام اپ در `main.cpp`) ذخیره می‌شود:

| کلید | محتوا |
|---|---|
| `subscriptionUrl` | لینک اشتراک واردشده |
| `configLinks` | آخرین لیست لینک‌های دریافت‌شده از اشتراک |
| `selectedConfigIndex` | ایندکس کانفیگ انتخابی در لیست |
| `regionIndex` | ایندکس ریجن سایفون انتخابی |
| `modeIndex` | حالت اتصال (۰=از طریق سایفون، ۱=مستقیم) |

با هر Fetch موفق، لیست قبلی با لیست جدید جایگزین و ذخیره می‌شود. موقع استارت اپ، لینک و کانفیگ‌های ذخیره‌شده دوباره در UI لود می‌شوند.

## نگاشت ریجن‌ها و پورت‌ها

۲۵ ریجن پشتیبانی‌شدهٔ فعلی سایفون (از نوتیس AvailableEgressRegions)، با ترتیب قبلی اپ و ریجن‌های جدید در انتها:

US, DE, CA, FR, GB, IT, NL, FI, NO, DK, JP, CH, ES, PL, SE, AT, IN, CZ, AU, BE, ID, IE, RO, RS, SG

- چون در هر لحظه فقط یک سایفون اجرا می‌شود، پورت ثابت است: SOCKS ‏`1081` و HTTP ‏`8081` برای همهٔ ریجن‌ها
- با تغییر ریجن هنگام اجرا، سایفون خودکار با کانفیگ ریجن جدید ری‌استارت می‌شود
- ریجن ذخیره‌شده با کلید `regionCode` نگه داشته می‌شود (نه فقط ایندکس)
- SOCKS Xray: ‏`18080`

## رفتار ترِی و خروج

- بستن پنجره (دکمهٔ قرمز): اپ مخفی می‌شود و در ترِی (آیکون P در نوار منو) ادامه می‌دهد؛ پروسس‌ها زنده می‌مانند.
- «خروج کامل» از منوی ترِی یا Cmd+Q: ابتدا Xray و سایفون terminate می‌شوند، اگر پروکسی سیستم اعمال شده باشد حذف می‌شود، بعد اپ خارج می‌شود (`shutdownCleanly`).
- دابل‌کلیک روی آیکون ترِی پنجره را برمی‌گرداند.

## تنظیمات سایفون

کانفیگ هر سایفون از تمپلیت رسمی PsiphonLinux ساخته می‌شود (همان `psiphon.config` ریپوی `SpherionOS/PsiphonLinux`): شامل `PropagationChannelId`، `SponsorId`، `RemoteServerListUrl` و `RemoteServerListSignaturePublicKey` (کلید عمومی برای بررسی امضای لیست سرورها). فیلدهای داینامیک هر اینستنس: پورت‌ها، `EgressRegion`، ‏`DataRootDirectory` جدا و `UpstreamProxyURL`.

## گیت

- بعد از **هر تغییر** یک کامیت بزن (`git add` فایل‌های سورس + کامیت با پیام توصیفی).
- باینری‌های `resources/` و پوشهٔ `build/` در `.gitignore` هستند و کامیت نمی‌شوند.
- هرگز لینک اشتراک، UUID یا سکرت را داخل سورس یا پیام کامیت نگذار.

## عیب‌یابی سریع

- خطای کانفیگ Xray: `xray run -test -config <file>`
- لاگ اجرای اپ: خروجی پروسس‌ها در پنل لاگ خود اپ چاپ می‌شود.
- وضعیت پروسس‌ها: `pgrep -fl 'xray|psiphon'`
- فایل‌های کانفیگ ساخته‌شدهٔ اپ: `~/Library/Application Support/PsiphonOverXray/`

## منو، دارک‌مود و آیکن (0.2.0)

- **منوی تنظیمات (Settings):** زیرمنوی «زبان» (فارسی/English، ذخیره‌شونده) و اکشن «درباره اپلیکیشن» که دیالوگ About با نام و نسخهٔ اپ را نشان می‌دهد. کمبوباکس زبان روی صفحهٔ اصلی نیست.
- **راست‌به‌چپ:** فرم از `mainwindow.ui` می‌آید و جهت چیدمان با زبان فعلی (فارسی=RightToLeft) روی پنجره ست می‌شود؛ تراز متن‌ها AlignLeading است.
- **دارک‌مود:** استایل نوار وضعیت با `updateStatusStyle` بر اساس روشنایی `QPalette::Window` انتخاب می‌شود و با سیگنال `paletteChanged` خودکار به‌روز می‌شود.
- **آیکن چندپلتفرمی:** سورس `PsiphonOverXray.svg` (قطرهٔ P سایفون روی X شعاعی Xray)؛ خروجی macOS ‏`PsiphonOverXray.icns`، ویندوز `PsiphonOverXray.ico` + ‏`PsiphonOverXray.rc`، لینوکس `icons/hicolor/<size>/apps/psiphonoverxray.png` + ‏`packaging/linux/psiphonoverxray.desktop`.

## پروتکل‌ها و کانفیگ تکی (0.2.0)

- پروتکل‌های Xray: VLESS، VMess، Trojan، Shadowsocks، HTTP، SOCKS (از لینک اشتراک یا کانفیگ تکی).
- پروتکل‌های sing-box: Hysteria2، TUIC، AnyTLS — برای این‌ها به‌جای Xray، موتور `sing-box` (باینری `resources/sing-box`) با کانفیگ ساخته‌شده توسط `SingBoxConfigBuilder` اجرا می‌شود؛ ورودی SOCKS هر دو موتور روی `18080` است.
- **کانفیگ تکی (بدون اشتراک):** در ردیف «کانفیگ تکی» می‌توانی یک URI (هر لینک پشتیبانی‌شده) یا JSON کامل Xray/sing-box پیست کنی؛ اعتبارسنجی می‌شود، به لیست کانفیگ‌ها اضافه و ذخیره می‌شود. JSON کامل: اولین outbound غیرمستقیمش برداشته می‌شود.
- تغییر کانفیگ انتخابی وسط اجرا: موتور (Xray/sing-box) و در حالت سایفون، پروسس سایفون، زنده ری‌استارت می‌شوند.

## لیست درختی کانفیگ‌ها و دکمهٔ افزودن (بدون تب)

- تب‌ها حذف شده‌اند. یک دکمهٔ **افزودن (Add)** با منوی دوگزینه‌ای هست: «اشتراک» و «کانفیگ تکی».
- همه‌چیز در **یک لیست درختی مشترک** (`QTreeWidget` به نام `configTree`) نمایش داده می‌شود:
  - هر اشتراک = یک آیتم والد (غیرقابل انتخاب) با زیرمجموعهٔ کانفیگ‌های فچ‌شده‌اش.
  - هر کانفیگ تکی = یک آیتم مستقل بدون زیرمجموعه.
- ساختار ذخیره‌شده در تنظیمات با کلید `libraryEntries` (JSON) نگه داشته می‌شود: ‏`[{type:subscription,url,links:[...]}, {type:single,payload}]` — با دریافت مجدد اشتراک، گروه جدید به انتهای لیست اضافه می‌شود (قبلی‌ها دست نمی‌خورند).
- پینگ روی هر کانفیگ از روی لیست انجام می‌شود (TCP connect به هاست:پورت خود کانفیگ).

## منوی راست‌کلیک روی لیست کانفیگ‌ها

- روی هر کانفیگ: «پینگ این کانفیگ» و «حذف».
- روی سرگروه اشتراک: «پینگ همهٔ این اشتراک» (ترتیبی روی زیرمجموعه‌ها) و «حذف اشتراک» (کل گروه).
- حذف، لیست و ذخیره‌سازی (`libraryEntries`) را به‌روز می‌کند؛ انتخاب به نزدیک‌ترین کانفیگ باقی‌مانده می‌رود و اگر موتور در حال اجرا باشد زنده اعمال می‌شود. حذف آخرین کانفیگ، موتورها را هم متوقف می‌کند.

- روی سرگروه اشتراک گزینهٔ «به‌روزرسانی اشتراک» هم هست: همان URL دوباره فچ می‌شود و `links` همان گروه با لیست جدید جایگزین می‌شود (انتخاب کاربر بر اساس خود کانفیگ حفظ می‌شود و اگر عوض شده باشد زنده اعمال می‌شود).
