#include "../src/ui/rx_panel.h"
#include "../src/config/config_manager.h"
#include "../src/main_frame.h"
#include <algorithm>
#include <climits>
#include <cstdio>
#include <stdexcept>

CWinApp test_app;
struct JoystickTestAccess {
    static void Bind(HidDevice& device, HANDLE read) {
        device.read_handle_ = read;
        device.info_.input_report_length = 4;
    }
    static CRxPanel& Panel(CMainFrame& frame) { return frame.m_rxPanel; }
    static HidDevice& Device(CMainFrame& frame) { return frame.m_device; }
    static uint64_t Count(CMainFrame& frame) { return frame.m_rxCount; }
    static COLORREF RenderRightStick(CRxPanel& panel, const HidJoystickVisualState& state) {
        CClientDC client(&panel);
        CDC memory;
        memory.CreateCompatibleDC(&client);
        CBitmap bitmap;
        bitmap.CreateCompatibleBitmap(&client, 1420, 300);
        CBitmap* old = memory.SelectObject(&bitmap);
        memory.FillSolidRect(0, 0, 1420, 300, RGB(255, 255, 255));
        const CRect area(0, 0, 1420, 300);
        panel.DrawJoystickVisualizer(&memory, area, state);
        CRect outer, draw;
        const bool visible = panel.CalcGamepadPanelRects(area, &outer, &draw);
        const COLORREF color = visible ? memory.GetPixel(draw.left + static_cast<int>(0.66 * draw.Width()),
            draw.top + static_cast<int>(0.72 * draw.Height())) : CLR_INVALID;
        memory.SelectObject(old);
        return color;
    }
    static void CountEvent(CMainFrame& frame, uint64_t generation) {
        frame.OnRxEvent(CRxPanel::RxCount, static_cast<LPARAM>(generation));
    }
};
namespace {
int checks = 0;
void Check(bool condition, const char* name) {
    ++checks;
    if (!condition) throw std::runtime_error(name);
    std::printf("PASS %s\n", name);
}

std::vector<unsigned char> FileBytes(const std::wstring& path) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("fixture file open");
    DWORD size = GetFileSize(file, nullptr), read = 0;
    std::vector<unsigned char> bytes(size);
    const bool ok = ReadFile(file, bytes.data(), size, &read, nullptr) && read == size;
    CloseHandle(file);
    if (!ok) throw std::runtime_error("fixture file read");
    return bytes;
}

class SyntheticDevice : public HidDevice {
public:
    explicit SyntheticDevice(size_t count, unsigned char x = 0, bool removed = false)
        : remaining_(count), x_(x), removed_(removed) {
        description_.device_path = L"synthetic:A";
        description_.input_report_length = 4;
        description_.usage_page = 1;
        description_.usage = 4;
    }
    bool IsOpen() const override { return true; }
    const HidScanInfo& info() const override { return description_; }
    void CancelPendingIo() override { cancelled_ = true; }
    bool ReadInputReport(std::vector<unsigned char>* out, DWORD, std::wstring* error) override {
        if (remaining_) { --remaining_; *out = {0, x_, 127, 1}; return true; }
        if (removed_) { *error = L"Device removed."; return false; }
        Sleep(5);
        *error = cancelled_ ? L"Read canceled." : L"Read timed out.";
        return false;
    }
    bool DecodeJoystickState(const std::vector<unsigned char>& report, HidJoystickVisualState* state) const override {
        *state = HidJoystickVisualState{};
        state->valid = state->x_present = state->y_present = true;
        state->x_raw = report[1]; state->y_raw = report[2];
        state->x_norm = NormalizeToThousand(report[1], 0, 255);
        state->y_norm = NormalizeToThousand(report[2], 0, 255);
        state->buttons = {static_cast<unsigned char>(report[3] & 1)};
        state->buttons_known = {1};
        state->axis_ticks[0] = state->axis_ticks[1] = GetTickCount64();
        state->button_ticks = {GetTickCount64()};
        return true;
    }
private:
    size_t remaining_;
    unsigned char x_;
    bool removed_;
    std::atomic<bool> cancelled_{false};
    HidScanInfo description_;
};

void Pump(unsigned int duration) {
    const auto until = GetTickCount64() + duration;
    do {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message); DispatchMessageW(&message);
        }
        Sleep(1);
    } while (GetTickCount64() < until);
}

void StopPanel(CRxPanel* panel) {
    const auto start = GetTickCount64();
    panel->StopCapture();
    Check(GetTickCount64() - start < 100, "UI cancellation returns without worker join");
    while (!panel->IsCaptureStopped() && GetTickCount64() - start < 2000) Pump(5);
    Check(panel->IsCaptureStopped(), "worker reaped before device/controls teardown");
}

void ModelTests() {
    joystick::RawFrame frame;
    Check(!joystick::MakeFrame({}, 4, &frame), "empty report rejected");
    Check(!joystick::MakeFrame({0, 0, 127}, 4, &frame), "short report rejected");
    Check(!joystick::MakeFrame(std::vector<unsigned char>(4098), 4098, &frame), "report byte budget enforced");
    Check(joystick::MakeFrame({0, 0, 127, 1}, 4, &frame) && frame.length == 3 && frame.data[0] == 0 && frame.data[1] == 127 && frame.data[2] == 1,
          "zero X retained without legacy offset guessing");
    Check(joystick::MakeFrame(std::vector<unsigned char>(66, 1), 66, &frame) && frame.length == 64 && frame.truncated,
          "display truncation explicit");
    Check(NormalizeToThousand(LONG_MIN, LONG_MIN, LONG_MAX) == 0 && NormalizeToThousand(0, LONG_MIN, LONG_MAX) == 500 &&
          NormalizeToThousand(LONG_MAX, LONG_MIN, LONG_MAX) == 1000, "signed 32-bit measurement range");
    Check(NormalizeToThousand(0, 1, 1) == -1, "invalid range is unavailable");
    for (int i = 0; i < 4; ++i) Check(PovToDegrees(i, 0, 3) == i * 90, "four-position POV");
    for (int i = 1; i <= 8; ++i) Check(PovToDegrees(i, 1, 8) == (i - 1) * 45, "eight-position POV nonzero minimum");
    Check(PovToDegrees(8, 0, 7) == -1, "POV null outside valid directions");
    Check(PovToDegrees(-1, -8, -1) == 315, "signed valid POV value is not mistaken for null");
    Check(PovToDegrees(1, 0, 5) == -1 && PovToDegrees(90, 0, 359) == 90 && PovToDegrees(9000, 0, 35999) == 90,
          "unknown POV range unavailable; explicit angular ranges supported");
    HidJoystickVisualState visual;
    Check(!visual.valid && !visual.x_present && visual.buttons_known.empty() && PovText(visual) == L"N/A", "missing sample is not centered or released");
    visual.valid = visual.x_present = visual.y_present = true;
    visual.x_raw = 123; visual.axis_ticks[0] = 1000; visual.axis_ticks[1] = 1500;
    visual.buttons = {1}; visual.buttons_known = {1}; visual.button_ticks = {1000};
    ExpireJoystickSamples(&visual, 2001);
    Check(!visual.x_present && visual.y_present && !visual.buttons_known[0] && visual.buttons[0] == 1 && visual.x_raw == 123 && visual.stale,
          "per-field stale validity retains original values");
    HidScanInfo a; a.device_path = L"synthetic:A"; a.vendor_id = 1; a.product_id = 2; a.usage_page = 1; a.usage = 4;
    auto b = a; b.device_path = L"synthetic:B";
    Check(!SameJoystickIdentity(b, a), "same VID PID cannot substitute identity");
    b = a; b.usage = 5;
    Check(!SameJoystickIdentity(b, a), "collection usage change rejected");
    b = a; b.device_path = L"SYNTHETIC:a";
    Check(SameJoystickIdentity(b, a), "full matching identity retained across list reorder/case");
    joystick::CaptureMailbox box(7);
    for (int i = 0; i < 4096; ++i) { joystick::RawFrame f; f.length = 1; f.data[0] = static_cast<unsigned char>(i); box.Publish(f, visual, 3000); }
    box.Reject(); box.Fail(L"synthetic logging failure", true);
    auto batch = box.Drain();
    Check(batch.generation == 7 && batch.received == 4096 && batch.frames.size() == 10 && batch.display_evicted == 4086 && batch.rejected == 1,
          "4096-event burst bounded to latest ten with exact counters");
    Check(batch.frames.back().data[0] == 255 && box.Drain().frames.empty(), "latest frame survives and drain consumes once");
    Check(!box.Drain().log_failed, "logging failure notification consumed once");
}

class SyntheticPipe {
public:
    SyntheticPipe() {
        static unsigned int serial = 0;
        const auto name = L"\\\\.\\pipe\\joystick-contract-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++serial);
        server = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_OUTBOUND, PIPE_TYPE_BYTE | PIPE_WAIT, 1, 64, 64, 0, nullptr);
        if (server == INVALID_HANDLE_VALUE) throw std::runtime_error("synthetic pipe server");
        client = CreateFileW(name.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (client == INVALID_HANDLE_VALUE) { CloseHandle(server); throw std::runtime_error("synthetic pipe client"); }
    }
    ~SyntheticPipe() {
        if (client != INVALID_HANDLE_VALUE) CloseHandle(client);
        CloseHandle(server);
    }
    void Bind(HidDevice& device) { JoystickTestAccess::Bind(device, client); client = INVALID_HANDLE_VALUE; }
    void Write(const std::vector<unsigned char>& data) {
        DWORD written = 0;
        Check(WriteFile(server, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) && written == data.size(), "synthetic pipe event injection");
    }
    HANDLE server = INVALID_HANDLE_VALUE, client = INVALID_HANDLE_VALUE;
};

void NativeIoAndFrameTests(const std::wstring& directory) {
    {
        SyntheticPipe pipe;
        HidDevice device;
        pipe.Bind(device);
        std::vector<unsigned char> report;
        std::wstring error;
        Check(!device.ReadInputReport(&report, 20, &error) && error == L"Read timed out.", "real overlapped timeout drains cancellation");
        pipe.Write({0, 0, 127, 1});
        Check(device.ReadInputReport(&report, 100, &error) && report == std::vector<unsigned char>({0, 0, 127, 1}), "read after timeout has no stale completion");
        std::atomic<bool> done{false};
        bool read_ok = true;
        std::thread reader([&] { read_ok = device.ReadInputReport(&report, 1000, &error); done = true; });
        Sleep(20);
        device.CancelPendingIo();
        const auto until = GetTickCount64() + 2000;
        while (!done && GetTickCount64() < until) Sleep(1);
        reader.join();
        Check(done && !read_ok, "cross-thread cancellation completes before buffer retirement");
    }
    {
        SyntheticPipe pipe;
        auto* frame = new CMainFrame();
        Check(frame->Create(nullptr, L"synthetic main frame", WS_OVERLAPPEDWINDOW, CRect(0, 0, 1440, 900)) != FALSE, "main-frame owned startup without scanning");
        const HWND window = frame->GetSafeHwnd();
        pipe.Bind(JoystickTestAccess::Device(*frame));
        auto& panel = JoystickTestAccess::Panel(*frame);
        Check(panel.StartCapture(), "main-frame synthetic capture start");
        JoystickTestAccess::CountEvent(*frame, panel.Generation() + 1);
        Check(JoystickTestAccess::Count(*frame) == 0, "main frame rejects stale generation notification");
        pipe.Write({0, 0, 127, 1});
        Pump(150);
        Check(JoystickTestAccess::Count(*frame) == 1, "main frame receives coalesced exact count");
        const auto start = GetTickCount64();
        SendMessageW(window, WM_CLOSE, 0, 0);
        Check(GetTickCount64() - start < 100, "main close requests cancellation without blocking UI");
        while (IsWindow(window) && GetTickCount64() - start < 2500) Pump(10);
        Check(!IsWindow(window), "main frame closes after worker completion and settings commit");
    }
    const auto ini = directory + L"\\JoyStickTestTool.ini";
    {
        auto* frame = new CMainFrame();
        Check(frame->Create(nullptr, L"synthetic close failure", WS_OVERLAPPEDWINDOW, CRect(0, 0, 1024, 768)) != FALSE, "close recovery frame startup");
        const HWND window = frame->GetSafeHwnd();
        HANDLE locked = CreateFileW(ini.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        Check(locked != INVALID_HANDLE_VALUE, "owned settings failure fixture");
        SendMessageW(window, WM_CLOSE, 0, 0);
        Pump(300);
        const bool first_kept_open = IsWindow(window) != FALSE;
        SendMessageW(window, WM_CLOSE, 0, 0);
        Pump(300);
        const bool second_closed = !IsWindow(window);
        CloseHandle(locked);
        Check(first_kept_open && second_closed, "save failure retains window and second close exits explicitly");
    }
}

void StorageTests(const std::wstring& directory) {
    const auto path = directory + L"\\synthetic.ini";
    ConfigManager config(path);
    Check(config.Load(), "missing settings safe defaults");
    config.device_path = L"synthetic:\\\u6e2c\u8a66\\%literal;#=1";
    Check(config.device_path[11] == 0x6E2C && config.device_path[12] == 0x8A66, "Unicode fixture uses independently checked code points");
    config.log_enabled = true;
    const bool first_save = config.Save();
    if (!first_save) std::wprintf(L"Settings diagnostic: %s\n", config.error().c_str());
    Check(first_save && config.Save(), "atomic settings save and repeated save");
    ConfigManager restored(path);
    Check(restored.Load() && restored.device_path == config.device_path && restored.log_enabled, "Unicode and literal INI values round trip");
    Check(WritePrivateProfileStringW(L"unknown", L"sentinel", L"keep", path.c_str()) != FALSE, "external settings fixture edit");
    Check(!restored.Save(), "external newer settings edit rejected");
    ConfigManager fresh(path); Check(fresh.Load() && fresh.Save(), "fresh settings revision accepted");
    wchar_t unknown[32]{};
    GetPrivateProfileStringW(L"unknown", L"sentinel", L"", unknown, 32, path.c_str());
    Check(std::wstring(unknown) == L"keep", "unknown INI keys preserved");
    const auto original = FileBytes(path);
    HANDLE locked = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    const bool denied = !fresh.Save();
    if (locked != INVALID_HANDLE_VALUE) CloseHandle(locked);
    Check(denied && FileBytes(path) == original, "replacement failure preserves previous INI");
    RxLogger logger(directory, 32);
    std::wstring error;
    Check(logger.Enable(true, &error), "synthetic recording open");
    const auto first = logger.CurrentFile();
    Check(logger.WriteLine(L"first", &error), "synthetic recording write");
    logger.Enable(false);
    const auto first_bytes = FileBytes(first);
    Check(logger.Enable(true, &error) && logger.CurrentFile() != first && FileBytes(first) == first_bytes,
          "same-second recording never overwrites earlier file");
    bool limit_failed = false;
    for (int i = 0; i < 20; ++i) if (!logger.WriteLine(L"1234", &error)) { limit_failed = true; break; }
    Check(limit_failed && !logger.IsEnabled() && !error.empty() && FileBytes(logger.CurrentFile()).size() <= 32,
          "recording cap stops visibly without exceeding budget");
    RxLogger unavailable(directory + L"\\absent", 32);
    Check(!unavailable.Enable(true, &error) && !unavailable.IsEnabled(), "recording open failure reported");
    RxLogger reconnect_quota(directory, 1024, 2);
    Check(reconnect_quota.Enable(true, &error), "reconnect recording first file");
    reconnect_quota.Enable(false);
    Check(reconnect_quota.Enable(true, &error), "reconnect recording second file");
    reconnect_quota.Enable(false);
    Check(!reconnect_quota.Enable(true, &error), "automatic reconnect cannot bypass recording file quota");
    reconnect_quota.RequestNewBudget();
    Check(reconnect_quota.Enable(true, &error), "explicit new recording renews bounded quota");
}

void CaptureAndUiTests(const std::wstring& directory) {
    SyntheticDevice burst(4096, 0, true);
    auto logger = std::make_shared<RxLogger>(directory);
    joystick::RxCapture capture(&burst, 41, logger);
    Check(capture.Start(), "native capture start");
    const auto deadline = GetTickCount64() + 3000;
    while (!capture.Finished() && GetTickCount64() < deadline) Sleep(1);
    Check(capture.Finished(), "synthetic removal retires worker");
    auto batch = capture.Drain();
    Check(batch.generation == 41 && batch.received == 4096 && batch.frames.size() <= 10 && batch.visual.x_raw == 0 && batch.visual.buttons[0] == 1,
          "native worker preserves sample and bounded display");
    CWnd parent;
    Check(parent.CreateEx(0, AfxRegisterWndClass(0), L"synthetic host", WS_OVERLAPPED, CRect(0, 0, 1440, 850), nullptr, 0) != FALSE, "owned hidden native parent");
    CRxPanel panel;
    Check(panel.Create(&parent), "MFC RX control creation");
    panel.MoveWindow(0, 0, 1420, 800);
    HidJoystickVisualState preview;
    preview.descriptor_only = true; preview.buttons.assign(12, 0); preview.buttons_known.assign(12, 0);
    panel.SetDescriptorPreview(preview, {L"synthetic descriptor"});
    const COLORREF unknown_stick = JoystickTestAccess::RenderRightStick(panel, preview);
    auto measured = preview;
    measured.valid = measured.z_present = measured.rz_present = true;
    measured.descriptor_only = false;
    const COLORREF measured_stick = JoystickTestAccess::RenderRightStick(panel, measured);
    Check(unknown_stick != CLR_INVALID && unknown_stick != RGB(56, 189, 248), "unknown stick does not draw a measured center marker");
    Check(measured_stick == RGB(56, 189, 248), "known centered stick retains its measured marker");
    std::wstring summary;
    Check(panel.GetLatestJoystickSummary(&summary) && summary.find(L"awaiting input") != std::wstring::npos, "descriptor preview never presents measured zero");
    SyntheticDevice a(1, 0);
    panel.SetDevice(&a);
    Check(panel.StartCapture(), "UI synthetic session A start");
    Pump(150);
    std::vector<unsigned char> payload;
    Check(panel.GetLastPayload(&payload) && payload == std::vector<unsigned char>({0, 127, 1}), "UI raw buffer exact received bytes");
    wchar_t text[16]{};
    GetWindowTextW(GetDlgItem(panel.GetSafeHwnd(), 6003), text, 16);
    Check(text[0] == 0, "missing raw cells blank rather than zero");
    const auto old_generation = panel.Generation();
    StopPanel(&panel);
    SyntheticDevice b(0);
    panel.SetDevice(&b);
    Check(panel.StartCapture() && panel.Generation() != old_generation && !panel.GetLastPayload(&payload), "new session clears old results and changes generation");
    Pump(80);
    Check(!panel.GetLastPayload(&payload), "no old frame replay after reconnect without input");
    StopPanel(&panel);
    panel.DestroyWindow();
    parent.DestroyWindow();
    Check(true, "native control teardown complete");
}
}

int wmain(int argc, wchar_t** argv) {
    if ((argc != 2 && argc != 3) || !AfxWinInit(GetModuleHandleW(nullptr), nullptr, GetCommandLineW(), 0)) return 2;
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_WIN95_CLASSES};
    if (!InitCommonControlsEx(&controls)) return 2;
    try {
        const std::wstring group = argc == 3 ? argv[2] : L"All";
        if (group == L"Storage") StorageTests(argv[1]);
        else if (group == L"UI") CaptureAndUiTests(argv[1]);
        else if (group == L"All") { ModelTests(); StorageTests(argv[1]); CaptureAndUiTests(argv[1]); NativeIoAndFrameTests(argv[1]); }
        else return 2;
        std::printf("PASS total=%d; synthetic-only; no device enumeration or physical I/O\n", checks);
        return 0;
    } catch (const std::exception& error) {
        std::printf("FAIL after=%d: %s\n", checks, error.what());
        return 1;
    }
}
