#pragma once

#include "joystick_state.h"
#include "../hid/hid_device.h"
#include "../log/logger.h"
#include <atomic>
#include <memory>
#include <thread>

namespace joystick {
class RxCapture {
public:
    RxCapture(HidDevice* device, uint64_t generation, std::shared_ptr<RxLogger> logger);
    ~RxCapture();
    bool Start();
    void RequestStop();
    bool Finished() const { return finished_.load(); }
    void SetLogging(bool enabled, bool timestamps);
    CaptureBatch Drain() { return mailbox_.Drain(); }
private:
    void Run();
    HidDevice* device_;
    std::shared_ptr<RxLogger> logger_;
    CaptureMailbox mailbox_;
    std::thread worker_;
    std::atomic<bool> stopping_{false};
    std::atomic<bool> finished_{true};
    std::atomic<bool> logging_{false};
    std::atomic<bool> timestamps_{false};
};
}
