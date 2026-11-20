#pragma once

#include <windows.h>
#include <hidsdi.h>

#include <array>
#include <string>
#include <vector>

#include "hid_scan.h"
#include "../core/joystick_state.h"

class HidDevice {
#ifdef JOYSTICK_CONTRACT_TESTS
    friend struct JoystickTestAccess;
#endif
public:
    HidDevice();
    virtual ~HidDevice();

    static bool ProbeJoystickDescriptor(const HidScanInfo& info,
                                        HidJoystickVisualState* out_state,
                                        std::vector<std::wstring>* out_mapping_lines,
                                        std::wstring* error);

    bool Open(const HidScanInfo& info, std::wstring* error);
    void Close();
    virtual bool IsOpen() const;

    virtual bool ReadInputReport(std::vector<unsigned char>* out_report, DWORD timeout_ms, std::wstring* error);
    bool WriteReport(const std::vector<unsigned char>& report, std::wstring* error);
    virtual bool DecodeJoystickState(const std::vector<unsigned char>& report, HidJoystickVisualState* out_state) const;
    bool GetJoystickMappingLines(std::vector<std::wstring>* out_lines) const;
    void GetLastWriteInfo(size_t* out_length, size_t* out_actual) const;
    virtual void CancelPendingIo();

    virtual const HidScanInfo& info() const { return info_; }

private:
    struct AxisCapability {
        bool present = false;
        USAGE usage = 0;
        USHORT link_collection = 0;
        UCHAR report_id = 0;
        LONG logical_min = 0;
        LONG logical_max = 0;
        USHORT bit_size = 0;
        ULONG data_index = 0;
        bool has_null = false;
    };

    void ResetJoystickCaps();
    void BuildJoystickCaps();
    bool DecodeAxisValue(const AxisCapability& cap,
                         const std::vector<unsigned char>& report,
                         LONG* out_raw,
                         int* out_norm) const;

    HANDLE read_handle_;
    HANDLE write_handle_;
    size_t last_write_length_ = 0;
    size_t last_write_actual_ = 0;
    HidScanInfo info_;

    PHIDP_PREPARSED_DATA preparsed_data_ = nullptr;
    HIDP_CAPS hid_caps_ = {};
    AxisCapability axis_x_;
    AxisCapability axis_y_;
    AxisCapability axis_z_;
    AxisCapability axis_rz_;
    AxisCapability axis_hat_;
    bool has_button_page_ = false;
    std::vector<USAGE> button_usages_;
    struct ButtonCapability {
        USAGE usage;
        UCHAR report_id;
        USHORT link_collection;
    };
    std::vector<ButtonCapability> button_caps_;
    std::vector<std::wstring> mapping_lines_;
};

