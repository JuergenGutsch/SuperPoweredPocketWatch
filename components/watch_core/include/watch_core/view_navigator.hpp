#pragma once

// Which view the user has swiped to: the clock, or the status view to its
// right (swipe left to get there, swipe right to go back). Nova's AI screen
// is not a view; it takes over temporarily and ends on the clock.

#include <cstdint>
#include <cstdlib>
#include <optional>

namespace watch_core {

enum class View : std::uint8_t { Clock, Status };
enum class Swipe : std::uint8_t { Left, Right };

// A horizontal swipe from the finger's travel between touching down and lifting
// (screen pixels, x grows to the right): at least 80 px sideways and clearly
// more sideways than up/down. Anything else is a tap or a vertical movement.
inline std::optional<Swipe> detect_swipe(int dx, int dy) {
    constexpr int kMinTravel = 80;
    if (std::abs(dx) < kMinTravel || std::abs(dx) * 2 < std::abs(dy) * 3) {
        return std::nullopt;
    }
    return dx < 0 ? Swipe::Left : Swipe::Right;
}

class ViewNavigator {
public:
    View view() const { return view_; }

    // `allowed`: false while the screen is dark or Nova is shown. Returns true
    // if the view changed.
    bool swipe(Swipe direction, bool allowed) {
        if (!allowed) {
            return false;
        }
        if (view_ == View::Clock && direction == Swipe::Left) {
            view_ = View::Status;
            return true;
        }
        if (view_ == View::Status && direction == Swipe::Right) {
            view_ = View::Clock;
            return true;
        }
        return false;
    }

    // Back to the clock (screen went dark, Nova takes over). True if changed.
    bool reset() {
        const bool changed = view_ != View::Clock;
        view_ = View::Clock;
        return changed;
    }

private:
    View view_ = View::Clock;
};

}  // namespace watch_core
