#include "../src/PreciseTimer.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <thread>

using namespace slidetime;
using std::chrono::milliseconds;

int main() {
    PreciseTimer t;
    assert(t.state() == State::Stopped);
    assert(t.mode() == Mode::Countdown);
    assert(t.DurationMs() == 15 * 60 * 1000LL);
    assert(t.Remaining().count() == t.DurationMs());

    t.SetDurationMs(10000);
    assert(t.Remaining().count() == 10000);
    t.Start();
    assert(t.state() == State::Running);
    std::this_thread::sleep_for(milliseconds(120));
    assert(t.Elapsed().count() >= 100 && t.Elapsed().count() < 1000);
    assert(t.Remaining().count() <= 9900);

    t.Pause();
    assert(t.state() == State::Paused);
    long long pausedAt = t.Elapsed().count();
    std::this_thread::sleep_for(milliseconds(150));
    assert(t.Elapsed().count() == pausedAt);

    t.Resume();
    assert(t.state() == State::Running);
    std::this_thread::sleep_for(milliseconds(120));
    assert(t.Elapsed().count() >= pausedAt + 100);

    t.Reset();
    assert(t.state() == State::Stopped);
    assert(t.Elapsed().count() == 0);
    assert(t.Remaining().count() == 10000);

    t.SetMode(Mode::CountUp);
    t.Start();
    std::this_thread::sleep_for(milliseconds(120));
    assert(!t.IsOvertime());
    assert(t.Elapsed().count() >= 100);

    t.SetDurationMs(50);
    t.SetMode(Mode::Countdown);
    t.Reset();
    t.Start();
    std::this_thread::sleep_for(milliseconds(120));
    assert(t.IsOvertime());
    assert(t.Remaining().count() < 0);

    std::puts("All PreciseTimer tests passed.");
    return 0;
}
