#include "joystick_state.h"
#include <algorithm>
#include <utility>
#include "../hid/hid_scan.h"

bool SameJoystickIdentity(const HidScanInfo& selected, const HidScanInfo& expected) {
    return !expected.device_path.empty() && _wcsicmp(selected.device_path.c_str(), expected.device_path.c_str()) == 0 &&
        selected.vendor_id == expected.vendor_id && selected.product_id == expected.product_id &&
        selected.usage_page == expected.usage_page && selected.usage == expected.usage;
}

void ExpireJoystickSamples(HidJoystickVisualState* state, ULONGLONG now) {
    bool* fields[] = {&state->x_present, &state->y_present, &state->z_present, &state->rz_present, &state->pov_present};
    for (size_t i = 0; i < 5; ++i) {
        if (*fields[i] && now - state->axis_ticks[i] > 1000) { *fields[i] = false; state->stale = true; }
    }
    for (size_t i = 0; i < state->buttons_known.size(); ++i) {
        if (state->buttons_known[i] && (i >= state->button_ticks.size() || now - state->button_ticks[i] > 1000)) {
            state->buttons_known[i] = 0;
            state->stale = true;
        }
    }
    state->valid = state->x_present || state->y_present || state->z_present || state->rz_present || state->pov_present ||
        std::any_of(state->buttons_known.begin(), state->buttons_known.end(), [](unsigned char known) { return known != 0; });
}

int NormalizeToThousand(LONG raw, LONG min_value, LONG max_value) {
    if (max_value <= min_value) {
        return -1;
    }
    LONG clamped = raw;
    if (clamped < min_value) {
        clamped = min_value;
    }
    if (clamped > max_value) {
        clamped = max_value;
    }
    const double ratio = static_cast<double>(static_cast<int64_t>(clamped) - min_value) /
                         static_cast<double>(static_cast<int64_t>(max_value) - min_value);
    int normalized = static_cast<int>(ratio * 1000.0 + 0.5);
    if (normalized < 0) {
        normalized = 0;
    }
    if (normalized > 1000) {
        normalized = 1000;
    }
    return normalized;
}

int PovToDegrees(LONG raw, LONG logical_min, LONG logical_max) {
    if (logical_max <= logical_min) {
        return -1;
    }

    if (raw < logical_min || raw > logical_max) return -1;
    const int64_t span = static_cast<int64_t>(logical_max) - logical_min + 1;
    if (span == 4 || span == 8) {
        return static_cast<int>((static_cast<int64_t>(raw) - logical_min) * 360 / span);
    }

    int degrees = 0;
    if (logical_min == 0 && logical_max == 35999) degrees = static_cast<int>(raw / 100);
    else if (logical_min == 0 && logical_max == 359) degrees = static_cast<int>(raw);
    else return -1;
    degrees %= 360;
    if (degrees < 0) {
        degrees += 360;
    }
    return degrees;
}

bool joystick::MakeFrame(const std::vector<unsigned char>& report, size_t expected, RawFrame* frame) {
    if (!frame || expected < 2 || expected > kMaxReportBytes || report.size() != expected) return false;
    *frame = RawFrame{};
    frame->length = (std::min)(report.size() - 1, kDisplayBytes);
    frame->truncated = report.size() - 1 > kDisplayBytes;
    std::copy_n(report.begin() + 1, frame->length, frame->data.begin());
    return true;
}

void joystick::CaptureMailbox::Publish(RawFrame frame, const HidJoystickVisualState& visual, ULONGLONG tick) {
    std::lock_guard<std::mutex> guard(mutex_);
    if (state_.frames.size() == kDisplayRows) {
        state_.frames.pop_front();
        ++state_.display_evicted;
    }
    state_.frames.push_back(std::move(frame));
    state_.visual = visual;
    state_.last_rx_tick = tick;
    ++state_.received;
}

void joystick::CaptureMailbox::Reject() {
    std::lock_guard<std::mutex> guard(mutex_);
    ++state_.rejected;
    state_.visual.stale = true;
}

void joystick::CaptureMailbox::Fail(const std::wstring& error, bool log_failure) {
    std::lock_guard<std::mutex> guard(mutex_);
    state_.error = error;
    state_.log_failed = state_.log_failed || log_failure;
    if (!log_failure) state_.visual.stale = true;
}

joystick::CaptureBatch joystick::CaptureMailbox::Drain() {
    std::lock_guard<std::mutex> guard(mutex_);
    CaptureBatch out = state_;
    out.frames.swap(state_.frames);
    state_.frames.clear();
    state_.log_failed = false;
    return out;
}

std::wstring PovText(const HidJoystickVisualState& state) {
    if (!state.pov_present) return L"N/A";
    if (state.pov_centered || state.pov_degrees < 0) {
        return L"CENTER";
    }
    const int deg = state.pov_degrees % 360;
    if (deg >= 338 || deg < 23) {
        return L"N";
    }
    if (deg < 68) {
        return L"NE";
    }
    if (deg < 113) {
        return L"E";
    }
    if (deg < 158) {
        return L"SE";
    }
    if (deg < 203) {
        return L"S";
    }
    if (deg < 248) {
        return L"SW";
    }
    if (deg < 293) {
        return L"W";
    }
    return L"NW";
}
