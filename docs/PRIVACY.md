# SlideTimer 隐私声明 / Privacy Policy

**生效日期：2026 年 12 月 29 日** ｜ Effective date: December 29, 2026

---

## 中文

SlideTimer 是一款仅在本地运行的 Windows x64 演示计时器。SlideTimer 不连接互联网，不设置账户，不包含广告、遥测、崩溃上报或任何第三方 SDK，也不会向开发者或任何第三方传输数据。

### 本地读取与处理的信息

为实现「放映自动开始计时」，SlideTimer 在运行时读取以下信息，且全部仅在本机内存中临时使用：

| 信息 | 用途 | 存储方式与期限 |
|---|---|---|
| 前台窗口的类名、尺寸与标题 | 判断当前是否进入全屏放映，并区分不同文档 | 仅内存，程序退出即清除；不写入文件 |
| 前台进程的可执行文件路径 | 与窗口标题组合，识别同一份全屏文档以支持误退恢复 | 仅内存，程序退出即清除；不写入文件 |
| PowerPoint 当前放映的演示文稿路径、放映状态、幻灯片序号与总数（通过系统 COM 接口读取） | 自动开始 / 归零计时，并判断是否为同一份演示文稿 | 仅内存，程序退出即清除；不写入文件 |

### 本地保存的配置

SlideTimer 将用户设置的计时时长、提醒、热键、外观配色与命名方案保存在本机 EXE 同目录的 `settings.ini`，方便用户随程序一起拷贝迁移。若 EXE 所在目录不可写，配置会保存在 `%APPDATA%\SlideTimer\settings.ini`。旧版保存在 `%APPDATA%\SlideTimer\settings.ini` 的配置会在首次运行时自动复制到 EXE 同目录，旧文件保留作备份。这些文件只保存在用户自己的设备上，不上传、不共享。用户可以随时删除配置文件以清除全部配置（程序下次启动时会重新生成默认配置）。

### 用户控制与数据删除

SlideTimer 不提供云端账户或云端数据，因此不存在线上数据删除流程。用户卸载应用即可停止全部本地读取；删除 EXE 同目录的 `settings.ini`（或回退路径下的 `%APPDATA%\SlideTimer\settings.ini`、迁移前保留的旧备份）即可清除全部本地配置。

### 共享、保留与儿童隐私

SlideTimer 不与任何第三方共享信息，不保留操作日志，也不收集年龄或身份信息。SlideTimer 不面向儿童，且因不传输任何数据，不存在儿童个人信息被收集或共享的情形。

### 声明更新

SlideTimer 的功能变更如涉及数据处理方式，本声明将在项目仓库同步更新：https://github.com/Eri-chen/SlideTimer

### 联系

关于本声明的疑问，请通过项目仓库的 Issues 提出：https://github.com/Eri-chen/SlideTimer/issues

---

## English

SlideTimer is a Windows x64 presentation timer that runs entirely on the local device. SlideTimer does not connect to the internet, does not require an account, and contains no advertising, telemetry, crash reporting, or third-party SDKs. SlideTimer does not transmit data to the developer or to any third party.

### Information processed locally

To automatically start timing when a presentation begins, SlideTimer reads the following information at runtime. All of it is used temporarily in local memory only:

| Information | Purpose | Storage and retention |
|---|---|---|
| Class name, bounds, and title of the foreground window | Detect fullscreen presentation mode and distinguish documents | Memory only; cleared when the app exits; never written to disk |
| Executable path of the foreground process | Combined with the window title to recognize the same document for accidental-exit recovery | Memory only; cleared when the app exits; never written to disk |
| PowerPoint presentation path, slideshow state, slide position, and slide count (read via system COM) | Start or reset the timer automatically and recognize the same presentation | Memory only; cleared when the app exits; never written to disk |

### Local settings

SlideTimer stores user-configured duration, alerts, hotkeys, appearance, and named schemes in `settings.ini` next to the executable on the user's own device, so the settings can travel with the app. If that folder is not writable, the file is stored in `%APPDATA%\SlideTimer\settings.ini` instead. Settings from an older version in `%APPDATA%\SlideTimer\settings.ini` are copied to the executable folder on first run, with the old file kept as a backup. These files are never uploaded or shared. Users may delete the settings file at any time to clear all settings; default settings are recreated on the next launch.

### User control and deletion

SlideTimer has no online account or cloud storage, so there is no online data deletion process. Uninstalling the app stops all local reading; deleting `settings.ini` next to the executable (or the fallback `%APPDATA%\SlideTimer\settings.ini` and the preserved legacy backup) removes all local settings.

### Sharing, retention, and children's privacy

SlideTimer shares no information with third parties, keeps no activity logs, and collects no age or identity information. SlideTimer is not directed at children, and because it transmits no data, no children's personal information is collected or shared.

### Changes

If a future change affects how data is handled, this policy will be updated in the project repository: https://github.com/Eri-chen/SlideTimer

### Contact

For questions about this policy, please open an issue in the project repository: https://github.com/Eri-chen/SlideTimer/issues
