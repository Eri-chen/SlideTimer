# 参与贡献

感谢关注 SlideTimer。本项目为 Windows x64 单文件演示计时器，按 GPL-3.0 发布。

## 开发环境

- Visual Studio 2022 BuildTools / Community（MSVC 14.44+，Windows SDK 10.0.26100+）
- 在仓库根目录运行 `build.bat`：自动编译 `SlideTimer.exe`，并运行 `timer_tests`、`state_tests`、`ui_probe_v2`
- `ui_probe_v2.exe` 通过模拟点击操作真实窗口，运行时请保持前台无遮挡；偶发失败先单独重跑一次

## 提交前检查

1. `settings.ini` 默认位于 EXE 同目录（目录不可写时回退 `%APPDATA%\SlideTimer\settings.ini`），键名、格式、默认值与 clamp 范围保持兼容；`[Settings]` 与 `[CustomSchemeN]` 共用 `AppearanceFields()`。
2. 渲染缓存签名必须覆盖所有影响像素的因子（文本、闪烁、超时、宽高、外观版本），否则改外观不会刷新。
3. 内置「功能介绍」页的版权文案必须与 GPL-3.0 一致。
4. 仅支持 Windows x64，不引入第三方 DLL 依赖。

## 问题反馈与建议

优先使用 Issue 模板，并附上 Windows 版本、显示缩放与多屏环境信息。请不要粘贴本机路径或个人信息。

## 许可

提交即表示同意按 GPL-3.0 发布你的贡献。
