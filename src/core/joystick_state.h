#pragma once
#include <windows.h>
#include <vector>
#include <array>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
struct HidScanInfo;
bool SameJoystickIdentity(const HidScanInfo& selected, const HidScanInfo& expected);

struct HidJoystickVisualState {
    bool valid = false;
    bool stale = false;
    bool descriptor_only = false;

    bool x_present = false;
    LONG x_raw = 0;
    LONG x_min = 0;
    LONG x_max = 0;
    int x_norm = 500;

    bool y_present = false;
    LONG y_raw = 0;
    LONG y_min = 0;
    LONG y_max = 0;
    int y_norm = 500;

    bool z_present = false;
    LONG z_raw = 0;
    LONG z_min = 0;
    LONG z_max = 0;
    int z_norm = 500;

    bool rz_present = false;
    LONG rz_raw = 0;
    LONG rz_min = 0;
    LONG rz_max = 0;
    int rz_norm = 500;

    bool pov_present = false;
    LONG pov_raw = 0;
    LONG pov_min = 0;
    LONG pov_max = 0;
    bool pov_centered = true;
    int pov_degrees = -1;

    std::vector<unsigned char> buttons;
    std::vector<unsigned char> buttons_known;
    std::array<ULONGLONG, 5> axis_ticks{};
    std::vector<ULONGLONG> button_ticks;
};
void ExpireJoystickSamples(HidJoystickVisualState* state, ULONGLONG now);

namespace joystick {
constexpr size_t kDisplayBytes = 64;
constexpr size_t kDisplayRows = 10;
constexpr size_t kMaxReportBytes = 4097; // Includes the Windows report-ID slot.
constexpr size_t kMaxButtons = 256;
constexpr size_t kMaxCapabilities = 512;

struct RawFrame {
    std::array<unsigned char, kDisplayBytes> data{};
    size_t length = 0;
    bool truncated = false;
    std::wstring timestamp;
};

// Only complete Windows HID reports become measurements. Display padding is not data.
bool MakeFrame(const std::vector<unsigned char>& report, size_t expected, RawFrame* frame);

struct CaptureBatch {
    uint64_t generation = 0;
    uint64_t received = 0;
    uint64_t rejected = 0;
    uint64_t display_evicted = 0;
    ULONGLONG last_rx_tick = 0;
    HidJoystickVisualState visual;
    std::deque<RawFrame> frames;
    std::wstring error;
    bool log_failed = false;
};

// A bounded mailbox, independent of HWND lifetime and UI drain frequency.
class CaptureMailbox {
public:
    explicit CaptureMailbox(uint64_t generation) { state_.generation = generation; }
    void Publish(RawFrame frame, const HidJoystickVisualState& visual, ULONGLONG tick);
    void Reject();
    void Fail(const std::wstring& error, bool log_failure = false);
    CaptureBatch Drain();
private:
    std::mutex mutex_;
    CaptureBatch state_;
};
}


int NormalizeToThousand(LONG raw, LONG min_value, LONG max_value);
int PovToDegrees(LONG raw, LONG logical_min, LONG logical_max);

std::wstring PovText(const HidJoystickVisualState& state);
