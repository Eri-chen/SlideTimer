#define wWinMain SlideTimer_wWinMain_unused
#include "../src/SlideTimer.cpp"
#undef wWinMain

#include <cassert>
#include <chrono>
#include <cstdio>
#include <thread>

using std::chrono::milliseconds;

int main() {
    g_cfg.durationSec = 30;
    g_cfg.startGraceSec = 0;
    g_cfg.autoDetectFullscreen = true;
    g_cfg.playSound = false;
    g_timer.SetDurationMs(30000);
    g_timer.SetMode(Mode::Countdown);

    // 1) 进入全屏 A：退出宽限为 0，立即自动开始
    HandlePresentationState(true, L"PPT:A.pptx");
    assert(g_timer.state() == slidetime::State::Running);
    std::this_thread::sleep_for(milliseconds(1200));
    long long remA = g_timer.Remaining().count();
    assert(remA < 29000 && remA > 27500);

    // 2) 退出全屏立即停止计时（无退出宽限）
    HandlePresentationState(false, L"");
    assert(g_timer.state() == slidetime::State::Paused);
    long long pausedA = g_timer.Remaining().count();
    std::this_thread::sleep_for(milliseconds(300));
    assert(g_timer.Remaining().count() == pausedA);

    // 3) 短时假退出后重新打开同一文件：恢复计时而非归零
    HandlePresentationState(true, L"PPT:A.pptx");
    assert(g_timer.state() == slidetime::State::Running);
    assert(std::llabs(g_timer.Remaining().count() - pausedA) < 300);

    std::this_thread::sleep_for(milliseconds(600));
    HandlePresentationState(false, L"");
    assert(g_timer.state() == slidetime::State::Paused);

    // 4) 短时假退出后打开另一文件：重置为 30 秒
    HandlePresentationState(true, L"PPT:B.pptx");
    assert(g_timer.state() == slidetime::State::Running);
    assert(g_timer.Remaining().count() > 29000);

    std::this_thread::sleep_for(milliseconds(600));
    HandlePresentationState(false, L"");
    assert(g_timer.state() == slidetime::State::Paused);

    // 5) 同一文件但假退出超过 15 秒：也必须重置
    g_fullscreenEndedAt = GetTickCount() - 16000;
    HandlePresentationState(true, L"PPT:B.pptx");
    assert(g_timer.state() == slidetime::State::Running);
    assert(g_timer.Remaining().count() > 29000);

    // 6) 退出全屏超过 15 秒且未重新进入：UI tick 自动重置为默认时长
    HandlePresentationState(false, L"");
    assert(g_timer.state() == slidetime::State::Paused);
    g_fullscreenEndedAt = GetTickCount() - 16000;
    OnUiTick();
    assert(g_timer.state() == slidetime::State::Stopped);
    assert(g_timer.Remaining().count() == 30000);
    assert(g_fullscreenEndedAt == 0);
    assert(g_suspendedPresentationId.empty());

    // 7) 启动宽限：进入全屏后延迟开始，宽限内退出不记录假退出
    g_cfg.startGraceSec = 1;
    HandlePresentationState(true, L"PPT:C.pptx");
    assert(g_pendingStart);
    assert(g_timer.state() == slidetime::State::Stopped);
    HandlePresentationState(false, L"");
    assert(g_pendingStart);
    assert(g_fullscreenEndedAt == 0);
    assert(g_timer.state() == slidetime::State::Stopped);

    // 8) 启动宽限到期后由 UI tick 提交开始
    HandlePresentationState(true, L"PPT:C.pptx");
    assert(g_timer.state() == slidetime::State::Stopped);
    std::this_thread::sleep_for(milliseconds(1100));
    OnUiTick();
    assert(!g_pendingStart);
    assert(g_timer.state() == slidetime::State::Running);
    assert(g_timer.Remaining().count() > 28800);

    // 9) 回归：启动宽限 > 0 时，15 秒内重开原文件必须直接继续计时，不等待也不重置
    std::this_thread::sleep_for(milliseconds(600));
    HandlePresentationState(false, L"");
    assert(g_timer.state() == slidetime::State::Paused);
    long long pausedC = g_timer.Remaining().count();
    HandlePresentationState(true, L"PPT:C.pptx");
    assert(!g_pendingStart);
    assert(g_timer.state() == slidetime::State::Running);
    assert(std::llabs(g_timer.Remaining().count() - pausedC) < 300);

    // 10) 回归：启动宽限内检测抖动（退出后同文件重入），不得重新等待整个宽限或重置
    g_cfg.startGraceSec = 2;
    HandlePresentationState(false, L"");
    g_fullscreenEndedAt = GetTickCount() - 16000;
    OnUiTick();  // 归零并清空挂起
    assert(g_timer.state() == slidetime::State::Stopped);
    HandlePresentationState(true, L"PPT:D.pptx");
    assert(g_pendingStart);
    std::this_thread::sleep_for(milliseconds(500));
    HandlePresentationState(false, L"");
    assert(g_pendingStart);
    std::this_thread::sleep_for(milliseconds(500));
    HandlePresentationState(true, L"PPT:D.pptx");
    assert(g_pendingStart);
    std::this_thread::sleep_for(milliseconds(1100));  // 距首次进入已 2.1s > 2s
    OnUiTick();
    assert(!g_pendingStart);
    assert(g_timer.state() == slidetime::State::Running);
    assert(g_timer.Remaining().count() > 29000);

    // 11) 启动宽限 > 0 时，短时假退出后打开不同文件：立即重置并重新走宽限
    std::this_thread::sleep_for(milliseconds(400));
    HandlePresentationState(false, L"");
    assert(g_timer.state() == slidetime::State::Paused);
    HandlePresentationState(true, L"PPT:E.pptx");
    assert(g_pendingStart);
    assert(g_timer.state() == slidetime::State::Stopped);
    assert(g_timer.Remaining().count() == 30000);
    std::this_thread::sleep_for(milliseconds(2100));
    OnUiTick();
    assert(g_timer.state() == slidetime::State::Running);
    assert(g_timer.Remaining().count() > 29500);

    // 12) 正常播放完毕（COM ppSlideShowDone）：立即归零，不等待 15 秒
    g_cfg.startGraceSec = 0;
    HandlePresentationState(true, L"PPT:F.pptx", false, 3, 20);
    assert(g_timer.state() == slidetime::State::Running);
    std::this_thread::sleep_for(milliseconds(500));
    HandlePresentationState(false, L"", true, 0, 0);
    assert(g_timer.state() == slidetime::State::Stopped);
    assert(g_timer.Remaining().count() == 30000);
    assert(g_fullscreenEndedAt == 0);
    assert(g_suspendedPresentationId.empty());

    // 13) 正常播放完毕（已到最后一页）：立即归零，不等待 15 秒
    HandlePresentationState(true, L"PPT:G.pptx", false, 10, 10);
    assert(g_timer.state() == slidetime::State::Running);
    std::this_thread::sleep_for(milliseconds(500));
    HandlePresentationState(false, L"", false, 0, 0);
    assert(g_timer.state() == slidetime::State::Stopped);
    assert(g_timer.Remaining().count() == 30000);
    assert(g_fullscreenEndedAt == 0);

    // 14) 宽限期内打开新文件：先立即重置时间，再按启动宽限重新等待
    g_cfg.startGraceSec = 1;
    HandlePresentationState(true, L"PPT:H.pptx");
    assert(g_pendingStart);
    assert(g_timer.state() == slidetime::State::Stopped);
    std::this_thread::sleep_for(milliseconds(400));
    HandlePresentationState(true, L"PPT:I.pptx");
    assert(g_pendingStart);
    assert(g_pendingId == L"PPT:I.pptx");
    assert(g_timer.state() == slidetime::State::Stopped);
    assert(g_timer.Remaining().count() == 30000);
    std::this_thread::sleep_for(milliseconds(600));  // 距新文件仅 0.6s < 1s
    OnUiTick();
    assert(g_pendingStart);
    assert(g_timer.state() == slidetime::State::Stopped);
    std::this_thread::sleep_for(milliseconds(600));  // 距新文件 1.2s > 1s
    OnUiTick();
    assert(!g_pendingStart);
    assert(g_timer.state() == slidetime::State::Running);
    assert(g_timer.Remaining().count() > 29500);

    // 15) 假退出恢复窗口改为 1 秒（可配置，不再固化 15 秒）
    g_cfg.startGraceSec = 0;
    g_cfg.falseExitGraceSec = 1;
    ResetTimer();
    HandlePresentationState(true, L"PPT:K.pptx");
    assert(g_timer.state() == slidetime::State::Running);
    std::this_thread::sleep_for(milliseconds(400));
    HandlePresentationState(false, L"");
    assert(g_timer.state() == slidetime::State::Paused);
    long long pausedK = g_timer.Remaining().count();
    HandlePresentationState(true, L"PPT:K.pptx");  // <1s 同文件恢复
    assert(g_timer.state() == slidetime::State::Running);
    assert(std::llabs(g_timer.Remaining().count() - pausedK) < 300);
    std::this_thread::sleep_for(milliseconds(400));
    HandlePresentationState(false, L"");
    assert(g_timer.state() == slidetime::State::Paused);
    std::this_thread::sleep_for(milliseconds(1100));  // 超过 1s 窗口
    HandlePresentationState(true, L"PPT:K.pptx");
    assert(g_timer.state() == slidetime::State::Running);
    assert(g_timer.Remaining().count() > 29500);  // 已重置为默认时长

    // 16) 五个内置配色方案的名称与色值
    struct ExpectedPalette { const wchar_t* name; COLORREF bg; COLORREF font; };
    const ExpectedPalette expected[] = {
        {L"工作学习---凝碧", RGB(0x1E, 0x2A, 0x38), RGB(0xFF, 0xFF, 0xFF)},
        {L"庆典促销---流丹", RGB(0xC6, 0x28, 0x28), RGB(0xD4, 0xAF, 0x37)},
        {L"商务办公---天朗", RGB(0x3B, 0x7E, 0xA1), RGB(0xFF, 0xFF, 0xFF)},
        {L"深夜专注---玄渊", RGB(0x0F, 0x3D, 0x63), RGB(0xFF, 0xFF, 0xFF)},
        {L"日常提醒---素映", RGB(0xF0, 0xF0, 0xF0), RGB(0xD9, 0x1E, 0x18)},
    };
    assert(kBuiltinCount == 5 && kCustomSchemeValue == 5);
    for (int i = 0; i < kBuiltinCount; ++i) {
        assert(wcscmp(kBuiltinPalettes[i].name, expected[i].name) == 0);
        ApplyBuiltinPalette(i);
        assert(g_cfg.app.bgColor == expected[i].bg);
        assert(g_cfg.app.fontColor == expected[i].font);
    }

    std::puts("All presentation state tests passed.");
    return 0;
}
