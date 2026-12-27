#pragma once

#include <chrono>

namespace slidetime {

enum class Mode { Countdown = 0, CountUp = 1 };
enum class State { Stopped = 0, Running = 1, Paused = 2 };

// Monotonic-clock timer. Stores an anchor time point plus accumulated elapsed
// time instead of decrementing a counter on every tick, so sleep / frame drops
// / system clock changes never cause drift.
class PreciseTimer {
public:
    using Clock = std::chrono::steady_clock;
    using Ms = std::chrono::milliseconds;

    void SetDurationMs(long long ms) {
        duration_ = Ms(ms > 0 ? ms : 0);
    }

    long long DurationMs() const { return duration_.count(); }

    void SetMode(Mode mode) { mode_ = mode; }
    Mode mode() const { return mode_; }
    State state() const { return state_; }

    void Start() {
        if (state_ == State::Running) return;
        anchor_ = Clock::now();
        state_ = State::Running;
    }

    void Pause() {
        if (state_ != State::Running) return;
        accumulated_ += ElapsedInCurrentRun();
        state_ = State::Paused;
    }

    void Resume() {
        if (state_ == State::Paused) Start();
    }

    void Toggle() {
        if (state_ == State::Running) Pause();
        else Start();
    }

    void Reset() {
        accumulated_ = Ms(0);
        state_ = State::Stopped;
    }

    Ms Elapsed() const {
        long long total = accumulated_.count();
        if (state_ == State::Running) total += ElapsedInCurrentRun().count();
        return Ms(total);
    }

    // Negative means overtime in Countdown mode.
    Ms Remaining() const { return duration_ - Elapsed(); }

    bool IsOvertime() const {
        return mode_ == Mode::Countdown && Remaining().count() < 0;
    }

private:
    Ms ElapsedInCurrentRun() const {
        if (state_ != State::Running) return Ms(0);
        auto d = std::chrono::duration_cast<Ms>(Clock::now() - anchor_);
        return d.count() > 0 ? d : Ms(0);
    }

    Ms duration_{15 * 60 * 1000LL};
    Ms accumulated_{0};
    Clock::time_point anchor_{};
    State state_ = State::Stopped;
    Mode mode_ = Mode::Countdown;
};

} // namespace slidetime
