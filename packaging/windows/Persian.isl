; *** Inno Setup version 6.5.0+ Persian messages ***
;
; To download user-contributed translations of this file, go to:
;   https://jrsoftware.org/files/istrans/
;
; Note: When translating this text, do not add periods (.) to the end of
; messages that didn't have them already, because on those messages Inno
; Setup adds the periods automatically (appending a period would result in
; two periods being displayed).
;
; Translated by:
;   Peyman Mohammadi (peymanr34@outlook.com)
; For contributions, please visit:
;   https://github.com/peymanr34/inno-setup-translations

[LangOptions]
; The following three entries are very important. Be sure to read and 
; understand the '[LangOptions] section' topic in the help file.
LanguageName=پارسی
LanguageID=$0429
LanguageCodePage=1256
RightToLeft=yes
; If the language you are translating to requires special font faces or
; sizes, uncomment any of the following entries and change them accordingly.
;DialogFontName=
;DialogFontSize=9
;DialogFontBaseScaleWidth=7
;DialogFontBaseScaleHeight=15
;WelcomeFontName=Segoe UI
;WelcomeFontSize=14

[Messages]

; *** Application titles
SetupAppTitle=نصب کننده
SetupWindowTitle=نصب کننده - %1
UninstallAppTitle=حذف کننده
UninstallAppFullTitle=حذف کننده %1

; *** Misc. common
InformationTitle=آگاهی
ConfirmTitle=باشه
ErrorTitle=نادرستی

; *** SetupLdr messages
SetupLdrStartupMessage=این %1 را نصب می‌کند. آیا مایل به ادامه هستید؟
LdrCannotCreateTemp=نادرستی در ساخت یک پرونده موقت. نصب کننده متوقف شد
LdrCannotExecTemp=نادرستی در اجرای پرونده در پوشه موقت. نصب کننده متوقف شد
HelpTextNote=

; *** Startup error messages
LastErrorMessage=%1.%n%nنادرستی %2: %3
SetupFileMissing=پرونده %1 در پوشه نصب نیست. لطفاً دشواری را از میان بردارید و یا یک رونوشت نو از برنامه را دریافت کنید.
SetupFileCorrupt=پرونده های نصب کننده آسیب دیده‌اند. لطفاً یک رونوشت نو از برنامه را دریافت کنید.
SetupFileCorruptOrWrongVer=پرونده های نصب کننده آسیب دیده‌اند، یا با این ویرایش از نصب کننده سازگار نیستند. لطفاً دشواری را از میان بردارید و یا یک رونوشت نو از برنامه را دریافت کنید.
InvalidParameter=یک عبارت ورودی نادرست برای خط فرمان فرستاده شده است:%n%n%1
SetupAlreadyRunning=نصب کننده از قبل در حال اجراست.
WindowsVersionNotSupported=این برنامه از ویرایش ویندوزی که بر روی رایانه شما در حال اجراست پشتیبانی نمی‌کند.
WindowsServicePackRequired=این برنامه نیازمند %1 سرویس پک %2 یا بالاتر است.
NotOnThisPlatform=این برنامه روی %1 اجرا نمی‌شود.
OnlyOnThisPlatform=این برنامه باید بر روی %1 اجرا شود.
OnlyOnTheseArchitectures=این برنامه تنها می‌تواند بر روی ویرایش های ویندوزی نصب شود که برای معماری های پردازنده زیر طراحی شده‌اند:%n%n%1
WinVersionTooLowError=این برنامه نیازمند %1 ویرایش %2 یا بالاتر است.
WinVersionTooHighError=این برنامه نمی‌تواند بر روی %1 ویرایش %2 یا بالاتر نصب شود.
AdminPrivilegesRequired=هنگام نصب این برنامه، شما باید به عنوان یک کاربر مدیر وارد سامانه شده باشید.
PowerUserPrivilegesRequired=در هنگام نصب این برنامه، شما باید به عنوان کاربر مدیر وارد سامانه شده باشید و یا اینکه عضو گروه Power Users باشید.
SetupAppRunningError=نصب کننده دریافته است که %1 هم اکنون در حال اجراست.%n%nلطفاً اکنون تمام نمونه های آن را بسته، و سپس برای ادامه بر روی باشه، و یا برای بیرون رفتن بر روی بازگشت کلیک کنید.
UninstallAppRunningError=حذف کننده دریافته است که %1 هم اکنون در حال اجراست.%n%nلطفاً اکنون تمام نمونه های آن را بسته، و سپس برای ادامه بر روی باشه، و یا برای بیرون رفتن بر روی بازگشت کلیک کنید.

; *** Startup questions
PrivilegesRequiredOverrideTitle=گزینش روش نصب نصب کننده
PrivilegesRequiredOverrideInstruction=گزینش روش نصب
PrivilegesRequiredOverrideText1=%1 را می‌توان برای تمامی کاربران (نیازمند دسترسی مدیر)، و یا تنها برای شما نصب کرد.
PrivilegesRequiredOverrideText2=%1 را می‌توان تنها برای شما، و یا تمامی کاربران (نیازمند دسترسی مدیر) نصب کرد.
PrivilegesRequiredOverrideAllUsers=نصب برای &تمامی کاربران
PrivilegesRequiredOverrideAllUsersRecommended=نصب برای &تمامی کاربران (پیشنهاد می‌شود)
PrivilegesRequiredOverrideCurrentUser=نصب تنها برای &من
PrivilegesRequiredOverrideCurrentUserRecommended=نصب تنها برای &من (پیشنهاد می‌شود)

; *** Misc. errors
ErrorCreatingDir=نصب کننده قادر به ساخت پوشه "%1" نبود
ErrorTooManyFilesInDir=ساخت یک پرونده در پوشه "%1" به دلیل آنکه حاوی تعداد زیادی پرونده است شدنی نیست

; *** Setup common messages
ExitSetupTitle=بیرون رفتن از نصب کننده
ExitSetupMessage=نصب به پایان نرسیده است. اگر اکنون بیرون بروید، برنامه نصب نخواهد شد.%n%nشما می‌توانید نصب کننده را دوباره در زمانی دیگر برای پایان کار نصب اجرا کنید.%n%nآیا می‌خواهید از نصب کننده بیرون بروید؟
AboutSetupMenuItem=&درباره نصب کننده...
AboutSetupTitle=درباره نصب کننده
AboutSetupMessage=%1 %2%n%3%n%n%1 صفحه اصلی:%n%4
AboutSetupNote=
TranslatorNote=

; *** Buttons
ButtonBack=< &پس
ButtonNext=&پیش >
ButtonInstall=&نصب
ButtonOK=باشه
ButtonCancel=بازگشت
ButtonYes=&بله
ButtonYesToAll=بله برای &همه
ButtonNo=&خیر
ButtonNoToAll=خی&ر برای همه
ButtonFinish=&پایان
ButtonBrowse=&گزینش...
ButtonWizardBrowse=&گزینش...
ButtonNewFolder=&ساخت پوشه نو

; *** "Select Language" dialog messages
SelectLanguageTitle=گزینش زبان نصب کننده
SelectLanguageLabel=زبانی که هنگام نصب به کار برده شود را برگزینید.

; *** Common wizard text
ClickNext=برای ادامه بر روی پیش کلیک کنید، و یا برای بیرون رفتن از نصب کننده بر روی بازگشت کلیک کنید.
BeveledLabel=
BrowseDialogTitle=گزینش پوشه
BrowseDialogLabel=از فهرست زیر یک پوشه را برگزیده و سپس بر روی باشه کلیک کنید.
NewFolderName=پوشه نو

; *** "Welcome" wizard page
WelcomeLabel1=به ویزارد نصب کننده [name] خوش آمدید
WelcomeLabel2=این [name/ver] را بر روی رایانه شما نصب می‌کند.%n%nپیشنهاد می‌شود قبل از ادامه تمامی برنامه های دیگر را ببندید.

; *** "Password" wizard page
WizardPassword=گذرواژه
PasswordLabel1=این نصب با گذرواژه محافظت شده است.
PasswordLabel3=لطفاً گذرواژه را ارائه دهید، سپس برای ادامه بر روی پیش کلیک کنید. گذرواژه ها حساس به حروف بزرگ و کوچک هستند.
PasswordEditLabel=&گذرواژه:
IncorrectPassword=گذرواژه وارد شده نادرست است. لطفاً دوباره کوشش کنید.

; *** "License Agreement" wizard page
WizardLicense=پیمان‌نامه
LicenseLabel=لطفاً آگاهی مهم زیر را قبل از ادامه بخوانید.
LicenseLabel3=لطفاً پیمان‌نامه زیر را بخوانید. شما باید بندهای این پیمان‌نامه را پیش از ادامه کار نصب بپذیرید.
LicenseAccepted=من پیمان‌نامه را &می‌پذیرم
LicenseNotAccepted=من پیمان‌نامه را &نمی‌پذیرم

; *** "Information" wizard pages
WizardInfoBefore=آگاهی
InfoBeforeLabel=لطفاً آگاهی مهم زیر را قبل از ادامه بخوانید.
InfoBeforeClickLabel=زمانی که آماده برای ادامه نصب هستید، بر روی پیش کلیک کنید.
WizardInfoAfter=آگاهی
InfoAfterLabel=لطفاً آگاهی مهم زیر را قبل از ادامه بخوانید.
InfoAfterClickLabel=زمانی که آماده برای ادامه نصب هستید، بر روی پیش کلیک کنید.

; *** "User Information" wizard page
WizardUserInfo=آگاهی کاربر
UserInfoDesc=لطفاً آگاهی خود را وارد کنید.
UserInfoName=&نام کاربری:
UserInfoOrg=&نهاد:
UserInfoSerial=&شماره ردیف:
UserInfoNameRequired=شما باید یک نام را وارد کنید.

; *** "Select Destination Location" wizard page
WizardSelectDir=گزینش محل مقصد
SelectDirDesc=کجا باید [name] نصب شود؟
SelectDirLabel3=نصب کننده [name] را در پوشه زیر نصب می‌کند.
SelectDirBrowseLabel=برای ادامه، بر روی پیش کلیک کنید. اگر مایل به گزینش پوشه دیگر هستید، بر روی گزینش کلیک کنید.
DiskSpaceGBLabel=حداقل [gb] گیگابایت از فضای خالی دیسک مورد نیاز است.
DiskSpaceMBLabel=حداقل [mb] مگابایت از فضای خالی دیسک مورد نیاز است.
CannotInstallToNetworkDrive=نصب کننده نمی‌تواند در یک درایو شبکه نصب را انجام دهد.
CannotInstallToUNCPath=نصب کننده نمی‌تواند در یک راه UNC نصب را انجام دهد.
InvalidPath=شما باید یک راه کامل همراه با حرف درایو را وارد کنید؛ به عنوان مثال:%n%nC:\App%n%nو یا یک راه UNC به شکل:%n%n\\server\share
InvalidDrive=درایو یا هم‌رسانی UNC برگزیده‌شده پیدا نمی‌شود و یا دسترس‌پذیر نیست. لطفاً یکی دیگر را برگزینید.
DiskSpaceWarningTitle=فضای خالی دیسک کافی نیست
DiskSpaceWarning=نصب کننده به حداقل %1 کیلوبایت فضای خالی برای نصب نیاز دارد، اما درایو برگزیده فقط %2 کیلوبایت در دسترس دارد.%n%nآیا به هر حال مایل به ادامه هستید؟
DirNameTooLong=نام پوشه یا راه بسیار طولانی است.
InvalidDirName=نام پوشه درست نیست.
BadDirName32=نام پوشه ها نمی‌تواند حاوی هر یک از نویسه های زیر باشد:%n%n%1
DirExistsTitle=پوشه از قبل هست
DirExists=این پوشه:%n%n%1%n%nاز قبل هست. آیا به هر حال مایل به نصب در آن پوشه هستید؟
DirDoesntExistTitle=پوشه نیست
DirDoesntExist=این پوشه:%n%n%1%n%nنیست. آیا مایل به ساختن آن هستید؟

; *** "Select Components" wizard page
WizardSelectComponents=گزینش بخش‌ها
SelectComponentsDesc=کدام بخش‌ها باید نصب شوند؟
SelectComponentsLabel2=بخش‌هایی که مایل به نصب آن‌ها هستید را برگزینید؛ بخش‌هایی که نمی‌خواهید نصب کنید را بردارید. زمانی که آماده برای ادامه بودید بر روی پیش کلیک کنید.
FullInstallation=نصب کامل
; if possible don't translate 'Compact' as 'Minimal' (I mean 'Minimal' in your language)
CompactInstallation=نصب فشرده
CustomInstallation=نصب سفارشی
NoUninstallWarningTitle=بخش‌ها وجود دارند
NoUninstallWarning=نصب کننده دریافته است که بخش‌ها زیر از قبل بر روی رایانه شما نصب شده است:%n%n%1%n%nبرداشتن گزیده این بخش‌ها آن‌ها را حذف نمی‌کند.%n%nآیا به هر حال مایل به ادامه هستید؟
ComponentSize1=%1 کیلوبایت
ComponentSize2=%1 مگابایت
ComponentsDiskSpaceGBLabel=گزینش کنونی به حداقل [gb] گیگابایت فضای دیسک نیاز دارد.
ComponentsDiskSpaceMBLabel=گزینش کنونی به حداقل [mb] مگابایت فضای دیسک نیاز دارد.

; *** "Select Additional Tasks" wizard page
WizardSelectTasks=گزینش کارهای دیگر
SelectTasksDesc=کدام کارهای دیگر باید انجام شود؟
SelectTasksLabel2=کارهای دیگر که تمایل دارید نصب کننده در هنگام نصب [name] انجام دهد را برگزیده، سپس بر روی پیش کلیک کنید.

; *** "Select Start Menu Folder" wizard page
WizardSelectProgramGroup=گزینش پوشه فهرست آغاز
SelectStartMenuFolderDesc=نصب کننده در کجا باید میانبر های برنامه را قرار دهد؟
SelectStartMenuFolderLabel3=نصب کننده میانبر های برنامه را در پوشه زیر در فهرست آغاز خواهد ساخت.
SelectStartMenuFolderBrowseLabel=برای ادامه، بر روی پیش کلیک کنید. اگر مایل به گزینش پوشه دیگر هستید، بر روی گزینش کلیک کنید.
MustEnterGroupName=شما باید یک نام پوشه را وارد کنید.
GroupNameTooLong=نام پوشه یا راه بسیار طولانی است.
InvalidGroupName=نام پوشه درست نیست.
BadGroupName=نام پوشه نمی‌تواند حاوی هر یک از نویسه های زیر باشد:%n%n%1
NoProgramGroupCheck2=پوشه‌ای در فهرست آغاز ساخت &نشود

; *** "Ready to Install" wizard page
WizardReady=آماده نصب
ReadyLabel1=نصب کننده اکنون آماده شروع نصب [name] بر روی رایانه شماست.
ReadyLabel2a=برای ادامه نصب بر روی نصب کلیک کنید، و یا اگر تمایل به بازبینی یا تغییر تنظیمات دارید بر روی پس کلیک کنید.
ReadyLabel2b=برای ادامه نصب بر روی نصب کلیک کنید.
ReadyMemoUserInfo=آگاهی کاربر:
ReadyMemoDir=محل مقصد:
ReadyMemoType=گونه نصب:
ReadyMemoComponents=بخش‌های برگزیده:
ReadyMemoGroup=پوشه فهرست آغاز:
ReadyMemoTasks=کارهای دیگر:

; *** TDownloadWizardPage wizard page and DownloadTemporaryFile
DownloadingLabel2=در حال بارگیری پرونده ها...
ButtonStopDownload=&توقف بارگیری
StopDownload=آیا مطمئن هستید که می‌خواهید بارگیری را متوقف کنید؟
ErrorDownloadAborted=بارگیری متوقف شد
ErrorDownloadFailed=بارگیری ناکام: %1 %2
ErrorDownloadSizeFailed=دریافت اندازه ناکام: %1 %2
ErrorProgress=پیشرفت نادرست: %1 از %2
ErrorFileSize=اندازه پرونده نادرست: مورد انتظار %1، پیدا شده %2

; *** TExtractionWizardPage wizard page and ExtractArchive
ExtractingLabel=در حال استخراج پرونده ها...
ButtonStopExtraction=&توقف استخراج
StopExtraction=آیا مطمئن هستید که می‌خواهید استخراج را متوقف کنید؟
ErrorExtractionAborted=استخراج متوقف شد
ErrorExtractionFailed=استخراج ناکام: %1

; *** Archive extraction failure details
ArchiveIncorrectPassword=گذرواژه نادرست است
ArchiveIsCorrupted=پرونده فشرده آسیب دیده است
ArchiveUnsupportedFormat=قالب پرونده فشرده پشتیبانی نمی‌شود

; *** "Preparing to Install" wizard page
WizardPreparing=در حال آماده سازی برای نصب
PreparingDesc=نصب کننده در حال آماده سازی برای نصب [name] بر روی رایانه شماست.
PreviousInstallNotCompleted=نصب/حذف برنامه قبلی به پایان نرسیده است. شما باید رایانه خود را برای پایان آن کار نصب دوباره راه‌اندازی کنید.%n%nپس از راه‌اندازی مجدد رایانه خود، نصب کننده را دوباره برای پایان کار نصب [name] اجرا کنید.
CannotContinue=نصب کننده قادر به ادامه نیست. لطفاً برای بیرون رفتن بر روی بازگشت کلیک کنید.
ApplicationsFound=برنامه های زیر در حال به‌کارگیری پرونده هایی هستند که نیازمند به‌روزرسانی توسط نصب کننده هستند. پیشنهاد می‌شود به نصب کننده اجازه دهید تا این برنامه ها به صورت خودکار بسته شوند.
ApplicationsFound2=برنامه های زیر در حال به‌کارگیری پرونده هایی هستند که نیازمند به‌روزرسانی توسط نصب کننده هستند. پیشنهاد می‌شود به نصب کننده اجازه دهید تا این برنامه ها به صورت خودکار بسته شوند. پس از پایان نصب، نصب کننده کوشش می‌کند تا این برنامه ها را دوباره اجرا کند.
CloseApplications=بستن &خودکار برنامه ها
DontCloseApplications=برنامه ها بسته &نشوند
ErrorCloseApplications=نصب کننده قادر به بستن خودکار تمام برنامه ها نبود. پیشنهاد می‌شود تمام برنامه هایی که از پرونده هایی که نیازمند به‌روزرسانی توسط نصب کننده هستند به کار می‌برند را قبل از ادامه ببندید.
PrepareToInstallNeedsRestart=نصب کننده باید رایانه شما را دوباره راه‌اندازی کند. پس از راه‌اندازی مجدد رایانه شما، نصب کننده را برای پایان کار نصب [name] دوباره اجرا کنید.%n%nآیا هم اکنون مایل به راه‌اندازی مجدد هستید؟

; *** "Installing" wizard page
WizardInstalling=در حال نصب
InstallingLabel=لطفاً تا زمانی که نصب کننده [name] را بر روی رایانه شما نصب می‌کند، صبر کنید.

; *** "Setup Completed" wizard page
FinishedHeadingLabel=در حال به پایان رساندن ویزارد نصب کننده [name]
FinishedLabelNoIcons=نصب کننده، کار نصب [name] را بر روی رایانه شما به پایان رساند.
FinishedLabel=نصب کننده، کار نصب [name] را بر روی رایانه شما به پایان رساند. برنامه می‌تواند با گزینش میانبر های نصب شده اجرا شود.
ClickFinish=برای بیرون رفتن از نصب کننده بر روی پایان کلیک کنید.
FinishedRestartLabel=برای پایان کار نصب [name]، نصب کننده باید رایانه شما را دوباره راه‌اندازی کند. آیا هم اکنون مایل به راه‌اندازی مجدد هستید؟
FinishedRestartMessage=برای پایان کار نصب [name]، نصب کننده باید رایانه شما را دوباره راه‌اندازی کند.%n%nآیا هم اکنون مایل به راه‌اندازی مجدد هستید؟
ShowReadmeCheck=بله، مایل به دیدن پرونده README هستم
YesRadio=&بله، هم اکنون رایانه دوباره راه‌اندازی شود
NoRadio=&خیر، سپس خودم رایانه را دوباره راه‌اندازی خواهم کرد
; used for example as 'Run MyProg.exe'
RunEntryExec=اجرای %1
; used for example as 'View Readme.txt'
RunEntryShellExec=دیدن %1

; *** "Setup Needs the Next Disk" stuff
ChangeDiskTitle=نصب کننده به دیسک بعدی نیاز دارد
SelectDiskLabel2=لطفاً دیسک %1 را وارد کرده و بر روی باشه کلیک کنید.%n%nدر صورتی که پرونده های روی این دیسک در پوشه‌ای غیر از پوشه نمایش داده شده زیر قابل پیدا شدن است، راه درست را وارد کرده و یا بر روی گزینش کلیک کنید.
PathLabel=&راه:
FileNotInDir2=پرونده "%1" در راه "%2" پیدا نشد. لطفاً دیسک درست را وارد کرده و یا یک پوشه دیگر را برگزینید.
SelectDirectoryLabel=لطفاً محل دیسک بعدی را تعیین کنید.

; *** Installation phase messages
SetupAborted=نصب کننده به پایان نرسید.%n%nلطفاً دشواری را از میان بردارید و سپس نصب کننده را دوباره اجرا کنید.
AbortRetryIgnoreSelectAction=گزینش کار
AbortRetryIgnoreRetry=&کوشش دوباره
AbortRetryIgnoreIgnore=&نادیده گرفتن نادرستی و ادامه
AbortRetryIgnoreCancel=بازگشت از کار نصب
RetryCancelSelectAction=گزینش کار
RetryCancelRetry=&کوشش دوباره
RetryCancelCancel=بازگشت

; *** Installation status messages
StatusClosingApplications=در حال بستن برنامه ها...
StatusCreateDirs=در حال ساخت پوشه ها...
StatusExtractFiles=در حال استخراج پرونده ها...
StatusDownloadFiles=در حال بارگیری پرونده ها...
StatusCreateIcons=در حال ساخت میانبر ها...
StatusCreateIniEntries=در حال ساخت ورودی های INI...
StatusCreateRegistryEntries=در حال ساخت ورودی های ریجستری...
StatusRegisterFiles=در حال ثبت پرونده ها...
StatusSavingUninstall=در حال ذخیره آگاهی حذف کننده...
StatusRunProgram=در حال پایان نصب...
StatusRestartingApplications=در حال راه‌اندازی مجدد برنامه ها...
StatusRollback=در حال بازگردانی تغییرات...

; *** Misc. errors
ErrorInternal2=نادرستی داخلی: %1
ErrorFunctionFailedNoCode=%1 ناکام
ErrorFunctionFailed=%1 ناکام؛ کد %2
ErrorFunctionFailedWithMessage=%1 ناکام؛ کد %2.%n%3
ErrorExecutingProgram=نادرستی در اجرای پرونده:%n%1

; *** Registry errors
ErrorRegOpenKey=نادرستی در باز کردن کلید ریجستری:%n%1\%2
ErrorRegCreateKey=نادرستی در ساخت کلید ریجستری:%n%1\%2
ErrorRegWriteKey=نادرستی در نوشتن در کلید ریجستری:%n%1\%2

; *** INI errors
ErrorIniEntry=نادرستی در ساخت ورودی INI در پرونده "%1".

; *** File copying errors
FileAbortRetryIgnoreSkipNotRecommended=&پرش از این پرونده (پیشنهاد نمی‌شود)
FileAbortRetryIgnoreIgnoreNotRecommended=&نادیده گرفتن نادرستی و ادامه (پیشنهاد نمی‌شود)
SourceIsCorrupted=پرونده سرچشمه آسیب دیده است
SourceDoesntExist=پرونده سرچشمه "%1" پیدا نشد
SourceVerificationFailed=درستی‌آزمایی پرونده سرچشمه ناکام: %1
VerificationSignatureDoesntExist=پرونده امضاء "%1" پیدا نشد
VerificationSignatureInvalid=پرونده امضاء "%1" نادرست است
VerificationKeyNotFound=پرونده امضاء "%1" از کلیدی ناشناخته به کار می‌برد
VerificationFileNameIncorrect=نام پرونده نادرست است
VerificationFileTagIncorrect=برچسب پرونده نادرست است
VerificationFileSizeIncorrect=اندازه پرونده نادرست است
VerificationFileHashIncorrect=هش پرونده نادرست است
ExistingFileReadOnly2=پرونده کنونی به دلیل فقط-خواندنی بودن قابل جایگزینی نیست.
ExistingFileReadOnlyRetry=&حذف ویژگی فقط-خواندنی و کوشش دوباره
ExistingFileReadOnlyKeepExisting=&نگه‌داشتن پرونده کنونی
ErrorReadingExistingDest=در هنگام کوشش برای خواندن پرونده کنونی نادرستی رخ داده است:
FileExistsSelectAction=گزینش کار
FileExists2=پرونده از قبل هست.
FileExistsOverwriteExisting=&بازنویسی پرونده کنونی
FileExistsKeepExisting=&نگه‌داشتن پرونده کنونی
FileExistsOverwriteOrKeepAll=&این کار برای برخورد های بعدی نیز انجام شود
ExistingFileNewerSelectAction=گزینش کار
ExistingFileNewer2=پرونده کنونی از پرونده‌ای که نصب کننده در کوشش برای نصب آن است نوتر است.
ExistingFileNewerOverwriteExisting=&بازنویسی پرونده کنونی
ExistingFileNewerKeepExisting=&نگه‌داشتن پرونده کنونی (پیشنهاد می‌شود)
ExistingFileNewerOverwriteOrKeepAll=&این کار برای برخورد های بعدی نیز انجام شود
ErrorChangingAttr=در هنگام کوشش برای تغییر ویژگی پرونده کنونی نادرستی رخ داده است:
ErrorCreatingTemp=در هنگام کوشش برای ساخت یک پرونده در پوشه مقصد نادرستی رخ داده است:
ErrorReadingSource=در هنگام کوشش برای خواندن پرونده سرچشمه نادرستی رخ داده است:
ErrorCopying=در هنگام کوشش برای رونوشت‌برداری از پرونده نادرستی رخ داده است:
ErrorDownloading=در هنگام کوشش برای بارگیری پرونده نادرستی رخ داده است:
ErrorExtracting=در هنگام کوشش برای استخراج پرونده فشرده نادرستی رخ داده است:
ErrorReplacingExistingFile=در هنگام کوشش برای جایگزینی پرونده کنونی نادرستی رخ داده است:
ErrorRestartReplace=RestartReplace ناکام بود:
ErrorRenamingTemp=در هنگام کوشش برای تغییر نام یک پرونده در پوشه مقصد نادرستی رخ داده است:
ErrorRegisterServer=قادر به ثبت DLL/OCX نبود: %1
ErrorRegSvr32Failed=RegSvr32 با کد خروج %1 ناکام بود
ErrorRegisterTypeLib=قادر به ثبت کتابخانه گونه نبود: %1

; *** Uninstall display name markings
; used for example as 'My Program (32-bit)'
UninstallDisplayNameMark=%1 (%2)
; used for example as 'My Program (32-bit, All users)'
UninstallDisplayNameMarks=%1 (%2، %3)
UninstallDisplayNameMark32Bit=32-بیت
UninstallDisplayNameMark64Bit=64-بیت
UninstallDisplayNameMarkAllUsers=تمامی کاربران
UninstallDisplayNameMarkCurrentUser=کاربر فعلی

; *** Post-installation errors
ErrorOpeningReadme=در هنگام کوشش برای باز کردن پرونده README نادرستی رخ داده است.
ErrorRestartingComputer=نصب کننده قادر به راه‌اندازی مجدد رایانه نبود. لطفاً این کار را با دست انجام دهید.

; *** Uninstaller messages
UninstallNotFound=پرونده "%1" پیدا نشد. حذف شدنی نیست.
UninstallOpenError=باز کردن پرونده "%1" شدنی نیست. حذف شدنی نیست
UninstallUnsupportedVer=پرونده گزارش حذف "%1" در قالبی قرار دارد که توسط این ویرایش از حذف کننده قابل شناسایی نیست. حذف شدنی نیست
UninstallUnknownEntry=با یک ورودی ناشناخته (%1) در پرونده گزارش حذف مواجه شده است
ConfirmUninstall=آیا از حذف کامل %1 و همه بخش‌های آن باور دارید؟
UninstallOnlyOnWin64=این برنامه نصب شده تنها در ویندوز 64-بیت قابل حذف است.
OnlyAdminCanUninstall=این برنامه نصب شده تنها توسط یک کاربر دارای دسترسی مدیر قابل حذف است.
UninstallStatusLabel=لطفاً تا زمان حذف %1 از رایانه شما صبر کنید.
UninstalledAll=%1 با موفقیت از روی رایانه شما حذف شد.
UninstalledMost=حذف %1 به پایان رسید.%n%nبرخی از بخش‌ها را نمی‌توان حذف کرد. این موارد را هم می‌توانید با دست حذف کنید.
UninstalledAndNeedsRestart=برای پایان حذف %1 رایانه شما باید دوباره راه‌اندازی شود.%n%nآیا مایل هستید هم اکنون دوباره راه‌اندازی شود؟
UninstallDataCorrupted=پرونده "%1" آسیب دیده است. حذف شدنی نیست

; *** Uninstallation phase messages
ConfirmDeleteSharedFileTitle=حذف پرونده هم‌رسانده؟
ConfirmDeleteSharedFile2=سامانه نشان می‌دهد که پرونده هم‌رسانده زیر توسط هیچ برنامه دیگری در حال به‌کارگیری نیست. آیا مایل هستید که حذف کننده این پرونده هم‌رسانده را حذف کند؟%n%nاگر برنامه‌هایی هنوز این پرونده را به کار می‌برند، با حذف این پرونده این برنامه‌ها شاید به درستی کار نکنند. اگر مطمئن نیستید، خیر را برگزینید. نگه‌داشتن پرونده بر روی سامانه شما هیچ آسیبی نمی‌رساند.
SharedFileNameLabel=نام پرونده:
SharedFileLocationLabel=محل:
WizardUninstalling=وضعیت حذف
StatusUninstalling=در حال حذف %1...

; *** Shutdown block reasons
ShutdownBlockReasonInstallingApp=در حال نصب %1.
ShutdownBlockReasonUninstallingApp=در حال حذف %1.

; The custom messages below aren't used by Setup itself, but if you make
; use of them in your scripts, you'll want to translate them.

[CustomMessages]

NameAndVersion=%1 ویرایش %2
AdditionalIcons=میانبر های دیگر:
CreateDesktopIcon=ساخت &میانبر روی دسکتاپ
CreateQuickLaunchIcon=ساخت یک میانبر اجرای &سریع
ProgramOnTheWeb=%1 بر روی تارنما
UninstallProgram=حذف %1
LaunchProgram=اجرای %1
AssocFileExtension=&اختصاص دادن %1 به پسوند پرونده %2
AssocingFileExtension=در حال اختصاص %1 به پسوند پرونده %2...
AutoStartProgramGroupDescription=آغاز به کار:
AutoStartProgram=شروع خودکار %1
AddonHostProgramNotFound=%1 در پوشه برگزیده یافت نشد.%n%nآیا به هر حال مایل به ادامه هستید؟