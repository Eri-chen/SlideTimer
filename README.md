# SlideTimer —— 演示计时助手

**答辩 / 授课 / 会议时，PPT 一放映就自动倒计时、播完立即归零；约 208 KB 单文件、免安装、静止 CPU ≈0。仅支持 Windows x64（实测 Windows 11 64 位）。**

[![GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue.svg)](LICENSE)
[![Windows x64](https://img.shields.io/badge/platform-Windows%20x64-0078D4.svg)](#支持的系统)
[![Latest Release](https://img.shields.io/github/v/release/Eri-chen/SlideTimer?label=release)](https://github.com/Eri-chen/SlideTimer/releases/latest)

## 下载

- **免安装单文件**：[SlideTimer.exe](https://github.com/Eri-chen/SlideTimer/releases/latest/download/SlideTimer.exe)（约 208 KB，仅 9 个系统 DLL）
- **哈希校验**：[SHA256SUMS.txt](https://github.com/Eri-chen/SlideTimer/releases/latest/download/SHA256SUMS.txt)；在 PowerShell 中运行 `Get-FileHash .\SlideTimer.exe -Algorithm SHA256` 比对
- 个性化配置 `settings.ini` 保存在 EXE 同目录，随程序一起拷贝即可跨系统迁移；若 EXE 所在目录不可写（如受保护目录），自动回退到 `%APPDATA%\SlideTimer\settings.ini`
- 旧版 `%APPDATA%\SlideTimer\settings.ini` 会在首次运行时自动复制迁移到 EXE 同目录，旧文件保留作备份；删除 EXE 与同目录 `settings.ini` 即完成卸载

![SlideTimer 演示：自动计时、五套场景配色、自定义与命名方案](docs/demo.gif)

## 支持的系统

| 项目 | 说明 |
|---|---|
| **已测试** | **Windows 11 专业版 64 位（build 22621）**，本机实测 |
| **理论可运行** | Windows 10 / 11 x64（Win32 + GDI+ + 分层窗口 + COM，需桌面版 Office 才有 PowerPoint 放映联动） |
| **未测试 / 不支持** | **macOS、Linux、Windows ARM、Wine / 兼容层均未测试，不提供跨平台支持**；32 位 Windows 未构建 |

程序使用 Win32 API、GDI+ 32bpp 分层窗口与 PowerPoint COM 自动化，属于 Windows 专属实现，无法直接移植到 macOS/Linux。

## 特性

1. **单文件运行**：零第三方依赖，仅调用 9 个 Windows 系统 DLL；个性化配置 `settings.ini` 与 EXE 同目录，拷走程序即带走配置。
2. **精准计时**：倒计时 / 正计时，暂停 / 重置，超时显示 `+mm:ss`；两级提前提醒（闪烁文本/背景 + 提示音）。
3. **自动联动**：PowerPoint 放映自动开始、播完立即归零；其余全屏应用（HTML / PDF / WPS 等）按「前台窗口铺满显示器」自动触发，排除桌面外壳与自身窗口。
4. **宽限与恢复**：计时启动宽限、误退恢复后接续计时均可配置。
5. **外观方案**：内置「工作学习---凝碧」「庆典促销---流丹」「商务办公---天朗」「深夜专注---玄渊」「日常提醒---素映」5 套场景配色，支持自定义与命名方案（另存/删除/一键切换）。
6. **显示与操作**：位置可自由拖动；扩展屏同步镜像；背景与文字透明度独立可调；支持全局热键 F5–F9 与右键菜单。

## 性能

| 指标 | 数值 |
|---|---|
| 可执行文件体积 | 约 208 KB |
| 外部 DLL 依赖 | 仅 9 个系统 DLL |
| 静止/计时 CPU 占用 | ≈0（渲染签名缓存，内容未变时不重建 DIB、不提交分层窗） |
| 冷启动 | 约 31 ms |

## 构建

需要 Visual Studio 2022 BuildTools / Community（MSVC 14.44+，Windows SDK 10.0.26100+）：

```bat
build.bat
```

或手动编译（关键参数：`/utf-8 /DUNICODE /D_UNICODE /std:c++17 /O2 /MT`）：

```bat
cl /std:c++17 /utf-8 /DUNICODE /D_UNICODE /W4 /O2 /MT /EHsc src\SlideTimer.cpp /Fe:SlideTimer.exe /link /OPT:REF /OPT:ICF
```

## 测试

```bat
cl /std:c++17 /utf-8 /DUNICODE /D_UNICODE /O2 /MT /EHsc tests\timer_tests.cpp /Fe:timer_tests.exe
cl /std:c++17 /utf-8 /DUNICODE /D_UNICODE /O2 /MT /EHsc tests\state_tests.cpp /Fe:state_tests.exe
timer_tests.exe
state_tests.exe
ui_probe_v2.exe
```

`state_tests.cpp` 直接包含 `src/SlideTimer.cpp`（15 项放映状态机断言）；`ui_probe_v2.exe` 为运行时 UI 探针，需在仓库根目录运行并已生成 `SlideTimer.exe`。

## 许可证

Copyright © 2026 chenm

本软件为自由软件，依据 [GNU General Public License 第 3 版（GPL-3.0）](LICENSE) 发布：允许自由使用、研究、修改与再分发，允许商业使用；修改后分发须同样以 GPL-3.0 开源并保留版权及许可证声明。

本软件按「现状」提供，不附带任何明示或默示担保。

---

## English

A minimal, portable, single-file **Windows-only** presentation timer (tested on Windows 11 x64, build 22621; macOS / Linux / ARM are untested and unsupported). Auto-starts on PowerPoint / WPS / PDF / HTML fullscreen playback and resets when the show ends. ~208 KB, 9 system DLLs only, near-zero idle CPU. Released under **GPL-3.0** (Copyright © 2026 chenm).

[Download latest release](https://github.com/Eri-chen/SlideTimer/releases/latest) · [SHA256SUMS.txt](https://github.com/Eri-chen/SlideTimer/releases/latest/download/SHA256SUMS.txt)
