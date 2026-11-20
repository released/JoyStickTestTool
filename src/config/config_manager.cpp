#include "config_manager.h"

#include <windows.h>
#include <mutex>
#include <utility>

namespace {

bool ReadConfigBytes(const std::wstring& path, std::vector<unsigned char>* bytes) {
    bytes->clear();
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(file, &size) && size.QuadPart >= 0 && size.QuadPart <= 1024 * 1024;
    if (ok) {
        bytes->resize(static_cast<size_t>(size.QuadPart));
        DWORD read = 0;
        ok = ReadFile(file, bytes->data(), static_cast<DWORD>(bytes->size()), &read, nullptr) && read == bytes->size();
    }
    CloseHandle(file);
    return ok;
}

std::wstring GetModuleDir() {
    wchar_t path[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return L"";
    }
    std::wstring full(path, len);
    size_t pos = full.find_last_of(L"\\/");
    if (pos == std::wstring::npos) {
        return L"";
    }
    return full.substr(0, pos + 1);
}

std::wstring ToHexByte(unsigned char value) {
    wchar_t buffer[6] = {};
    swprintf_s(buffer, L"0x%02X", value);
    return buffer;
}

unsigned char ParseHexByte(const std::wstring& text, unsigned char def_value) {
    if (text.empty()) {
        return def_value;
    }
    unsigned int value = def_value;
    if (swscanf_s(text.c_str(), L"0x%x", &value) == 1 || swscanf_s(text.c_str(), L"%x", &value) == 1) {
        if (value <= 0xFF) {
            return static_cast<unsigned char>(value);
        }
    }
    return def_value;
}

}

ConfigManager::ConfigManager(std::wstring path) : ini_path_(path.empty() ? GetIniPath() : std::move(path)) {}

std::wstring ConfigManager::GetIniPath() const {
    const auto directory = GetModuleDir();
    return directory.empty() ? L"" : directory + L"JoyStickTestTool.ini";
}

std::wstring ConfigManager::ReadString(const std::wstring& path, const std::wstring& section, const std::wstring& key, const std::wstring& def_value) {
    wchar_t buffer[2048] = {};
    GetPrivateProfileStringW(section.c_str(), key.c_str(), def_value.c_str(), buffer,
                             static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0])), path.c_str());
    return buffer;
}

bool ConfigManager::WriteString(const std::wstring& path, const std::wstring& section, const std::wstring& key, const std::wstring& value) {
    return WritePrivateProfileStringW(section.c_str(), key.c_str(), value.c_str(), path.c_str()) != FALSE;
}

unsigned int ConfigManager::ReadUInt(const std::wstring& path, const std::wstring& section, const std::wstring& key, unsigned int def_value) {
    return GetPrivateProfileIntW(section.c_str(), key.c_str(), def_value, path.c_str());
}

bool ConfigManager::Load() {
    loaded_ = !ini_path_.empty() && ReadConfigBytes(ini_path_, &loaded_bytes_);
    if (loaded_ && !loaded_bytes_.empty()) {
        const bool utf16 = loaded_bytes_.size() >= 2 && loaded_bytes_[0] == 0xFF && loaded_bytes_[1] == 0xFE;
        if (utf16) loaded_ = loaded_bytes_.size() % 2 == 0;
        else for (unsigned char byte : loaded_bytes_) if (byte == 0 || (byte < 32 && byte != '\r' && byte != '\n' && byte != '\t')) loaded_ = false;
    }
    if (!loaded_) return false;

    device_path = ReadString(ini_path_, L"Device", L"Path", L"");
    device_vid = static_cast<unsigned short>(ReadUInt(ini_path_, L"Device", L"VID", 0));
    device_pid = static_cast<unsigned short>(ReadUInt(ini_path_, L"Device", L"PID", 0));
    device_path_hash = ReadUInt(ini_path_, L"Device", L"PathHash", 0);

    interval_enabled = ReadUInt(ini_path_, L"Scheduler", L"IntervalEnabled", 0) != 0;
    interval_ms = ReadUInt(ini_path_, L"Scheduler", L"IntervalMs", 100);

    report_id = ParseHexByte(ReadString(ini_path_, L"Report", L"ReportID", L"0x00"), 0x00);

    handshake_enabled = ReadUInt(ini_path_, L"TX", L"HandshakeEnabled", 0) != 0;
    handshake_timeout_ms = ReadUInt(ini_path_, L"TX", L"HandshakeTimeout", 300);
    handshake_retry_count = static_cast<int>(ReadUInt(ini_path_, L"TX", L"HandshakeRetryCount", 5));
    limit_enabled = ReadUInt(ini_path_, L"TX", L"LimitEnabled", 0) != 0;
    limit_count = static_cast<int>(ReadUInt(ini_path_, L"TX", L"LimitCount", 10));
    echo_mode_enabled = ReadUInt(ini_path_, L"TX", L"EchoModeEnabled", 0) != 0;
    handshake_mode_enabled = ReadUInt(ini_path_, L"TX", L"HandshakeModeEnabled", 0) != 0;

    log_enabled = ReadUInt(ini_path_, L"RX", L"LogEnabled", 0) != 0;
    timestamp_enabled = ReadUInt(ini_path_, L"RX", L"TimestampEnabled", 0) != 0;

    return true;
}

bool ConfigManager::Save() const {
    static std::mutex writers;
    std::lock_guard<std::mutex> guard(writers);
    error_.clear();
    auto fail = [&](const wchar_t* stage) {
        error_ = std::wstring(L"Settings ") + stage + L" failed (Win32 " + std::to_wstring(GetLastError()) + L").";
        return false;
    };
    std::wstring path = ini_path_.empty() ? GetIniPath() : ini_path_;
    std::vector<unsigned char> current;
    if (!loaded_ || path.empty() || !ReadConfigBytes(path, &current) || current != loaded_bytes_) return fail(L"revision check");
    const auto slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return fail(L"path validation");
    wchar_t temp[MAX_PATH]{};
    if (!GetTempFileNameW(path.substr(0, slash).c_str(), L"jcf", 0, temp)) return fail(L"staging creation");
    struct StagingCleanup { const wchar_t* path; ~StagingCleanup() { DeleteFileW(path); } } cleanup{temp};
    HANDLE staging = CreateFileW(temp, GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING, 0, nullptr);
    if (staging == INVALID_HANDLE_VALUE) return fail(L"staging open");
    const unsigned char bom[] = {0xFF, 0xFE};
    const auto* bytes = current.empty() ? bom : current.data();
    const size_t size = current.empty() ? sizeof(bom) : current.size();
    DWORD written = 0;
    bool ok = WriteFile(staging, bytes, static_cast<DWORD>(size), &written, nullptr) && written == size;
    ok = CloseHandle(staging) && ok;
    if (!ok) return false;
    path = temp;

    if (!WriteString(path, L"Device", L"Path", device_path)) return false;
    if (!WriteString(path, L"Device", L"VID", std::to_wstring(device_vid))) return false;
    if (!WriteString(path, L"Device", L"PID", std::to_wstring(device_pid))) return false;
    if (!WriteString(path, L"Device", L"PathHash", std::to_wstring(device_path_hash))) return false;

    if (!WriteString(path, L"Scheduler", L"IntervalEnabled", interval_enabled ? L"1" : L"0")) return false;
    if (!WriteString(path, L"Scheduler", L"IntervalMs", std::to_wstring(interval_ms))) return false;

    if (!WriteString(path, L"Report", L"ReportID", ToHexByte(report_id))) return false;

    if (!WriteString(path, L"TX", L"HandshakeEnabled", handshake_enabled ? L"1" : L"0")) return false;
    if (!WriteString(path, L"TX", L"HandshakeTimeout", std::to_wstring(handshake_timeout_ms))) return false;
    if (!WriteString(path, L"TX", L"HandshakeRetryCount", std::to_wstring(handshake_retry_count))) return false;
    if (!WriteString(path, L"TX", L"LimitEnabled", limit_enabled ? L"1" : L"0")) return false;
    if (!WriteString(path, L"TX", L"LimitCount", std::to_wstring(limit_count))) return false;
    if (!WriteString(path, L"TX", L"EchoModeEnabled", echo_mode_enabled ? L"1" : L"0")) return false;
    if (!WriteString(path, L"TX", L"HandshakeModeEnabled", handshake_mode_enabled ? L"1" : L"0")) return false;

    if (!WriteString(path, L"RX", L"LogEnabled", log_enabled ? L"1" : L"0")) return false;
    if (!WriteString(path, L"RX", L"TimestampEnabled", timestamp_enabled ? L"1" : L"0")) return false;

    // The profile API returns zero for a cache flush as well as for failure.
    // Validate the staged file below rather than interpreting that as a write result.
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, path.c_str());
    HANDLE ready = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (ready == INVALID_HANDLE_VALUE) return fail(L"staged output open");
    ok = FlushFileBuffers(ready) != FALSE;
    ok = CloseHandle(ready) && ok;
    if (!ok) return false;
    std::vector<unsigned char> rechecked;
    std::vector<unsigned char> prepared;
    if (!ReadConfigBytes(path, &prepared)) return fail(L"staged output read");
    if (!ReadConfigBytes(ini_path_, &rechecked) || rechecked != loaded_bytes_) return fail(L"final revision check");
    if (!MoveFileExW(path.c_str(), ini_path_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return fail(L"atomic replacement");
    // Refresh the accepted baseline only after the replacement succeeds.
    loaded_bytes_ = std::move(prepared);
    return true;
}

