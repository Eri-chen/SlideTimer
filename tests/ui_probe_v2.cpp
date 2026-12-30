#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static std::wstring IniPath() {
    wchar_t path[MAX_PATH] = {0};
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring full(n > 0 && n < MAX_PATH ? path : L"");
    size_t slash = full.find_last_of(L"\\/");
    std::wstring dir = slash == std::wstring::npos ? L"." : full.substr(0, slash);
    return dir + L"\\settings.ini";
}

static std::vector<BYTE> ReadFileBytes(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    DWORD sz = GetFileSize(h, nullptr);
    std::vector<BYTE> data(sz);
    DWORD rd = 0;
    ReadFile(h, data.data(), sz, &rd, nullptr);
    CloseHandle(h);
    return data;
}

static int IniInt(const wchar_t* key, int def) {
    return static_cast<int>(GetPrivateProfileIntW(L"Settings", key, def, IniPath().c_str()));
}

int wmain() {
    INITCOMMONCONTROLSEX icc = {};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_TAB_CLASSES;
    InitCommonControlsEx(&icc);

    const wchar_t* exe = L"SlideTimer.exe";  // 在仓库根目录运行
    STARTUPINFOW si = {};
    PROCESS_INFORMATION pi = {};
    si.cb = sizeof(si);
    if (!CreateProcessW(exe, nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        printf("CreateProcess failed\n");
        return 1;
    }
    HWND main = nullptr;
    for (int i = 0; i < 60 && !main; ++i) {
        main = FindWindowW(L"SlideTimerMain", nullptr);
        Sleep(100);
    }
    if (!main) { printf("main not found\n"); TerminateProcess(pi.hProcess, 0); return 2; }

    // 主窗出现后，EXE 同目录的 settings.ini 应已就绪
    std::vector<BYTE> iniBefore = ReadFileBytes(IniPath());
    bool iniCreated = !iniBefore.empty();
    printf("ini_before=%zu bytes created=%d\n", iniBefore.size(), iniCreated ? 1 : 0);

    // 主窗位置：右上角留边（与原版一致的几何断言）
    RECT wr = {};
    GetWindowRect(main, &wr);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    int dur = IniInt(L"DurationSec", 900);
    printf("win=%ldx%ld right=%ld monright=%ld\n",
           wr.right - wr.left, wr.bottom - wr.top, wr.right, mi.rcWork.right);

    SendMessageW(main, WM_COMMAND, 4003, 0);  // 打开设置
    HWND settings = nullptr;
    for (int i = 0; i < 40 && !settings; ++i) {
        settings = FindWindowW(L"SlideTimerSettings", nullptr);
        Sleep(100);
    }
    if (!settings) { printf("settings not found\n"); TerminateProcess(pi.hProcess, 0); return 3; }

    HWND tab = FindWindowExW(settings, nullptr, WC_TABCONTROL, nullptr);
    int tabCount = tab ? TabCtrl_GetItemCount(tab) : 0;
    printf("tab_count=%d\n", tabCount);

    // 基础页数值与 INI 一致
    HWND pageBasic = FindWindowExW(settings, nullptr, L"SlideTimerPage", nullptr);
    wchar_t buf[64] = {0};
    GetWindowTextW(GetDlgItem(pageBasic, 1001), buf, 64);
    printf("duration_edit=%ls ini=%d\n", buf, dur);
    bool durOk = _wtoi(buf) == dur;

    // 点击第 3 页签
    RECT trc = {};
    GetWindowRect(tab, &trc);
    int scale = (trc.right - trc.left) / 540;
    if (scale < 1) scale = 1;
    SetForegroundWindow(settings);
    INPUT inputs[2] = {};
    inputs[0].type = INPUT_MOUSE;
    inputs[0].mi.dx = (trc.left + 155 * scale) * 65536 / GetSystemMetrics(SM_CXSCREEN);
    inputs[0].mi.dy = (trc.top + 15 * scale) * 65536 / GetSystemMetrics(SM_CYSCREEN);
    inputs[0].mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE;
    inputs[1].type = INPUT_MOUSE;
    inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTDOWN | MOUSEEVENTF_LEFTUP;
    SendInput(2, inputs, sizeof(INPUT));
    Sleep(300);
    printf("cur_sel=%d\n", TabCtrl_GetCurSel(tab));

    // 找到功能介绍页与其只读文本
    HWND pageAbout = nullptr;
    HWND page = nullptr;
    while ((page = FindWindowExW(settings, page, L"SlideTimerPage", nullptr)) != nullptr) {
        HWND edit = FindWindowExW(page, nullptr, L"EDIT", nullptr);
        if (edit && GetDlgCtrlID(edit) == 2005) { pageAbout = page; break; }
    }
    wchar_t about[2048] = {0};
    if (pageAbout) {
        GetWindowTextW(FindWindowExW(pageAbout, nullptr, L"EDIT", nullptr), about, 2048);
    }
    bool aboutOk = pageAbout && IsWindowVisible(pageAbout) &&
        wcsstr(about, L"1. 单文件运行") && wcsstr(about, L"6. 显示与操作") &&
        wcsstr(about, L"工作学习---凝碧") && wcsstr(about, L"日常提醒---素映") &&
        !wcsstr(about, L"实验室白") && !wcsstr(about, L"中国红") &&
        wcsstr(about, L"版权所有 © 2026 chenm") && wcsstr(about, L"GPL-3.0") &&
        !wcsstr(about, L"禁止任何商业使用") && !wcsstr(about, L"参考说明");
    printf("about_visible=%d about_ok=%d\n",
           pageAbout && IsWindowVisible(pageAbout) ? 1 : 0, aboutOk ? 1 : 0);

    // 外观页滑块与 INI 一致（点击第 2 页签）
    inputs[0].mi.dx = (trc.left + 95 * scale) * 65536 / GetSystemMetrics(SM_CXSCREEN);
    SendInput(2, inputs, sizeof(INPUT));
    Sleep(300);
    HWND pageAppearance = nullptr;
    page = nullptr;
    while ((page = FindWindowExW(settings, page, L"SlideTimerPage", nullptr)) != nullptr) {
        if (GetDlgItem(page, 1050)) { pageAppearance = page; break; }
    }
    int bgPos = static_cast<int>(SendMessageW(GetDlgItem(pageAppearance, 1057), TBM_GETPOS, 0, 0));
    int txtPos = static_cast<int>(SendMessageW(GetDlgItem(pageAppearance, 1058), TBM_GETPOS, 0, 0));
    printf("slider_bg=%d ini=%d slider_text=%d ini=%d cur_sel=%d\n",
           bgPos, IniInt(L"BgOpacity", 80), txtPos, IniInt(L"TextOpacity", 100),
           TabCtrl_GetCurSel(tab));
    bool sliderOk = bgPos == IniInt(L"BgOpacity", 80) && txtPos == IniInt(L"TextOpacity", 100);

    // 配色方案下拉：5 个内置方案 + 命名方案 + 自定义配置
    HWND cmbScheme = GetDlgItem(pageAppearance, 1050);
    const wchar_t* kBuiltinNames[5] = {
        L"工作学习---凝碧", L"庆典促销---流丹", L"商务办公---天朗",
        L"深夜专注---玄渊", L"日常提醒---素映"
    };
    int schemeCount = cmbScheme ? static_cast<int>(SendMessageW(cmbScheme, CB_GETCOUNT, 0, 0)) : 0;
    bool schemeOk = schemeCount >= 6;
    for (int i = 0; i < 5 && schemeOk; ++i) {
        wchar_t s[128] = {0};
        SendMessageW(cmbScheme, CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(s));
        schemeOk = wcscmp(s, kBuiltinNames[i]) == 0;
    }
    wchar_t lastScheme[128] = {0};
    if (schemeCount > 0)
        SendMessageW(cmbScheme, CB_GETLBTEXT, schemeCount - 1, reinterpret_cast<LPARAM>(lastScheme));
    schemeOk = schemeOk && wcscmp(lastScheme, L"自定义配置") == 0;
    printf("scheme_count=%d scheme_ok=%d\n", schemeCount, schemeOk ? 1 : 0);

    // 关闭设置并退出程序
    SendMessageW(settings, WM_CLOSE, 0, 0);
    Sleep(200);
    SendMessageW(main, WM_COMMAND, 4004, 0);
    WaitForSingleObject(pi.hProcess, 5000);

    std::vector<BYTE> iniAfter = ReadFileBytes(IniPath());
    bool iniSame = iniBefore == iniAfter;
    printf("ini_after=%zu identical=%d\n", iniAfter.size(), iniSame ? 1 : 0);

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    bool pass = iniCreated && tabCount == 3 && durOk && aboutOk && sliderOk && schemeOk && iniSame;
    printf("RESULT=%s\n", pass ? "PASS" : "FAIL");
    return pass ? 0 : 9;
}
