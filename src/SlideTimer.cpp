// SlideTimer v2 —— 与 SlideTimer.cpp 行为完全一致的重构版（INI/控件表驱动 + 渲染签名缓存 + 惰性提示音）
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <objbase.h>
#include <oaidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <deque>
#include <mutex>
#include <string>
#include <vector>
#ifndef GET_X_LPARAM
#define GET_X_LPARAM(lp) (static_cast<int>(static_cast<short>(LOWORD(lp))))
#define GET_Y_LPARAM(lp) (static_cast<int>(static_cast<short>(HIWORD(lp))))
#endif
#include "PreciseTimer.h"
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "gdiplus.lib")
using namespace Gdiplus;
using slidetime::Mode;
using slidetime::PreciseTimer;
static const wchar_t* kMainClass = L"SlideTimerMain";
static const wchar_t* kSettingsClass = L"SlideTimerSettings";
static const wchar_t* kPageClass = L"SlideTimerPage";
static const wchar_t* kNameClass = L"SlideTimerNameDlg";
static const wchar_t* kIniName = L"\\settings.ini";
static const wchar_t* kAboutText = L"SlideTimer —— 演示计时助手\r\n\r\n功能介绍\r\n"
    L"1. 单文件运行：零第三方依赖，占用资源极少，用户个性化配置 settings.ini 保存在 EXE 同目录，可随程序一起拷贝迁移。\r\n"
    L"2. 精准计时：倒计时 / 正计时，暂停 / 重置，超时显示 +mm:ss；两级提前提醒（闪烁文本/背景 + 提示音）。\r\n"
    L"3. 自动联动：PowerPoint 放映自动开始、播完立即归零；其余全屏应用（HTML / PDF / WPS 等）按「前台窗口铺满显示器」自动触发，排除桌面外壳与自身窗口。\r\n"
    L"4. 宽限与恢复：计时启动宽限、误退恢复后接续计时均可配置。\r\n5. 外观方案：内置「工作学习---凝碧」「庆典促销---流丹」「商务办公---天朗」「深夜专注---玄渊」「日常提醒---素映」，支持命名方案与自定义配置。\r\n"
    L"6. 显示与操作：位置可自由拖动；扩展屏同步镜像；支持全局热键 F5–F9 与右键菜单。\r\n\r\n版权声明\r\n"
    L"版权所有 © 2026 chenm。\r\n"
    L"本软件为自由软件，依据 GNU General Public License 第 3 版（GPL-3.0）发布：允许自由使用、研究、修改与再分发，允许商业使用；"
    L"修改后分发须同样以 GPL-3.0 开源并保留版权及许可证声明。\r\n"
    L"完整许可证见项目仓库 LICENSE 文件或 https://www.gnu.org/licenses/gpl-3.0.html 。\r\n"
    L"免责声明：本软件按「现状」提供，不附带任何明示或默示担保；因使用或无法使用本软件产生的任何损失，作者不承担责任。\r\n";
static const UINT WM_APP_FS_STATE = WM_APP + 1;
static const int kPpSlideShowRunning = 1, kPpSlideShowDone = 5;
struct DetectEvent {  // 检测线程 -> UI 线程的一次状态事件
    bool fs = false, pptDone = false;
    int slidePos = 0, slideCount = 0;
    std::wstring id;
};
enum {
    ID_TIMER_UI = 1, IDM_TOGGLE = 4001, IDM_RESET, IDM_SETTINGS, IDM_EXIT, IDM_MODE, IDM_MIRROR,
    IDC_DURATION = 1001, IDC_PROMPT1, IDC_PROMPT2, IDC_BLINK_SHOW, IDC_BLINK_HIDE,
    IDC_GRACE_SEC, IDC_FALSE_EXIT_SEC, IDC_CHK_PROMPT1, IDC_CHK_PROMPT2, IDC_CHK_SOUND,
    IDC_CHK_BLINK_TEXT, IDC_CHK_BLINK_BG,
    IDC_CMB_SCHEME = 1050, IDC_CMB_SHAPE, IDC_CHK_FIXEDWIN, IDC_WIN_W, IDC_WIN_H,
    IDC_CHK_FIXEDFONT, IDC_BTN_FONT, IDC_SLIDER_BG, IDC_SLIDER_TEXT, IDC_LBL_BG, IDC_LBL_TEXT,
    IDC_COL_FONT, IDC_COL_OVERTIME, IDC_COL_BLINK_BG, IDC_COL_BG, IDC_COL_OVERTIME_BG,
    IDC_BTN_SCHEME_SAVE, IDC_BTN_SCHEME_DEL,
    IDC_BTN_SAVE = 1090, IDC_BTN_CANCEL, IDC_ABOUT_TEXT = 2005
};
static const COLORREF kDefaultFontColor = RGB(0xFF, 0xFF, 0xFF), kDefaultBgColor = RGB(0x1E, 0x2A, 0x38);
static const COLORREF kDefaultOvertimeFont = RGB(255, 224, 178), kDefaultOvertimeBg = RGB(230, 126, 34);
static const COLORREF kDefaultBlinkBg = RGB(46, 204, 113);
static const int kDefaultBgOpacity = 80;
// 内置配色方案：背景色与数字色按场景指定；超时/闪烁色沿用统一默认色
struct BuiltinPalette { const wchar_t* name; COLORREF bgColor; COLORREF fontColor; };
static const BuiltinPalette kBuiltinPalettes[] = {
    {L"工作学习---凝碧", RGB(0x1E, 0x2A, 0x38), RGB(0xFF, 0xFF, 0xFF)},
    {L"庆典促销---流丹", RGB(0xC6, 0x28, 0x28), RGB(0xD4, 0xAF, 0x37)},
    {L"商务办公---天朗", RGB(0x3B, 0x7E, 0xA1), RGB(0xFF, 0xFF, 0xFF)},
    {L"深夜专注---玄渊", RGB(0x0F, 0x3D, 0x63), RGB(0xFF, 0xFF, 0xFF)},
    {L"日常提醒---素映", RGB(0xF0, 0xF0, 0xF0), RGB(0xD9, 0x1E, 0x18)},
};
static const int kBuiltinCount = sizeof(kBuiltinPalettes) / sizeof(kBuiltinPalettes[0]);
static const int kCustomSchemeValue = kBuiltinCount;  // AppearanceScheme 中「自定义配置」的取值
struct Appearance {  // Config 与命名方案共用的外观参数集合
    COLORREF fontColor = kDefaultFontColor, overtimeFont = kDefaultOvertimeFont;
    COLORREF blinkBg = kDefaultBlinkBg, bgColor = kDefaultBgColor, overtimeBg = kDefaultOvertimeBg;
    int shape = 1, bgOpacity = kDefaultBgOpacity, textOpacity = 100;  // shape: 0矩形 1圆角中 2圆角大
    bool fixedWindow = true;
    int winWidth = 181, winHeight = 80;
    bool fixedFont = false;
    std::wstring fontFace = L"Arial";
    int fontSize = 42, fontWeight = FW_BOLD;  // 默认 Arial Bold 42pt
};
struct Config {
    int durationSec = 900, mode = 0, prompt1Sec = 300, prompt2Sec = 60;
    bool prompt1Enabled = true, prompt2Enabled = true, blinkText = true, blinkBackground = false;
    int blinkShowMs = 500, blinkHideMs = 500;
    bool playSound = true;
    int hotkeyStart = VK_F5, hotkeyReset = VK_F6, hotkeyMode = VK_F7;
    int hotkeyMirror = VK_F8, hotkeySettings = VK_F9;
    bool autoDetectFullscreen = true;
    int startGraceSec = 0, falseExitGraceSec = 15;  // 启动宽限 / 假退出恢复窗口（秒）
    int scheme = 0, savedSchemeSlot = 0;            // scheme: 0..kBuiltinCount-1 内置方案，kCustomSchemeValue 自定义
    Appearance app;
    bool mirrorOnExtended = true;
    std::wstring iniPath;
};
struct SavedScheme { std::wstring name; Appearance app; };
static Config g_cfg, g_settingsSnapshot;
static std::vector<SavedScheme> g_savedSchemes;
static std::wstring g_schemeNameResult, g_pendingId, g_currentPresentationId, g_suspendedPresentationId;
static bool g_nameDlgDone = false;
static PreciseTimer g_timer;
static HWND g_hwndMain = nullptr, g_hwndMirror = nullptr, g_hwndSettings = nullptr;
static HWND g_tab = nullptr, g_pageBasic = nullptr, g_pageAppearance = nullptr, g_pageAbout = nullptr;
static COLORREF g_custColors[16] = {0};
static LOGFONTW g_editFont = {};
static bool g_fired1 = false, g_fired2 = false, g_firedEnd = false;
static DWORD g_blinkUntil = 0;
static bool g_fullscreenActive = false, g_pendingStart = false;
static DWORD g_fullscreenEndedAt = 0, g_fullscreenStartedAt = 0;
static int g_lastSlidePos = 0, g_lastSlideCount = 0;
static std::mutex g_detectedIdMutex;
static std::deque<DetectEvent> g_detectedQueue;
static HANDLE g_detectThread = nullptr, g_detectStopEvent = nullptr;
static POINT g_dragOffset = {0, 0};
static bool g_dragging = false, g_mirrorMonitorFound = false;
static int g_mirrorX = 0, g_mirrorY = 0, g_uiDpi = 96;
static HINSTANCE g_hInst = nullptr;
static HFONT g_uiFont = nullptr;
static HBRUSH g_uiWhiteBrush = nullptr;
static ULONG_PTR g_gdiplusToken = 0;
static unsigned g_renderVersion = 1;  // 外观变更计数，渲染缓存失效依据
static void InitIcc() {  // Tab + Trackbar 通用控件初始化
    INITCOMMONCONTROLSEX icc = {static_cast<DWORD>(sizeof(icc)), ICC_TAB_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&icc);
}
static LRESULT WhiteStatic(WPARAM wp) {  // 设置页白底深字
    HDC hdc = reinterpret_cast<HDC>(wp);
    SetBkMode(hdc, TRANSPARENT); SetTextColor(hdc, RGB(34, 34, 34));
    return reinterpret_cast<LRESULT>(g_uiWhiteBrush);
}
static int WindowDpi(HWND hwnd) {
    static auto pGetDpi = reinterpret_cast<UINT (WINAPI*)(HWND)>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    static auto pGetSystemDpi = reinterpret_cast<UINT (WINAPI*)()>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForSystem"));
    int dpi = hwnd && pGetDpi ? static_cast<int>(pGetDpi(hwnd))
             : pGetSystemDpi ? static_cast<int>(pGetSystemDpi()) : 0;
    if (dpi <= 0) {
        HDC hdc = GetDC(nullptr);
        dpi = GetDeviceCaps(hdc, LOGPIXELSY);
        ReleaseDC(nullptr, hdc);
    }
    return dpi > 0 ? dpi : 96;
}
static int Ui(int logicalPx) { return MulDiv(logicalPx, g_uiDpi, 96); }
static void RenderClockWindow(HWND hwnd);
static std::vector<BYTE> MakeBeepWav(int freqHz, int durationMs) {
    const int sampleRate = 22050, samples = sampleRate * durationMs / 1000;
    std::vector<BYTE> wav(44 + samples * 2, 0);
    auto put32 = [&](int off, DWORD v) { std::memcpy(&wav[off], &v, 4); };
    auto put16 = [&](int off, WORD v) { std::memcpy(&wav[off], &v, 2); };
    std::memcpy(&wav[0], "RIFF", 4); put32(4, 36 + samples * 2);
    std::memcpy(&wav[8], "WAVE", 4); std::memcpy(&wav[12], "fmt ", 4);
    put32(16, 16); put16(20, 1); put16(22, 1);
    put32(24, sampleRate); put32(28, sampleRate * 2); put16(32, 16); put16(34, 16);
    std::memcpy(&wav[36], "data", 4); put32(40, samples * 2);
    for (int i = 0; i < samples; ++i) {
        double t = static_cast<double>(i) / sampleRate, env = 1.0;
        if (i < 200) env = i / 200.0;
        else if (i > samples - 1000) env = (samples - i) / 1000.0;
        short s = static_cast<short>(12000 * env * std::sin(2.0 * 3.141592653589793 * freqHz * t));
        std::memcpy(&wav[44 + i * 2], &s, 2);
    }
    return wav;
}
static std::vector<BYTE> g_beep;  // 惰性生成：首次触发提醒时才合成
// ---- INI 持久化（表驱动）：[Settings] 与 [CustomSchemeN] 共用同一套字段描述 ----
enum class IniType { Int, Bool, Color, Str };
struct IniField { const wchar_t* key; IniType type; void* ptr; int def; const wchar_t* sdef; int lo, hi; };
static const int kNoClamp = 2147483647;
static void LoadFields(const wchar_t* section, const std::vector<IniField>& fields) {
    wchar_t buf[256];
    for (const IniField& f : fields) switch (f.type) {
    case IniType::Int:
        *static_cast<int*>(f.ptr) = std::max(f.lo, std::min(f.hi, static_cast<int>(
            GetPrivateProfileIntW(section, f.key, f.def, g_cfg.iniPath.c_str()))));
        break;
    case IniType::Bool:
        *static_cast<bool*>(f.ptr) = GetPrivateProfileIntW(section, f.key, f.def, g_cfg.iniPath.c_str()) != 0;
        break;
    case IniType::Color:
        buf[0] = 0;
        GetPrivateProfileStringW(section, f.key, L"", buf, 256, g_cfg.iniPath.c_str());
        *static_cast<COLORREF*>(f.ptr) = buf[0]
            ? static_cast<COLORREF>(std::wcstoul(buf, nullptr, 16) & 0x00FFFFFFul)
            : static_cast<COLORREF>(f.def);
        break;
    case IniType::Str:
        GetPrivateProfileStringW(section, f.key, f.sdef, buf, 256, g_cfg.iniPath.c_str());
        *static_cast<std::wstring*>(f.ptr) = buf;
        break;
    }
}
static void SaveFields(const wchar_t* section, const std::vector<IniField>& fields) {
    wchar_t buf[256];
    for (const IniField& f : fields) {
        const wchar_t* out = buf;
        switch (f.type) {
        case IniType::Int: wsprintfW(buf, L"%d", *static_cast<int*>(f.ptr)); break;
        case IniType::Bool: wcscpy(buf, *static_cast<bool*>(f.ptr) ? L"1" : L"0"); break;
        case IniType::Color:
            wsprintfW(buf, L"%06X", static_cast<unsigned int>(*static_cast<COLORREF*>(f.ptr)) & 0x00FFFFFFu);
            break;
        case IniType::Str: out = static_cast<std::wstring*>(f.ptr)->c_str(); break;
        }
        WritePrivateProfileStringW(section, f.key, out, g_cfg.iniPath.c_str());
    }
}
#define INI_C(k, m, d) {k, IniType::Color, &a.m, d, nullptr, 0, 0}
#define INI_B(k, m, d) {k, IniType::Bool, &a.m, d, nullptr, 0, 0}
#define INI_I(k, m, d, l, h) {k, IniType::Int, &a.m, d, nullptr, l, h}
static std::vector<IniField> AppearanceFields(Appearance& a) {
    return {
        INI_C(L"FontColor", fontColor, kDefaultFontColor), INI_C(L"OvertimeFont", overtimeFont, kDefaultOvertimeFont),
        INI_C(L"BgColor", bgColor, kDefaultBgColor), INI_C(L"OvertimeBg", overtimeBg, kDefaultOvertimeBg),
        INI_C(L"BlinkBg", blinkBg, kDefaultBlinkBg), INI_B(L"FixedWindow", fixedWindow, 1),
        INI_I(L"WinWidth", winWidth, 181, 80, 800), INI_I(L"WinHeight", winHeight, 80, 40, 400),
        INI_B(L"FixedFont", fixedFont, 0), {L"FontFace", IniType::Str, &a.fontFace, 0, L"Arial", 0, 0},
        INI_I(L"FontSize", fontSize, 42, 12, 120), INI_I(L"FontWeight", fontWeight, FW_BOLD, 400, 900),
        INI_I(L"Shape", shape, 1, 0, 2), INI_I(L"BgOpacity", bgOpacity, kDefaultBgOpacity, 0, 100),
        INI_I(L"TextOpacity", textOpacity, 100, 0, 100),
    };
}
static std::vector<IniField> SettingsFields(Config& a) {
    const int NL = -kNoClamp, NH = kNoClamp;
    return {
        INI_I(L"DurationSec", durationSec, 900, 1, NH), INI_I(L"Mode", mode, 0, NL, NH),
        INI_I(L"Prompt1Sec", prompt1Sec, 300, NL, NH), INI_I(L"Prompt2Sec", prompt2Sec, 60, NL, NH),
        INI_B(L"Prompt1Enabled", prompt1Enabled, 1), INI_B(L"Prompt2Enabled", prompt2Enabled, 1),
        INI_B(L"BlinkText", blinkText, 1), INI_B(L"BlinkBackground", blinkBackground, 0),
        INI_I(L"BlinkShowMs", blinkShowMs, 500, NL, NH), INI_I(L"BlinkHideMs", blinkHideMs, 500, NL, NH),
        INI_B(L"PlaySound", playSound, 1), INI_I(L"HotkeyStart", hotkeyStart, VK_F5, NL, NH),
        INI_I(L"HotkeyReset", hotkeyReset, VK_F6, NL, NH), INI_I(L"HotkeyMode", hotkeyMode, VK_F7, NL, NH),
        INI_I(L"HotkeyMirror", hotkeyMirror, VK_F8, NL, NH), INI_I(L"HotkeySettings", hotkeySettings, VK_F9, NL, NH),
        INI_I(L"StartGraceSec", startGraceSec, 0, 0, 30), INI_I(L"FalseExitGraceSec", falseExitGraceSec, 15, 0, 300),
        INI_I(L"AppearanceScheme", scheme, 0, 0, kCustomSchemeValue), INI_I(L"ActiveSavedScheme", savedSchemeSlot, 0, 0, 50),
        INI_B(L"MirrorOnExtended", mirrorOnExtended, 1),
    };
}
#undef INI_C
#undef INI_B
#undef INI_I
static int IniInt(const wchar_t* section, const wchar_t* key, int def) {
    return static_cast<int>(GetPrivateProfileIntW(section, key, def, g_cfg.iniPath.c_str()));
}
static void WriteInt(const wchar_t* key, int val) {
    wchar_t buf[32];
    wsprintfW(buf, L"%d", val);
    WritePrivateProfileStringW(L"Settings", key, buf, g_cfg.iniPath.c_str());
}
static std::wstring SchemeSection(int slot) {
    wchar_t buf[32];
    wsprintfW(buf, L"CustomScheme%d", slot);
    return buf;
}
static void LoadSavedSchemes() {
    g_savedSchemes.clear();
    int count = std::max(0, std::min(50, IniInt(L"Settings", L"CustomSchemeCount", 0)));
    for (int slot = 1; slot <= count; ++slot) {
        std::wstring sec = SchemeSection(slot);
        wchar_t name[256] = {0};
        GetPrivateProfileStringW(sec.c_str(), L"Name", L"", name, 256, g_cfg.iniPath.c_str());
        if (!name[0]) continue;
        SavedScheme s;
        s.name = name;
        LoadFields(sec.c_str(), AppearanceFields(s.app));
        g_savedSchemes.push_back(s);
    }
}
static void SaveSavedSchemes() {
    int oldCount = std::max(0, std::min(50, IniInt(L"Settings", L"CustomSchemeCount", 0)));
    int maxSlot = std::max(oldCount, static_cast<int>(g_savedSchemes.size())) + 1;
    for (int slot = 1; slot <= maxSlot; ++slot)
        WritePrivateProfileStringW(SchemeSection(slot).c_str(), nullptr, nullptr, g_cfg.iniPath.c_str());
    WriteInt(L"CustomSchemeCount", static_cast<int>(g_savedSchemes.size()));
    for (size_t i = 0; i < g_savedSchemes.size(); ++i) {
        std::wstring sec = SchemeSection(static_cast<int>(i) + 1);
        WritePrivateProfileStringW(sec.c_str(), L"Name", g_savedSchemes[i].name.c_str(), g_cfg.iniPath.c_str());
        SaveFields(sec.c_str(), AppearanceFields(g_savedSchemes[i].app));
    }
}
static std::wstring ExeDir() {
    wchar_t path[MAX_PATH] = {0};
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring full(n > 0 && n < MAX_PATH ? path : L"");
    size_t slash = full.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : full.substr(0, slash);
}
static std::wstring LegacyIniDir() {
    wchar_t appData[MAX_PATH] = {0};
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) GetCurrentDirectoryW(MAX_PATH, appData);
    return std::wstring(appData) + L"\\SlideTimer";
}
static bool CopyIniFile(const std::wstring& src, const std::wstring& dst) {
    HANDLE sf = CreateFileW(src.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (sf == INVALID_HANDLE_VALUE) return false;
    HANDLE df = CreateFileW(dst.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (df == INVALID_HANDLE_VALUE) { CloseHandle(sf); return false; }
    char buf[4096] = {};
    DWORD rd = 0;
    bool ok = true;
    while (ReadFile(sf, buf, sizeof(buf), &rd, nullptr) && rd > 0) {
        DWORD off = 0;
        while (off < rd) {
            DWORD wr = 0;
            if (!WriteFile(df, buf + off, rd - off, &wr, nullptr) || wr == 0) { ok = false; break; }
            off += wr;
        }
        if (!ok) break;
    }
    CloseHandle(sf);
    CloseHandle(df);
    if (!ok) DeleteFileW(dst.c_str());  // 只清理本次新建的半截文件
    return ok;
}
static void InitIniPath() {
    const std::wstring localIni = ExeDir() + kIniName;
    const std::wstring legacyDir = LegacyIniDir();
    const std::wstring legacyIni = legacyDir + kIniName;
    bool hasLocal = GetFileAttributesW(localIni.c_str()) != INVALID_FILE_ATTRIBUTES;
    bool hasLegacy = GetFileAttributesW(legacyIni.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (hasLocal) { g_cfg.iniPath = localIni; return; }
    if (hasLegacy) {
        if (CopyIniFile(legacyIni, localIni)) { g_cfg.iniPath = localIni; return; }
        CreateDirectoryW(legacyDir.c_str(), nullptr);
        g_cfg.iniPath = legacyIni;  // EXE 目录不可写，沿用旧配置
        return;
    }
    HANDLE probe = CreateFileW(localIni.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (probe != INVALID_HANDLE_VALUE) {
        CloseHandle(probe);
        g_cfg.iniPath = localIni;  // 全新安装：配置随 EXE 走
    } else {
        CreateDirectoryW(legacyDir.c_str(), nullptr);
        g_cfg.iniPath = legacyIni;  // EXE 目录不可写：回退 %APPDATA%
    }
}
static void LoadConfig() {
    InitIniPath();
    LoadFields(L"Settings", SettingsFields(g_cfg));
    LoadFields(L"Settings", AppearanceFields(g_cfg.app));
    // v1/v2 内置的「实验室白」「中国红」已移除：旧配置统一转为「自定义配置」，保留原有外观颜色
    int ver = IniInt(L"Settings", L"SchemeVersion", 0);
    if (ver >= 1 && ver < 3 && g_cfg.scheme < kCustomSchemeValue) g_cfg.scheme = kCustomSchemeValue;
    g_cfg.autoDetectFullscreen = true;  // 全屏/PPT 自动计时始终生效
    if (g_cfg.blinkShowMs + g_cfg.blinkHideMs < 100) g_cfg.blinkShowMs = 500;
    g_timer.SetDurationMs(static_cast<long long>(g_cfg.durationSec) * 1000);
    g_timer.SetMode(g_cfg.mode == 1 ? Mode::CountUp : Mode::Countdown);
    LoadSavedSchemes();
}
static void SaveConfig() {
    SaveFields(L"Settings", SettingsFields(g_cfg));
    SaveFields(L"Settings", AppearanceFields(g_cfg.app));
    WriteInt(L"AutoDetectFullscreen", g_cfg.autoDetectFullscreen ? 1 : 0);
    WriteInt(L"SchemeVersion", 3);
}
static void ApplyBuiltinPalette(int scheme) {
    const BuiltinPalette& p = kBuiltinPalettes[std::max(0, std::min(kBuiltinCount - 1, scheme))];
    Appearance& a = g_cfg.app;
    a.bgColor = p.bgColor;
    a.fontColor = p.fontColor;
    a.overtimeFont = kDefaultOvertimeFont;
    a.overtimeBg = kDefaultOvertimeBg;
    a.blinkBg = kDefaultBlinkBg;
}
static void ApplyVisualConfig() {
    // 圆角与透明度由 UpdateLayeredWindow 逐像素 Alpha 实现，避免 1-bit 硬边缘锯齿
    ++g_renderVersion;
    for (HWND hwnd : {g_hwndMain, g_hwndMirror}) {
        if (!hwnd) continue;
        int dpi = WindowDpi(hwnd);
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, MulDiv(g_cfg.app.winWidth, dpi, 96),
                     MulDiv(g_cfg.app.winHeight, dpi, 96), SWP_NOMOVE | SWP_NOACTIVATE);
        RenderClockWindow(hwnd);
    }
}
static std::wstring FormatHotkey(int vk) {
    if (vk <= 0) return L"无";
    wchar_t buf[64] = {0};
    GetKeyNameTextW(static_cast<LONG>(MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC) << 16), buf, 64);
    if (buf[0]) return buf;
    wsprintfW(buf, L"VK_%d", vk);
    return buf;
}
static int* HotkeySlot(int i) {
    return i == 0 ? &g_cfg.hotkeyStart : i == 1 ? &g_cfg.hotkeyReset : i == 2 ? &g_cfg.hotkeyMode
         : i == 3 ? &g_cfg.hotkeyMirror : &g_cfg.hotkeySettings;
}
static void ApplyHotkeys() {
    if (!g_hwndMain) return;
    for (int id = 1; id <= 5; ++id) UnregisterHotKey(g_hwndMain, id);
    for (int i = 0; i < 5; ++i)
        if (*HotkeySlot(i) > 0) RegisterHotKey(g_hwndMain, i + 1, 0, static_cast<UINT>(*HotkeySlot(i)));
}
static void ResetAlerts() { g_fired1 = g_fired2 = g_firedEnd = false; g_blinkUntil = 0; }
static void TriggerAlert(bool isEnd) {
    g_blinkUntil = GetTickCount() + (isEnd ? 8000 : 4000);
    if (g_cfg.playSound) {
        if (g_beep.empty()) g_beep = MakeBeepWav(880, 350);
        PlaySoundW(reinterpret_cast<LPCWSTR>(g_beep.data()), nullptr, SND_MEMORY | SND_ASYNC);
    }
}
// UpdateLayeredWindow 分层窗不稳定收到 WM_PAINT，必须直接重绘提交
static void RefreshWindows() {
    if (g_hwndMain) RenderClockWindow(g_hwndMain);
    if (g_hwndMirror) RenderClockWindow(g_hwndMirror);
}
static void ClearSuspension() {
    g_fullscreenEndedAt = 0; g_suspendedPresentationId.clear();
    g_pendingStart = g_fullscreenActive = false; g_lastSlidePos = g_lastSlideCount = 0;
}
static void ToggleTimer() {
    ClearSuspension();
    g_timer.Toggle();
    if (g_timer.state() == slidetime::State::Running && g_timer.Elapsed().count() == 0) ResetAlerts();
    RefreshWindows();
}
static void ResetTimer() { ClearSuspension(); g_timer.Reset(); ResetAlerts(); RefreshWindows(); }
static void ToggleMode() {
    ClearSuspension();
    g_cfg.mode = (g_cfg.mode == 1) ? 0 : 1;
    g_timer.SetMode(g_cfg.mode == 1 ? Mode::CountUp : Mode::Countdown);
    ResetAlerts();
    SaveConfig();
    RefreshWindows();
}
// ---- PowerPoint COM 与通用全屏检测（独立工作线程轮询，避免阻塞 UI 计时） ----
static VARIANT GetProp(IDispatch* obj, LPCWSTR name) {
    VARIANT out;
    VariantInit(&out);
    LPOLESTR names[1] = {const_cast<LPOLESTR>(name)};
    DISPID dispid = 0;
    if (FAILED(obj->GetIDsOfNames(IID_NULL, names, 1, LOCALE_USER_DEFAULT, &dispid))) return out;
    DISPPARAMS dp = {nullptr, nullptr, 0, 0};
    obj->Invoke(dispid, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_PROPERTYGET, &dp, &out, nullptr, nullptr);
    return out;
}
static IDispatch* GetObjProp(IDispatch* obj, LPCWSTR name) {
    VARIANT v = GetProp(obj, name);
    if (v.vt != VT_DISPATCH || !v.pdispVal) { VariantClear(&v); return nullptr; }
    IDispatch* result = v.pdispVal;
    result->AddRef();
    VariantClear(&v);
    return result;
}
static bool GetIntProp(IDispatch* obj, LPCWSTR name, int& val) {
    VARIANT v = GetProp(obj, name);
    bool ok = v.vt == VT_I4 || v.vt == VT_I2;
    if (ok) val = v.vt == VT_I4 ? v.lVal : v.iVal;
    VariantClear(&v);
    return ok;
}
static bool GetStrProp(IDispatch* obj, LPCWSTR name, std::wstring& out) {
    VARIANT v = GetProp(obj, name);
    bool ok = v.vt == VT_BSTR && v.bstrVal;
    if (ok) { out.assign(v.bstrVal, SysStringLen(v.bstrVal)); ok = !out.empty(); }
    VariantClear(&v);
    return ok;
}
static bool TryPowerPointState(bool& running, std::wstring& filePath,
                               int& showState, int& slidePos, int& slideCount) {
    filePath.clear();
    showState = slidePos = slideCount = 0;
    CLSID clsid;
    IUnknown* unk = nullptr;
    if (FAILED(CLSIDFromProgID(L"PowerPoint.Application", &clsid)) ||
        FAILED(GetActiveObject(clsid, nullptr, &unk))) return false;
    IDispatch* app = nullptr;
    HRESULT hr = unk->QueryInterface(IID_IDispatch, reinterpret_cast<void**>(&app));
    unk->Release();
    if (FAILED(hr) || !app) return false;
    IDispatch* pres = GetObjProp(app, L"ActivePresentation");
    app->Release();
    if (!pres) return false;
    GetStrProp(pres, L"FullName", filePath);
    IDispatch* slides = GetObjProp(pres, L"Slides");
    if (slides) { GetIntProp(slides, L"Count", slideCount); slides->Release(); }
    IDispatch* ssw = GetObjProp(pres, L"SlideShowWindow");
    pres->Release();
    IDispatch* view = ssw ? GetObjProp(ssw, L"View") : nullptr;
    if (ssw) ssw->Release();
    if (!view) return false;
    int state = 0, pos = 0;
    bool ok = GetIntProp(view, L"State", state);
    if (ok) GetIntProp(view, L"CurrentShowPosition", pos);
    view->Release();
    if (ok) { showState = state; slidePos = pos; running = state == kPpSlideShowRunning; }
    return ok;
}
static bool IsDesktopOrShellWindow(HWND hwnd) {
    if (!hwnd || hwnd == GetDesktopWindow()) return true;
    HWND shell = GetShellWindow();
    if (shell && (hwnd == shell || IsChild(shell, hwnd))) return true;
    wchar_t cls[128] = {0};
    GetClassNameW(hwnd, cls, 128);
    return _wcsicmp(cls, L"Progman") == 0 || _wcsicmp(cls, L"WorkerW") == 0 ||
           _wcsicmp(cls, L"SHELLDLL_DefView") == 0 || _wcsicmp(cls, L"Shell_TrayWnd") == 0 ||
           _wcsicmp(cls, L"Shell_SecondaryTrayWnd") == 0;
}
static bool IsFullscreenWindow(HWND fg) {
    if (IsDesktopOrShellWindow(fg) || fg == g_hwndMain || fg == g_hwndMirror ||
        fg == g_hwndSettings || !IsWindowVisible(fg)) return false;
    RECT rc;
    if (!GetWindowRect(fg, &rc)) return false;
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST), &mi)) return false;
    return rc.left <= mi.rcMonitor.left + 4 && rc.top <= mi.rcMonitor.top + 4 &&
           rc.right >= mi.rcMonitor.right - 4 && rc.bottom >= mi.rcMonitor.bottom - 4;
}
// 用「进程路径 + 窗口标题」唯一标识非 PowerPoint 的全屏文档
static std::wstring WindowIdentity(HWND hwnd) {
    std::wstring id;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    wchar_t exe[MAX_PATH] = {0};
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (proc) {
        DWORD sz = MAX_PATH;
        if (QueryFullProcessImageNameW(proc, 0, exe, &sz)) id = exe;
        CloseHandle(proc);
    }
    wchar_t title[256] = {0};
    GetWindowTextW(hwnd, title, 256);
    return id + L"|" + title;
}
static bool EvaluatePresentation(DetectEvent& ev) {
    ev = DetectEvent{};
    bool pptRunning = false;
    std::wstring pptPath;
    int showState = 0, pos = 0, count = 0;
    if (TryPowerPointState(pptRunning, pptPath, showState, pos, count)) {
        ev.slidePos = pos;
        ev.slideCount = count;
        if (pptRunning) { ev.fs = true; ev.id = L"PPT:" + pptPath; return true; }
        // ppSlideShowDone：放映正常结束，直接通知 UI 归零，不走假退出判定
        if (showState == kPpSlideShowDone) { ev.pptDone = true; ev.id = L"PPT:" + pptPath; return false; }
    }
    // PowerPoint COM 不可用或未放映时，用前台全屏检测兼容 WPS / PDF / HTML 放映
    HWND fg = GetForegroundWindow();
    if (IsFullscreenWindow(fg)) { ev.fs = true; ev.id = WindowIdentity(fg); return true; }
    return false;
}
static DWORD WINAPI DetectThreadProc(LPVOID) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    while (g_hwndMain && WaitForSingleObject(g_detectStopEvent, 500) == WAIT_TIMEOUT) {
        DetectEvent ev;
        ev.fs = g_cfg.autoDetectFullscreen && EvaluatePresentation(ev);
        {
            std::lock_guard<std::mutex> lock(g_detectedIdMutex);
            g_detectedQueue.push_back(ev);
        }
        if (!PostMessageW(g_hwndMain, WM_APP_FS_STATE, ev.fs ? 1 : 0, 0)) {
            std::lock_guard<std::mutex> lock(g_detectedIdMutex);
            if (!g_detectedQueue.empty()) g_detectedQueue.pop_front();
        }
    }
    CoUninitialize();
    return 0;
}
// ---- 计时状态机（仅 UI 线程驱动，时序与原版一致） ----
static void CommitPresentationStart() {  // 启动宽限到期后真正开始计时
    g_pendingStart = false; g_fullscreenEndedAt = 0; g_suspendedPresentationId.clear();
    g_timer.Reset(); g_timer.Start(); ResetAlerts(); RefreshWindows();
}
static void BeginPresentation(const std::wstring& id) {  // 新放映：先立即重置，再计启动宽限
    ResetTimer();
    g_fullscreenActive = true;
    g_fullscreenStartedAt = GetTickCount();
    g_pendingId = id;
    g_pendingStart = true;
    if (g_cfg.startGraceSec <= 0) CommitPresentationStart();
}
static DWORD FalseExitWindowMs() { return static_cast<DWORD>(g_cfg.falseExitGraceSec) * 1000; }
// 短时假退出后重开同一文件：直接恢复计时，不经过启动宽限也不归零
static bool TryResumeSuspended(const std::wstring& id) {
    bool sameFile = g_fullscreenEndedAt != 0 &&
                    GetTickCount() - g_fullscreenEndedAt < FalseExitWindowMs() &&
                    !g_suspendedPresentationId.empty() && g_suspendedPresentationId == id &&
                    g_timer.Elapsed().count() > 0;
    if (!sameFile) return false;
    g_fullscreenEndedAt = 0; g_suspendedPresentationId.clear(); g_pendingStart = false;
    ResetAlerts(); g_timer.Resume(); RefreshWindows();
    return true;
}
static void HandlePresentationState(bool fs, const std::wstring& id,
                                    bool pptDone = false, int slidePos = 0, int slideCount = 0) {
    if (!g_cfg.autoDetectFullscreen) return;
    if (fs) {
        bool fileChanged = id != g_currentPresentationId;
        g_currentPresentationId = id;
        if (!g_fullscreenActive) {
            // 恢复窗口内重开同一文件：立即恢复；宽限内抖动同文件返回：沿用原宽限起点
            if (TryResumeSuspended(id)) { g_fullscreenActive = true; return; }
            if (g_pendingStart && g_pendingId == id) { g_fullscreenActive = true; return; }
            BeginPresentation(id);
        } else if (g_pendingStart && fileChanged) {
            BeginPresentation(id);  // 宽限期内打开新文件：先立即重置，再重新计启动宽限
        }
        if (id.rfind(L"PPT:", 0) == 0 && slideCount > 0) {
            g_lastSlidePos = slidePos;
            g_lastSlideCount = slideCount;
        }
    } else if (g_fullscreenActive) {
        g_fullscreenActive = false;  // 退出全屏立即停止计时（无退出宽限）
        if (g_pendingStart) {
            if (pptDone) ResetTimer();  // 宽限内退出且放映已正常结束：直接归零
            return;
        }
        // 正常播放完毕（ppSlideShowDone 或已播到最后一页）：立即归零
        if (pptDone || (g_currentPresentationId.rfind(L"PPT:", 0) == 0 &&
                        g_lastSlideCount > 0 && g_lastSlidePos >= g_lastSlideCount)) {
            ResetTimer();
            return;
        }
        // 中途假退出：暂停并保留同文件恢复窗口
        g_fullscreenEndedAt = GetTickCount();
        g_suspendedPresentationId = g_currentPresentationId;
        g_timer.Pause();
        RefreshWindows();
    }
}
static void OnUiTick() {
    DWORD now = GetTickCount();
    DWORD graceMs = static_cast<DWORD>(g_cfg.startGraceSec) * 1000;
    DWORD falseExitMs = FalseExitWindowMs();
    if (g_pendingStart && !g_fullscreenActive && now - g_fullscreenStartedAt >= graceMs + falseExitMs) {
        g_pendingStart = false;  // 宽限中退出后长期未返回：清除挂起，避免旧记录影响后续放映
        g_fullscreenEndedAt = 0;
        g_suspendedPresentationId.clear();
    }
    if (g_pendingStart && g_fullscreenActive && now - g_fullscreenStartedAt >= graceMs)
        CommitPresentationStart();
    // 退出全屏超过恢复窗口仍未重新放映：自动重置为默认时长
    if (!g_fullscreenActive && g_fullscreenEndedAt != 0 &&
        g_timer.state() == slidetime::State::Paused && now - g_fullscreenEndedAt >= falseExitMs)
        ResetTimer();
    if (g_timer.mode() == Mode::Countdown && g_timer.state() == slidetime::State::Running) {
        long long rem = g_timer.Remaining().count();
        if (g_cfg.prompt1Enabled && !g_fired1 && rem <= static_cast<long long>(g_cfg.prompt1Sec) * 1000) {
            g_fired1 = true;
            TriggerAlert(false);
        }
        if (g_cfg.prompt2Enabled && !g_fired2 && rem <= static_cast<long long>(g_cfg.prompt2Sec) * 1000) {
            g_fired2 = true;
            TriggerAlert(false);
        }
        if (!g_firedEnd && rem <= 0) { g_firedEnd = true; TriggerAlert(true); }
    }
    RefreshWindows();
}
// ---- 悬浮窗渲染（GDI+ 32bpp 分层窗；内容签名一致则跳过重绘与提交） ----
struct RenderCache {
    HWND hwnd = nullptr;
    wchar_t text[40] = {0};
    bool blinkOn = false, overtime = false;
    int w = 0, h = 0;
    unsigned version = 0;
};
static RenderCache g_renderCache[2];
static COLORREF BlendColor(COLORREF fg, COLORREF bg, int alphaPct) {
    int a = std::max(0, std::min(100, alphaPct));
    return RGB((GetRValue(fg) * a + GetRValue(bg) * (100 - a)) / 100,
               (GetGValue(fg) * a + GetGValue(bg) * (100 - a)) / 100,
               (GetBValue(fg) * a + GetBValue(bg) * (100 - a)) / 100);
}
static void RenderClockWindow(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;
    DWORD now = GetTickCount();
    DWORD period = static_cast<DWORD>(std::max(100, g_cfg.blinkShowMs + g_cfg.blinkHideMs));
    bool blinkOn = now < g_blinkUntil && now % period < static_cast<DWORD>(g_cfg.blinkShowMs);
    long long ms = g_timer.mode() == Mode::Countdown ? g_timer.Remaining().count() : g_timer.Elapsed().count();
    bool overtime = g_timer.mode() == Mode::Countdown && ms < 0;
    if (ms < 0) ms = -ms;
    long sec = static_cast<long>((ms + 500) / 1000);
    wchar_t timeText[40];
    wsprintfW(timeText, L"%s%02ld:%02ld", overtime ? L"+" : L"", sec / 60, sec % 60);
    RenderCache* cache = nullptr;
    for (auto& c : g_renderCache) {
        if (c.hwnd == hwnd) { cache = &c; break; }
        if (!cache && !c.hwnd) cache = &c;
    }
    if (cache && cache->hwnd == hwnd && cache->version == g_renderVersion && cache->w == w &&
        cache->h == h && cache->blinkOn == blinkOn && cache->overtime == overtime &&
        wcscmp(cache->text, timeText) == 0)
        return;  // 内容未变：不再重建 DIB、不再提交分层窗
    const Appearance& app = g_cfg.app;
    COLORREF bg = overtime ? app.overtimeBg : app.bgColor;
    if (g_cfg.blinkBackground && blinkOn) bg = app.blinkBg;
    COLORREF fg = overtime ? app.overtimeFont : app.fontColor;
    if (g_cfg.blinkText && blinkOn) fg = RGB(255, 230, 120);
    // 背景与文字 Alpha 解耦：bgOpacity=0 时背景全透明，文字仍按 textOpacity 显示
    int bgAlpha = std::max(0, std::min(100, app.bgOpacity)) * 255 / 100;
    int textAlpha = std::max(0, std::min(100, app.textOpacity)) * 255 / 100;
    BITMAPINFO bmi = {};
    bmi.bmiHeader = {static_cast<DWORD>(sizeof(BITMAPINFOHEADER)), w, -h, 1, 32, BI_RGB};
    void* bits = nullptr;
    HDC hdcMem = CreateCompatibleDC(nullptr);
    HBITMAP hbmp = CreateDIBSection(hdcMem, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hbmp || !bits) { if (hbmp) DeleteObject(hbmp); DeleteDC(hdcMem); return; }
    HBITMAP oldBmp = static_cast<HBITMAP>(SelectObject(hdcMem, hbmp));
    // 进程为 Per-Monitor DPI-Aware，窗口与 DIB 均为物理像素，GDI+ 灰度抗锯齿绘制
    int dpi = WindowDpi(hwnd);
    {
        Bitmap surface(w, h, w * 4, PixelFormat32bppARGB, static_cast<BYTE*>(bits));
        Graphics g(&surface);
        g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.SetCompositingQuality(CompositingQualityHighQuality);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias); g.Clear(Color(0, 0, 0, 0));
        SolidBrush bgBrush(Color(bgAlpha, GetRValue(bg), GetGValue(bg), GetBValue(bg)));
        int r = std::max(0, std::min(MulDiv(app.shape == 1 ? 12 : (app.shape == 2 ? 24 : 0), dpi, 96),
                                     std::min(w, h) / 2));
        if (r > 0) {
            GraphicsPath path;
            float d = static_cast<float>(r * 2), fw = static_cast<float>(w), fh = static_cast<float>(h);
            path.AddArc(0.0f, 0.0f, d, d, 180.0f, 90.0f); path.AddArc(fw - d, 0.0f, d, d, 270.0f, 90.0f);
            path.AddArc(fw - d, fh - d, d, d, 0.0f, 90.0f); path.AddArc(0.0f, fh - d, d, d, 90.0f, 90.0f);
            path.CloseFigure();
            g.FillPath(&bgBrush, &path);
        } else { g.FillRectangle(&bgBrush, 0, 0, w, h); }
        int basePx = MulDiv(app.fontSize, dpi, 72);
        int fontH = std::max(16, app.fixedFont ? basePx : MulDiv(basePx, h, MulDiv(80, dpi, 96)));
        FontFamily customFamily(app.fontFace.c_str());
        const FontFamily* fam = customFamily.IsAvailable()
            ? static_cast<const FontFamily*>(&customFamily) : FontFamily::GenericSansSerif();
        Font font(fam, static_cast<REAL>(fontH),
                  app.fontWeight >= FW_BOLD ? FontStyleBold : FontStyleRegular, UnitPixel);
        StringFormat sf;
        sf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
        int chars = 0, lines = 0;
        RectF measured;
        g.MeasureString(timeText, -1, &font, RectF(0.0f, 0.0f, 1000.0f, 300.0f), &sf, &measured,
                        &chars, &lines);
        float tx = (static_cast<REAL>(w) - measured.Width) / 2.0f - measured.X;
        float ty = (static_cast<REAL>(h) - measured.Height) / 2.0f - measured.Y
                 + 4.0f * static_cast<REAL>(dpi) / 96.0f;
        SolidBrush fgBrush(Color(textAlpha, GetRValue(fg), GetGValue(fg), GetBValue(fg)));
        g.DrawString(timeText, -1, &font, RectF(tx, ty, static_cast<REAL>(w) + 40.0f,
                                                static_cast<REAL>(h) + 40.0f), &sf, &fgBrush);
    }
    RECT wr = {0, 0, 0, 0};
    GetWindowRect(hwnd, &wr);
    POINT ptZero = {0, 0}, ptDst = {wr.left, wr.top};  // ptDst 必须是当前位置，否则窗口被拉回左上角
    SIZE sz = {w, h};
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd, nullptr, &ptDst, &sz, hdcMem, &ptZero, 0, &blend, ULW_ALPHA);
    SelectObject(hdcMem, oldBmp);
    DeleteObject(hbmp);
    DeleteDC(hdcMem);
    if (cache) {
        cache->hwnd = hwnd;
        wcscpy(cache->text, timeText);
        cache->blinkOn = blinkOn; cache->overtime = overtime;
        cache->w = w; cache->h = h; cache->version = g_renderVersion;
    }
}
static BOOL CALLBACK MirrorMonitorEnum(HMONITOR hMon, HDC, LPRECT, LPARAM) {
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hMon, &mi) || (mi.dwFlags & MONITORINFOF_PRIMARY) || g_mirrorMonitorFound)
        return TRUE;
    g_mirrorMonitorFound = true;
    int dpi = WindowDpi(g_hwndMain);
    g_mirrorX = mi.rcWork.right - MulDiv(g_cfg.app.winWidth, dpi, 96) - MulDiv(20, dpi, 96);
    g_mirrorY = mi.rcWork.top + MulDiv(40, dpi, 96);
    return TRUE;
}
static void RebuildMirrorWindow() {
    if (g_hwndMirror) { DestroyWindow(g_hwndMirror); g_hwndMirror = nullptr; }
    if (!g_hwndMain || !g_cfg.mirrorOnExtended) return;
    g_mirrorMonitorFound = false;
    EnumDisplayMonitors(nullptr, nullptr, MirrorMonitorEnum, 0);
    if (!g_mirrorMonitorFound) return;
    int dpi = WindowDpi(g_hwndMain);
    g_hwndMirror = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        kMainClass, L"SlideTimer Mirror", WS_POPUP | WS_VISIBLE, g_mirrorX, g_mirrorY,
        MulDiv(g_cfg.app.winWidth, dpi, 96), MulDiv(g_cfg.app.winHeight, dpi, 96),
        nullptr, nullptr, g_hInst, nullptr);
    ApplyVisualConfig();
}
// ---- 设置窗口（控件布局表驱动） ----
static HMENU MenuId(int id) { return reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)); }
static void SetUiFont(HWND hwnd) {
    if (hwnd && g_uiFont) SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
}
static HWND CreateUiCtrl(DWORD exStyle, LPCWSTR cls, LPCWSTR text, DWORD style,
                         int x, int y, int w, int h, HWND parent, int id) {
    HWND hwnd = CreateWindowExW(exStyle, cls, text, style, Ui(x), Ui(y), Ui(w), Ui(h),
                                parent, MenuId(id), g_hInst, nullptr);
    SetUiFont(hwnd);
    return hwnd;
}
static void AddField(HWND parent, int id, int x, int y, const wchar_t* label, int value) {
    CreateUiCtrl(0, L"STATIC", label, WS_CHILD | WS_VISIBLE, x, y + 3, 150, 22, parent, 10000 + id);
    wchar_t buf[32];
    wsprintfW(buf, L"%d", value);
    CreateUiCtrl(WS_EX_CLIENTEDGE, L"EDIT", buf, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER,
                 x + 156, y, 76, 24, parent, id);
}
static void AddCheck(HWND parent, int id, int x, int y, const wchar_t* label, bool checked) {
    HWND hwnd = CreateUiCtrl(0, L"BUTTON", label,
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP, x, y, 140, 24, parent, id);
    if (checked) SendMessageW(hwnd, BM_SETCHECK, BST_CHECKED, 0);
}
static int GetFieldInt(HWND parent, int id, int def) {
    wchar_t buf[32] = {0};
    GetWindowTextW(GetDlgItem(parent, id), buf, 32);
    int v = _wtoi(buf);
    return v > 0 ? v : def;
}
static bool IsChecked(HWND parent, int id) {
    return SendMessageW(GetDlgItem(parent, id), BM_GETCHECK, 0, 0) == BST_CHECKED;
}
static int ComboSel(HWND page, int id) {
    return static_cast<int>(SendMessageW(GetDlgItem(page, id), CB_GETCURSEL, 0, 0));
}
static int SliderPos(HWND page, int id) {
    return static_cast<int>(SendMessageW(GetDlgItem(page, id), TBM_GETPOS, 0, 0));
}
static void SetIntText(HWND page, int id, int v) {
    wchar_t buf[32];
    wsprintfW(buf, L"%d", v);
    SetWindowTextW(GetDlgItem(page, id), buf);
}
static void SetSlider(HWND page, int id, int pos) {
    SendMessageW(GetDlgItem(page, id), TBM_SETPOS, TRUE, pos);
}
static void SetCheck(HWND page, int id, bool on) {
    SendMessageW(GetDlgItem(page, id), BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
}
static void SyncAppearanceControls(HWND page, bool withCombo = true);
static void ShowPage(HWND page) {
    ShowWindow(g_pageBasic, page == g_pageBasic ? SW_SHOW : SW_HIDE);
    ShowWindow(g_pageAppearance, page == g_pageAppearance ? SW_SHOW : SW_HIDE);
    ShowWindow(g_pageAbout, page == g_pageAbout ? SW_SHOW : SW_HIDE);
}
// 配色方案下拉：内置方案(0..kBuiltinCount-1)、命名方案(kBuiltinCount..kBuiltinCount+N-1)、自定义配置(kBuiltinCount+N)
static int SchemeCustomIndex() { return kBuiltinCount + static_cast<int>(g_savedSchemes.size()); }
static int SchemeSelectionFromConfig() {
    if (g_cfg.savedSchemeSlot > 0 && g_cfg.savedSchemeSlot <= static_cast<int>(g_savedSchemes.size()))
        return kBuiltinCount + g_cfg.savedSchemeSlot - 1;
    return g_cfg.scheme < kCustomSchemeValue ? g_cfg.scheme : SchemeCustomIndex();
}
static void RefreshSchemeCombo(HWND page, int selectIndex = -1) {
    HWND cmb = GetDlgItem(page, IDC_CMB_SCHEME);
    SendMessageW(cmb, CB_RESETCONTENT, 0, 0);
    for (const auto& p : kBuiltinPalettes)
        SendMessageW(cmb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(p.name));
    for (const auto& s : g_savedSchemes)
        SendMessageW(cmb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.name.c_str()));
    SendMessageW(cmb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"自定义配置"));
    int sel = selectIndex >= 0 ? selectIndex : SchemeSelectionFromConfig();
    SendMessageW(cmb, CB_SETCURSEL, std::max(0, std::min(SchemeCustomIndex(), sel)), 0);
}
// 色块按钮顺序：字体颜色、超时颜色、闪烁背景颜色、背景颜色、超时背景
static COLORREF* ColorSlot(int i) {
    static COLORREF* slots[5] = {&g_cfg.app.fontColor, &g_cfg.app.overtimeFont, &g_cfg.app.blinkBg,
                                 &g_cfg.app.bgColor, &g_cfg.app.overtimeBg};
    return slots[std::max(0, std::min(4, i))];
}
static void RefreshAppearancePreview(HWND page) {
    for (int id = IDC_COL_FONT; id <= IDC_COL_OVERTIME_BG; ++id)
        InvalidateRect(GetDlgItem(page, id), nullptr, TRUE);
    bool fixedWin = IsChecked(page, IDC_CHK_FIXEDWIN) != 0;
    EnableWindow(GetDlgItem(page, IDC_WIN_W), fixedWin ? TRUE : FALSE);
    EnableWindow(GetDlgItem(page, IDC_WIN_H), fixedWin ? TRUE : FALSE);
    EnableWindow(GetDlgItem(page, IDC_BTN_FONT), IsChecked(page, IDC_CHK_FIXEDFONT) ? TRUE : FALSE);
}
// 仅把控件状态应用到内存与悬浮窗（实时预览），持久化统一由「保存并应用」完成
static void ApplyAppearanceFromControls(HWND page) {
    int sel = ComboSel(page, IDC_CMB_SCHEME);
    int customIdx = SchemeCustomIndex();
    if (sel >= 0 && sel < kBuiltinCount) {
        g_cfg.scheme = sel;
        g_cfg.savedSchemeSlot = 0;
        ApplyBuiltinPalette(sel);
    } else {
        g_cfg.scheme = kCustomSchemeValue;
        g_cfg.savedSchemeSlot = sel >= kBuiltinCount && sel < customIdx ? sel - kBuiltinCount + 1 : 0;
    }
    Appearance& a = g_cfg.app;
    a.fixedWindow = IsChecked(page, IDC_CHK_FIXEDWIN);
    a.winWidth = std::max(80, std::min(800, GetFieldInt(page, IDC_WIN_W, 181)));
    a.winHeight = std::max(40, std::min(400, GetFieldInt(page, IDC_WIN_H, 80)));
    a.fixedFont = IsChecked(page, IDC_CHK_FIXEDFONT);
    a.shape = ComboSel(page, IDC_CMB_SHAPE);
    if (a.shape < 0) a.shape = 1;
    a.bgOpacity = std::max(0, std::min(100, SliderPos(page, IDC_SLIDER_BG)));
    a.textOpacity = SliderPos(page, IDC_SLIDER_TEXT);
    ApplyVisualConfig();
    RebuildMirrorWindow();
}
static void RestoreSettingsSnapshot() {
    g_cfg = g_settingsSnapshot; ApplyVisualConfig(); RebuildMirrorWindow();
}
static void SyncAppearanceControls(HWND page, bool withCombo) {
    const Appearance& a = g_cfg.app;
    if (withCombo) RefreshSchemeCombo(page, -1);
    SendMessageW(GetDlgItem(page, IDC_CMB_SHAPE), CB_SETCURSEL, a.shape, 0);
    SetIntText(page, IDC_WIN_W, a.winWidth); SetIntText(page, IDC_WIN_H, a.winHeight);
    SetCheck(page, IDC_CHK_FIXEDWIN, a.fixedWindow); SetCheck(page, IDC_CHK_FIXEDFONT, a.fixedFont);
    SetSlider(page, IDC_SLIDER_BG, a.bgOpacity); SetSlider(page, IDC_SLIDER_TEXT, a.textOpacity);
    SetIntText(page, IDC_LBL_BG, a.bgOpacity); SetIntText(page, IDC_LBL_TEXT, a.textOpacity);
    RefreshAppearancePreview(page);
}
static void ApplySchemeToControls(const SavedScheme& s, HWND page) {
    g_cfg.app = s.app;
    SyncAppearanceControls(page, false);  // 不打断用户刚选中的配色方案下拉项
    g_editFont.lfHeight = -MulDiv(s.app.fontSize, g_uiDpi, 72);
    g_editFont.lfWeight = s.app.fontWeight;
    wcsncpy(g_editFont.lfFaceName, s.app.fontFace.c_str(), LF_FACESIZE - 1);
}
static SavedScheme CaptureSchemeFromControls(HWND page) {
    SavedScheme s;
    Appearance& a = s.app;
    a.fontColor = g_cfg.app.fontColor; a.overtimeFont = g_cfg.app.overtimeFont;
    a.blinkBg = g_cfg.app.blinkBg; a.bgColor = g_cfg.app.bgColor; a.overtimeBg = g_cfg.app.overtimeBg;
    a.shape = ComboSel(page, IDC_CMB_SHAPE);
    if (a.shape < 0) a.shape = 1;
    a.bgOpacity = SliderPos(page, IDC_SLIDER_BG);
    a.textOpacity = SliderPos(page, IDC_SLIDER_TEXT);
    a.fixedWindow = IsChecked(page, IDC_CHK_FIXEDWIN) != 0;
    a.fixedFont = IsChecked(page, IDC_CHK_FIXEDFONT) != 0;
    a.winWidth = std::max(80, std::min(800, GetFieldInt(page, IDC_WIN_W, 181)));
    a.winHeight = std::max(40, std::min(400, GetFieldInt(page, IDC_WIN_H, 80)));
    a.fontFace = g_cfg.app.fontFace; a.fontSize = g_cfg.app.fontSize; a.fontWeight = g_cfg.app.fontWeight;
    return s;
}
static LRESULT CALLBACK NameDialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        SetUiFont(hwnd);
        CreateUiCtrl(0, L"STATIC", L"方案名称：", WS_CHILD | WS_VISIBLE, 14, 16, 80, 22, hwnd, 3101);
        CreateUiCtrl(WS_EX_CLIENTEDGE, L"EDIT", g_schemeNameResult.c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 14, 44, 240, 24, hwnd, 3102);
        CreateUiCtrl(0, L"BUTTON", L"确定", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            26, 82, 80, 26, hwnd, IDOK);
        CreateUiCtrl(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 160, 82, 80, 26, hwnd, IDCANCEL);
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id != IDOK && id != IDCANCEL) return 0;
        if (id == IDOK) {
            wchar_t buf[256] = {0};
            GetWindowTextW(GetDlgItem(hwnd, 3102), buf, 256);
            std::wstring name(buf);
            while (!name.empty() && (name.front() == L' ' || name.front() == L'\t')) name.erase(name.begin());
            while (!name.empty() && (name.back() == L' ' || name.back() == L'\t')) name.pop_back();
            if (name.empty()) {
                MessageBoxW(hwnd, L"请输入方案名称。", L"另存为方案", MB_OK | MB_ICONWARNING);
                return 0;
            }
            g_schemeNameResult = name;
        } else { g_schemeNameResult.clear(); }
        DestroyWindow(hwnd);
        return 0;
    }
    case WM_CLOSE:
        g_schemeNameResult.clear();
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY: g_nameDlgDone = true; return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
static bool PromptSchemeName(HWND owner, std::wstring& name) {
    g_schemeNameResult = name;
    g_nameDlgDone = false;
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, kNameClass, L"另存为方案",
        WS_POPUP | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT,
        Ui(290), Ui(150), owner, nullptr, g_hInst, nullptr);
    if (!dlg) return false;
    EnableWindow(owner, FALSE);
    ShowWindow(dlg, SW_SHOW);
    MSG msg;
    while (!g_nameDlgDone && GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(dlg, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    name = g_schemeNameResult;
    return !name.empty();
}
static LRESULT CALLBACK PageProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (hwnd == g_pageAbout && (msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLOREDIT))
        return WhiteStatic(wp);
    if (g_hwndSettings &&
        (msg == WM_DRAWITEM || msg == WM_COMMAND || msg == WM_HSCROLL || msg == WM_NOTIFY))
        return SendMessageW(g_hwndSettings, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}
struct FieldDef { int id, x, y; const wchar_t* label; int Config::*val; };
struct CheckDef { int id, x, y; const wchar_t* label; bool Config::*val; };
struct ColorBtnDef { const wchar_t* label; int id, x, y, w, h; };
static const FieldDef kBasicFields[] = {
    {IDC_DURATION, 16, 14, L"默认时长（秒）", &Config::durationSec},
    {IDC_PROMPT1, 16, 44, L"提示 1 结束前（秒）", &Config::prompt1Sec},
    {IDC_PROMPT2, 16, 74, L"提示 2 结束前（秒）", &Config::prompt2Sec},
    {IDC_BLINK_SHOW, 16, 104, L"闪烁显示（毫秒）", &Config::blinkShowMs},
    {IDC_BLINK_HIDE, 16, 134, L"闪烁隐藏（毫秒）", &Config::blinkHideMs},
    {IDC_GRACE_SEC, 16, 164, L"全屏启动宽限（秒）", &Config::startGraceSec},
    {IDC_FALSE_EXIT_SEC, 16, 194, L"假退出恢复窗口（秒）", &Config::falseExitGraceSec},
};
static const CheckDef kBasicChecks[] = {
    {IDC_CHK_PROMPT1, 275, 14, L"启用提示 1", &Config::prompt1Enabled},
    {IDC_CHK_PROMPT2, 275, 44, L"启用提示 2", &Config::prompt2Enabled},
    {IDC_CHK_SOUND, 275, 74, L"播放提示音", &Config::playSound},
    {IDC_CHK_BLINK_TEXT, 275, 104, L"闪烁文本", &Config::blinkText},
    {IDC_CHK_BLINK_BG, 275, 134, L"闪烁背景", &Config::blinkBackground},
};
static const ColorBtnDef kColorButtons[] = {
    {L"字体颜色", IDC_COL_FONT, 240, 20, 82, 34}, {L"超时颜色", IDC_COL_OVERTIME, 328, 20, 82, 34},
    {L"闪烁背景颜色", IDC_COL_BLINK_BG, 416, 20, 80, 74},
    {L"背景颜色", IDC_COL_BG, 240, 60, 82, 34}, {L"超时背景", IDC_COL_OVERTIME_BG, 328, 60, 82, 34},
};
static void CreateSettingsPages(HWND hwnd) {
    const wchar_t* tabNames[3] = {L"基础配置", L"外观配置", L"功能介绍"};
    HWND* pages[3] = {&g_pageBasic, &g_pageAppearance, &g_pageAbout};
    g_tab = CreateUiCtrl(0, WC_TABCONTROL, L"", WS_CHILD | WS_VISIBLE | TCS_TABS,
                         0, 0, 540, 30, hwnd, 2001);
    TCITEMW item = {};
    item.mask = TCIF_TEXT;
    for (int i = 0; i < 3; ++i) {
        item.pszText = const_cast<LPWSTR>(tabNames[i]);
        TabCtrl_InsertItem(g_tab, i, &item);
        *pages[i] = CreateUiCtrl(0, kPageClass, L"", WS_CHILD | (i == 0 ? WS_VISIBLE : 0),
                                 0, 34, 540, 385, hwnd, 2002 + i);
    }
    for (const FieldDef& f : kBasicFields) AddField(g_pageBasic, f.id, f.x, f.y, f.label, g_cfg.*(f.val));
    for (const CheckDef& c : kBasicChecks) AddCheck(g_pageBasic, c.id, c.x, c.y, c.label, g_cfg.*(c.val));
    CreateUiCtrl(0, L"STATIC", L"配色方案：", WS_CHILD | WS_VISIBLE, 16, 22, 90, 22, g_pageAppearance, 2101);
    CreateUiCtrl(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
                 16, 52, 210, 150, g_pageAppearance, IDC_CMB_SCHEME);
    for (const ColorBtnDef& b : kColorButtons)
        CreateUiCtrl(0, L"BUTTON", b.label, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
                     b.x, b.y, b.w, b.h, g_pageAppearance, b.id);
    AddCheck(g_pageAppearance, IDC_CHK_FIXEDWIN, 16, 118, L"固定窗口", true);
    CreateUiCtrl(0, L"STATIC", L"宽：", WS_CHILD | WS_VISIBLE, 152, 121, 32, 22, g_pageAppearance, 2102);
    CreateUiCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"181", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER,
                 184, 118, 62, 24, g_pageAppearance, IDC_WIN_W);
    CreateUiCtrl(0, L"STATIC", L"高：", WS_CHILD | WS_VISIBLE, 258, 121, 32, 22, g_pageAppearance, 2103);
    CreateUiCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"80", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER,
                 290, 118, 62, 24, g_pageAppearance, IDC_WIN_H);
    AddCheck(g_pageAppearance, IDC_CHK_FIXEDFONT, 16, 158, L"固定字体", false);
    CreateUiCtrl(0, L"BUTTON", L"设置字体", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                 152, 156, 90, 26, g_pageAppearance, IDC_BTN_FONT);
    CreateUiCtrl(0, L"STATIC", L"外观：", WS_CHILD | WS_VISIBLE, 258, 159, 46, 22, g_pageAppearance, 2104);
    HWND shape = CreateUiCtrl(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
                              306, 156, 190, 120, g_pageAppearance, IDC_CMB_SHAPE);
    const wchar_t* shapeNames[3] = {L"矩形", L"圆角矩形（中）", L"圆角矩形（大）"};
    for (const wchar_t* s : shapeNames) SendMessageW(shape, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s));
    const struct { const wchar_t* label; int slider, lbl, y; } kSliders[2] = {
        {L"背景不透明度：", IDC_SLIDER_BG, IDC_LBL_BG, 206},
        {L"文字不透明度：", IDC_SLIDER_TEXT, IDC_LBL_TEXT, 246},
    };
    for (int i = 0; i < 2; ++i) {
        CreateUiCtrl(0, L"STATIC", kSliders[i].label, WS_CHILD | WS_VISIBLE,
                     16, kSliders[i].y, 110, 22, g_pageAppearance, 2105 + i);
        HWND tb = CreateUiCtrl(0, TRACKBAR_CLASS, L"",
            WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_AUTOTICKS | WS_TABSTOP,
            130, kSliders[i].y - 4, 200, 30, g_pageAppearance, kSliders[i].slider);
        SendMessageW(tb, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
        CreateUiCtrl(0, L"STATIC", i == 0 ? L"80" : L"100", WS_CHILD | WS_VISIBLE,
                     340, kSliders[i].y, 40, 22, g_pageAppearance, kSliders[i].lbl);
    }
    CreateUiCtrl(0, L"BUTTON", L"另存为...", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                 16, 86, 100, 26, g_pageAppearance, IDC_BTN_SCHEME_SAVE);
    CreateUiCtrl(0, L"BUTTON", L"删除", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                 124, 86, 90, 26, g_pageAppearance, IDC_BTN_SCHEME_DEL);
    // 功能介绍与版权声明：只读、可滚动、可选中复制
    CreateUiCtrl(WS_EX_CLIENTEDGE, L"EDIT", kAboutText,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_WANTRETURN,
        16, 12, 508, 358, g_pageAbout, IDC_ABOUT_TEXT);
    CreateUiCtrl(0, L"BUTTON", L"保存并应用", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                 330, 430, 100, 28, hwnd, IDC_BTN_SAVE);
    CreateUiCtrl(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                 440, 430, 80, 28, hwnd, IDC_BTN_CANCEL);
}
static void OnSaveClicked(HWND hwnd) {
    g_cfg.durationSec = GetFieldInt(g_pageBasic, IDC_DURATION, 900);
    g_cfg.prompt1Sec = GetFieldInt(g_pageBasic, IDC_PROMPT1, 300);
    g_cfg.prompt2Sec = GetFieldInt(g_pageBasic, IDC_PROMPT2, 60);
    g_cfg.blinkShowMs = GetFieldInt(g_pageBasic, IDC_BLINK_SHOW, 500);
    g_cfg.blinkHideMs = GetFieldInt(g_pageBasic, IDC_BLINK_HIDE, 500);
    g_cfg.startGraceSec = std::max(0, std::min(30, GetFieldInt(g_pageBasic, IDC_GRACE_SEC, 0)));
    g_cfg.falseExitGraceSec = std::max(0, std::min(300, GetFieldInt(g_pageBasic, IDC_FALSE_EXIT_SEC, 15)));
    g_cfg.prompt1Enabled = IsChecked(g_pageBasic, IDC_CHK_PROMPT1);
    g_cfg.prompt2Enabled = IsChecked(g_pageBasic, IDC_CHK_PROMPT2);
    g_cfg.playSound = IsChecked(g_pageBasic, IDC_CHK_SOUND);
    g_cfg.blinkText = IsChecked(g_pageBasic, IDC_CHK_BLINK_TEXT);
    g_cfg.blinkBackground = IsChecked(g_pageBasic, IDC_CHK_BLINK_BG);
    g_timer.SetDurationMs(static_cast<long long>(g_cfg.durationSec) * 1000);
    g_timer.SetMode(g_cfg.mode == 1 ? Mode::CountUp : Mode::Countdown);
    if (g_cfg.blinkShowMs + g_cfg.blinkHideMs < 100) g_cfg.blinkShowMs = 500;
    ApplyAppearanceFromControls(g_pageAppearance);
    SaveConfig();
    ApplyHotkeys();
    DestroyWindow(hwnd);
}
static void OnSchemeSelChange() {
    int sel = ComboSel(g_pageAppearance, IDC_CMB_SCHEME);
    int customIdx = SchemeCustomIndex();
    if (sel >= 0 && sel < kBuiltinCount) {
        ApplyBuiltinPalette(sel);
        SetSlider(g_pageAppearance, IDC_SLIDER_BG, kDefaultBgOpacity);
        SetSlider(g_pageAppearance, IDC_SLIDER_TEXT, 100);
        SetWindowTextW(GetDlgItem(g_pageAppearance, IDC_LBL_BG), L"80");
        SetWindowTextW(GetDlgItem(g_pageAppearance, IDC_LBL_TEXT), L"100");
        InvalidateRect(g_pageAppearance, nullptr, TRUE);
    } else if (sel >= kBuiltinCount && sel < customIdx) {
        ApplySchemeToControls(g_savedSchemes[sel - kBuiltinCount], g_pageAppearance);
    }
    RefreshAppearancePreview(g_pageAppearance);
    ApplyAppearanceFromControls(g_pageAppearance);
    SaveConfig();
}
static void OnSchemeSave(HWND hwnd) {
    std::wstring name;
    if (!PromptSchemeName(hwnd, name)) return;
    SavedScheme s = CaptureSchemeFromControls(g_pageAppearance);
    s.name = name;
    int existing = -1;
    for (size_t i = 0; i < g_savedSchemes.size(); ++i)
        if (g_savedSchemes[i].name == name) { existing = static_cast<int>(i); break; }
    if (existing >= 0) {
        if (MessageBoxW(hwnd, L"同名方案已存在，是否覆盖？", L"另存为方案",
                        MB_YESNO | MB_ICONQUESTION) != IDYES) return;
        g_savedSchemes[existing] = s;
    } else { g_savedSchemes.push_back(s); }
    SaveSavedSchemes();
    int index = existing >= 0 ? existing : static_cast<int>(g_savedSchemes.size()) - 1;
    g_cfg.savedSchemeSlot = index + 1;
    g_cfg.scheme = kCustomSchemeValue;
    RefreshSchemeCombo(g_pageAppearance, kBuiltinCount + index);
    ApplyAppearanceFromControls(g_pageAppearance);
    SaveConfig();
}
static void OnSchemeDelete(HWND hwnd) {
    int sel = ComboSel(g_pageAppearance, IDC_CMB_SCHEME);
    if (sel < kBuiltinCount || sel >= SchemeCustomIndex()) return;
    std::wstring msg = L"确定删除方案「" + g_savedSchemes[sel - kBuiltinCount].name + L"」？";
    if (MessageBoxW(hwnd, msg.c_str(), L"删除方案", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    g_savedSchemes.erase(g_savedSchemes.begin() + (sel - kBuiltinCount));
    SaveSavedSchemes();
    g_cfg.savedSchemeSlot = 0;
    g_cfg.scheme = 0;
    ApplyBuiltinPalette(0);
    SyncAppearanceControls(g_pageAppearance);
    ApplyAppearanceFromControls(g_pageAppearance);
    SaveConfig();
}
static void OnColorButton(HWND hwnd, int id) {
    HWND cmb = GetDlgItem(g_pageAppearance, IDC_CMB_SCHEME);
    int customIdx = SchemeCustomIndex();
    if (ComboSel(g_pageAppearance, IDC_CMB_SCHEME) != customIdx) SendMessageW(cmb, CB_SETCURSEL, customIdx, 0);
    int i = id - IDC_COL_FONT;
    CHOOSECOLORW cc = {};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = hwnd;
    cc.rgbResult = *ColorSlot(i);
    cc.lpCustColors = g_custColors;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (ChooseColorW(&cc)) {
        *ColorSlot(i) = cc.rgbResult;
        InvalidateRect(GetDlgItem(g_pageAppearance, id), nullptr, TRUE);
        ApplyAppearanceFromControls(g_pageAppearance);
    }
}
static void OnFontButton(HWND hwnd) {
    CHOOSEFONTW cf = {};
    cf.lStructSize = sizeof(cf);
    cf.hwndOwner = hwnd;
    cf.lpLogFont = &g_editFont;
    cf.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT;
    if (ChooseFontW(&cf)) {
        g_cfg.app.fontFace = g_editFont.lfFaceName;
        int pt = cf.iPointSize / 10;
        g_cfg.app.fontSize = std::max(12, std::min(120,
            pt > 0 ? pt : MulDiv(std::abs(g_editFont.lfHeight), 72, 96)));
        g_cfg.app.fontWeight = g_editFont.lfWeight;
        ApplyVisualConfig();
    }
}
static LRESULT CALLBACK SettingsProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_settingsSnapshot = g_cfg;
        std::memset(&g_editFont, 0, sizeof(g_editFont));
        int dlgDpi = 96;
        static auto pDpi = reinterpret_cast<UINT (WINAPI*)(HWND)>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
        if (pDpi) dlgDpi = pDpi(hwnd);
        g_editFont.lfHeight = -MulDiv(g_cfg.app.fontSize, dlgDpi, 72);
        g_editFont.lfWeight = g_cfg.app.fontWeight;
        wcsncpy(g_editFont.lfFaceName, g_cfg.app.fontFace.c_str(), LF_FACESIZE - 1);
        InitIcc();
        SetUiFont(hwnd);
        CreateSettingsPages(hwnd);
        SyncAppearanceControls(g_pageAppearance);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        return WhiteStatic(wp);
    case WM_NOTIFY: {
        NMHDR* hdr = reinterpret_cast<NMHDR*>(lp);
        if (hdr->idFrom == 2001 && hdr->code == TCN_SELCHANGE) {
            int sel = TabCtrl_GetCurSel(g_tab);
            ShowPage(sel == 1 ? g_pageAppearance : (sel == 2 ? g_pageAbout : g_pageBasic));
            if (sel == 1) SyncAppearanceControls(g_pageAppearance);
        }
        return 0;
    }
    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT dis = reinterpret_cast<LPDRAWITEMSTRUCT>(lp);
        if (dis->CtlID < IDC_COL_FONT || dis->CtlID > IDC_COL_OVERTIME_BG) return FALSE;
        COLORREF c = *ColorSlot(static_cast<int>(dis->CtlID) - IDC_COL_FONT);
        if (!IsWindowEnabled(dis->hwndItem)) c = BlendColor(c, GetSysColor(COLOR_BTNFACE), 40);
        HBRUSH br = CreateSolidBrush(c); FillRect(dis->hDC, &dis->rcItem, br); DeleteObject(br);
        HBRUSH border = CreateSolidBrush(RGB(205, 205, 205));
        FrameRect(dis->hDC, &dis->rcItem, border); DeleteObject(border);
        int lum = (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000;
        SetTextColor(dis->hDC, lum > 140 ? RGB(32, 32, 32) : RGB(255, 255, 255));
        SetBkMode(dis->hDC, TRANSPARENT);
        HFONT oldBtnFont = g_uiFont ? static_cast<HFONT>(SelectObject(dis->hDC, g_uiFont)) : nullptr;
        if (dis->rcItem.bottom - dis->rcItem.top > Ui(50)) {
            RECT textRect = dis->rcItem;
            textRect.top += Ui(10);
            DrawTextW(dis->hDC, L"闪烁\r\n背景\r\n颜色", -1, &textRect, DT_CENTER | DT_VCENTER);
        } else {
            wchar_t label[40] = {0};
            GetWindowTextW(dis->hwndItem, label, 40);
            DrawTextW(dis->hDC, label, -1, &dis->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        if (oldBtnFont) SelectObject(dis->hDC, oldBtnFont);
        return TRUE;
    }
    case WM_HSCROLL: {
        HWND tb = reinterpret_cast<HWND>(lp);
        bool isBg = tb == GetDlgItem(g_pageAppearance, IDC_SLIDER_BG);
        if (isBg || tb == GetDlgItem(g_pageAppearance, IDC_SLIDER_TEXT)) {
            SetIntText(g_pageAppearance, isBg ? IDC_LBL_BG : IDC_LBL_TEXT,
                       SliderPos(g_pageAppearance, isBg ? IDC_SLIDER_BG : IDC_SLIDER_TEXT));
            ApplyAppearanceFromControls(g_pageAppearance);
        }
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (code == CBN_SELCHANGE && id == IDC_CMB_SCHEME) { OnSchemeSelChange(); return 0; }
        if (code == CBN_SELCHANGE && id == IDC_CMB_SHAPE) {
            ApplyAppearanceFromControls(g_pageAppearance);
            return 0;
        }
        if (code == BN_CLICKED && id == IDC_BTN_SCHEME_SAVE) { OnSchemeSave(hwnd); return 0; }
        if (code == BN_CLICKED && id == IDC_BTN_SCHEME_DEL) { OnSchemeDelete(hwnd); return 0; }
        if (code == BN_CLICKED && id >= IDC_COL_FONT && id <= IDC_COL_OVERTIME_BG) {
            OnColorButton(hwnd, id);
            return 0;
        }
        if (code == BN_CLICKED && id == IDC_BTN_FONT) { OnFontButton(hwnd); return 0; }
        if (code == BN_CLICKED && (id == IDC_CHK_FIXEDWIN || id == IDC_CHK_FIXEDFONT)) {
            RefreshAppearancePreview(g_pageAppearance);
            ApplyAppearanceFromControls(g_pageAppearance);
            return 0;
        }
        if (id == IDC_BTN_SAVE) { OnSaveClicked(hwnd); return 0; }
        if (id == IDC_BTN_CANCEL) { RestoreSettingsSnapshot(); DestroyWindow(hwnd); return 0; }
        break;
    }
    case WM_CLOSE:
        RestoreSettingsSnapshot();
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        g_hwndSettings = g_tab = g_pageBasic = g_pageAppearance = g_pageAbout = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
// ---- 主窗：菜单、热键、拖动、消息循环 ----
static void ShowMenu(HWND anchor, POINT pt) {
    HMENU menu = CreatePopupMenu();
    const struct { int id; const wchar_t* label; int vk; bool check; } items[] = {
        {IDM_TOGGLE, L"开始 / 暂停", g_cfg.hotkeyStart, false},
        {IDM_RESET, L"重置", g_cfg.hotkeyReset, false},
        {IDM_MODE, L"切换倒计时 / 正计时", g_cfg.hotkeyMode, false},
        {IDM_MIRROR, L"扩展屏同步镜像", g_cfg.hotkeyMirror, true},
    };
    wchar_t label[128] = {0};
    for (const auto& it : items) {
        wsprintfW(label, L"%s (%s)", it.label, FormatHotkey(it.vk).c_str());
        AppendMenuW(menu, MF_STRING | (it.check && g_cfg.mirrorOnExtended ? MF_CHECKED : 0), it.id, label);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    wsprintfW(label, L"设置 (%s)", FormatHotkey(g_cfg.hotkeySettings).c_str());
    AppendMenuW(menu, MF_STRING, IDM_SETTINGS, label);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"退出 (Alt+F4)");
    ClientToScreen(anchor, &pt);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_hwndMain, nullptr);
    DestroyMenu(menu);
}
static void HandleCommand(int id) {
    switch (id) {
    case IDM_TOGGLE: ToggleTimer(); break;
    case IDM_RESET: ResetTimer(); break;
    case IDM_MODE: ToggleMode(); break;
    case IDM_MIRROR:
        g_cfg.mirrorOnExtended = !g_cfg.mirrorOnExtended;
        SaveConfig();
        RebuildMirrorWindow();
        break;
    case IDM_SETTINGS:
        if (!g_hwndSettings) {
            g_hwndSettings = CreateWindowExW(WS_EX_DLGMODALFRAME, kSettingsClass,
                L"SlideTimer 设置", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                CW_USEDEFAULT, CW_USEDEFAULT, Ui(556), Ui(505), nullptr, nullptr, g_hInst, nullptr);
            if (g_hwndSettings) ShowWindow(g_hwndSettings, SW_SHOW);
        }
        break;
    case IDM_EXIT:
        if (g_hwndMain) DestroyWindow(g_hwndMain);
        break;
    }
}
static LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: return 0;
    case WM_TIMER:
        if (hwnd == g_hwndMain && wp == ID_TIMER_UI) OnUiTick();
        return 0;
    case WM_APP_FS_STATE: {
        DetectEvent ev;
        {
            std::lock_guard<std::mutex> lock(g_detectedIdMutex);
            if (!g_detectedQueue.empty()) { ev = g_detectedQueue.front(); g_detectedQueue.pop_front(); }
        }
        if (hwnd == g_hwndMain)
            HandlePresentationState(ev.fs, ev.id, ev.pptDone, ev.slidePos, ev.slideCount);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        RenderClockWindow(hwnd);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
        g_dragging = true; g_dragOffset = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        SetCapture(hwnd);
        return 0;
    case WM_MOUSEMOVE:
        if (g_dragging) {
            POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ClientToScreen(hwnd, &pt);
            SetWindowPos(hwnd, HWND_TOPMOST, pt.x - g_dragOffset.x, pt.y - g_dragOffset.y,
                         0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        }
        return 0;
    case WM_LBUTTONUP:
        if (g_dragging) { g_dragging = false; ReleaseCapture(); }
        return 0;
    case WM_RBUTTONUP:
        ShowMenu(hwnd, {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 0;
    case WM_HOTKEY:
        if (hwnd == g_hwndMain) {
            if (wp == 1) ToggleTimer(); else if (wp == 2) ResetTimer();
            else if (wp == 3) ToggleMode(); else if (wp == 4) HandleCommand(IDM_MIRROR);
            else if (wp == 5) HandleCommand(IDM_SETTINGS);
        }
        return 0;
    case WM_COMMAND: HandleCommand(LOWORD(wp)); return 0;
    case WM_DISPLAYCHANGE:
        if (hwnd == g_hwndMain) RebuildMirrorWindow();
        return 0;
    case WM_DESTROY:
        if (hwnd == g_hwndMirror) { g_hwndMirror = nullptr; return 0; }
        if (g_hwndSettings) DestroyWindow(g_hwndSettings);
        KillTimer(hwnd, ID_TIMER_UI);
        if (g_detectStopEvent) SetEvent(g_detectStopEvent);
        if (g_detectThread) {
            WaitForSingleObject(g_detectThread, 3000);
            CloseHandle(g_detectThread); g_detectThread = nullptr;
        }
        if (g_detectStopEvent) { CloseHandle(g_detectStopEvent); g_detectStopEvent = nullptr; }
        for (int id = 1; id <= 5; ++id) UnregisterHotKey(hwnd, id);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    g_hInst = hInst;
    // Per-Monitor DPI-Aware V2，避免系统把 96 DPI 位图拉伸导致文字发虚
    typedef BOOL (WINAPI *PFN_SetDpiAwarenessContext)(void*);
    auto pSetDpiCtx = reinterpret_cast<PFN_SetDpiAwarenessContext>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext"));
    if (pSetDpiCtx) pSetDpiCtx(reinterpret_cast<void*>(static_cast<INT_PTR>(-4)));
    else SetProcessDPIAware();
    g_uiDpi = WindowDpi(nullptr);
    CoInitialize(nullptr);
    GdiplusStartupInput gdiplusStartupInput;
    GdiplusStartup(&g_gdiplusToken, &gdiplusStartupInput, nullptr);
    g_uiFont = CreateFontW(-Ui(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    g_uiWhiteBrush = CreateSolidBrush(RGB(255, 255, 255));
    LoadConfig();
    WIN32_FILE_ATTRIBUTE_DATA fad = {};
    if (!GetFileAttributesExW(g_cfg.iniPath.c_str(), GetFileExInfoStandard, &fad) ||
        (fad.nFileSizeLow == 0 && fad.nFileSizeHigh == 0)) SaveConfig();
    InitIcc();
    const struct { const wchar_t* name; WNDPROC proc; HBRUSH bg; } kClasses[] = {
        {kMainClass, MainProc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH))},
        {kSettingsClass, SettingsProc, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH))},
        {kPageClass, PageProc, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH))},
        {kNameClass, NameDialogProc, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH))},
    };
    for (const auto& cls : kClasses) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = cls.proc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = cls.bg;
        wc.lpszClassName = cls.name;
        RegisterClassExW(&wc);
    }
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    int dpi = WindowDpi(nullptr);
    int winW = MulDiv(g_cfg.app.winWidth, dpi, 96), winH = MulDiv(g_cfg.app.winHeight, dpi, 96);
    g_hwndMain = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        kMainClass, L"SlideTimer", WS_POPUP | WS_VISIBLE,
        mi.rcWork.right - winW - MulDiv(20, dpi, 96), mi.rcWork.top + MulDiv(40, dpi, 96),
        winW, winH, nullptr, nullptr, hInst, nullptr);
    if (!g_hwndMain) { CoUninitialize(); return 1; }
    SetTimer(g_hwndMain, ID_TIMER_UI, 100, nullptr);
    ApplyVisualConfig();
    ApplyHotkeys();
    RebuildMirrorWindow();
    g_detectStopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (g_detectStopEvent) g_detectThread = CreateThread(nullptr, 0, DetectThreadProc, nullptr, 0, nullptr);
    ShowWindow(g_hwndMain, nCmdShow);
    UpdateWindow(g_hwndMain);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (g_uiFont) DeleteObject(g_uiFont);
    if (g_uiWhiteBrush) DeleteObject(g_uiWhiteBrush);
    if (g_gdiplusToken) GdiplusShutdown(g_gdiplusToken);
    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
