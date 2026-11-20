#include "rx_capture.h"
#include <cwchar>

namespace {
std::wstring Timestamp() {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t value[32]{};
    swprintf_s(value, L"%02u:%02u:%02u.%03u", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    return value;
}

std::wstring HexPayload(const std::vector<unsigned char>& report) {
    static const wchar_t hex[] = L"0123456789ABCDEF";
    std::wstring out;
    out.reserve((report.size() - 1) * 3);
    for (size_t i = 1; i < report.size(); ++i) {
        if (i > 1) out += L' ';
        out += hex[report[i] >> 4];
        out += hex[report[i] & 15];
    }
    return out;
}
}

joystick::RxCapture::RxCapture(HidDevice* device, uint64_t generation, std::shared_ptr<RxLogger> logger)
    : device_(device), logger_(std::move(logger)), mailbox_(generation) {}

joystick::RxCapture::~RxCapture() {
    RequestStop();
    // Normal UI teardown polls Finished() first. This is the final ownership fence.
    if (worker_.joinable()) worker_.join();
}

bool joystick::RxCapture::Start() {
    if (worker_.joinable() || !device_ || !device_->IsOpen()) return false;
    stopping_ = false;
    finished_ = false;
    try { worker_ = std::thread(&RxCapture::Run, this); }
    catch (...) { finished_ = true; mailbox_.Fail(L"Failed to start capture worker."); return false; }
    return true;
}

void joystick::RxCapture::RequestStop() {
    stopping_ = true;
    if (device_) device_->CancelPendingIo();
}

void joystick::RxCapture::SetLogging(bool enabled, bool timestamps) {
    logging_ = enabled;
    timestamps_ = timestamps;
}

void joystick::RxCapture::Run() {
    try {
        HidJoystickVisualState visual;
        unsigned int consecutive_errors = 0;
        while (!stopping_) {
            if (!logging_ && logger_->IsEnabled()) logger_->Enable(false);
            std::vector<unsigned char> report;
            std::wstring error;
            const bool ok = device_->ReadInputReport(&report, 200, &error);
            if (stopping_) break;
            if (!ok) {
                if (error == L"Read timed out.") continue;
                mailbox_.Fail(error);
                if (error == L"Device removed." || ++consecutive_errors >= 8) break;
                Sleep(10);
                continue;
            }
            RawFrame frame;
            if (!MakeFrame(report, device_->info().input_report_length, &frame)) {
                mailbox_.Reject();
                if (++consecutive_errors >= 8) { mailbox_.Fail(L"Capture stopped: repeated incomplete reports."); break; }
                continue;
            }
            consecutive_errors = 0;
            const ULONGLONG tick = GetTickCount64();
            frame.timestamp = Timestamp();
            if (!device_->DecodeJoystickState(report, &visual)) {
                visual = HidJoystickVisualState{};
            }
            const bool log_requested = logging_.load();
            if (log_requested != logger_->IsEnabled()) {
                if (!logger_->Enable(log_requested, &error)) {
                    logging_ = false;
                    mailbox_.Fail(error, true);
                }
            }
            if (logging_ && logger_->IsEnabled()) {
                std::wstring line = timestamps_ ? L"[" + frame.timestamp + L"] " : L"";
                line += L"[RX] [" + HexPayload(report) + L"]";
                if (!logger_->WriteLine(line, &error)) {
                    logging_ = false;
                    mailbox_.Fail(error, true);
                }
            }
            mailbox_.Publish(std::move(frame), visual, tick);
        }
        logger_->Enable(false);
    } catch (...) {
        mailbox_.Fail(L"Capture stopped: worker failure.");
    }
    finished_ = true;
}
