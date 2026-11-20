#include "logger.h"

#include <windows.h>
#include <mutex>

namespace {

std::wstring GetModuleDirectory() {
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

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) {
        return std::string();
    }
    int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return std::string();
    }
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), &out[0], size, nullptr, nullptr);
    return out;
}

}

RxLogger::RxLogger(std::wstring directory, uint64_t max_bytes, size_t max_files)
    : enabled_(false), file_handle_(nullptr), directory_(std::move(directory)), max_bytes_(max_bytes), max_files_(max_files) {}

RxLogger::~RxLogger() {
    Close();
}

bool RxLogger::Enable(bool enable, std::wstring* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (enable && reset_requested_.exchange(false)) { total_bytes_ = 0; created_files_ = 0; }
    if (enable == enabled_) {
        return true;
    }
    enabled_ = enable;
    if (!enabled_) {
        CloseLocked();
    } else {
        if (!OpenNewFileLocked(error)) { enabled_ = false; return false; }
    }
    return true;
}

void RxLogger::Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    CloseLocked();
}

void RxLogger::CloseLocked() {
    if (file_handle_) {
        CloseHandle(static_cast<HANDLE>(file_handle_));
        file_handle_ = nullptr;
    }
    written_bytes_ = 0;
}

std::wstring RxLogger::BuildFileName() const {
    SYSTEMTIME now = {};
    GetLocalTime(&now);

    static std::atomic<unsigned long> serial{0};
    wchar_t name[112] = {};
    swprintf_s(name, L"%04u%02u%02u_%02u%02u%02u_%lu_%lu_hid_rx.log",
               now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
               GetCurrentProcessId(), ++serial);

    std::wstring dir = directory_.empty() ? GetModuleDirectory() : directory_;
    if (dir.empty()) return L"";
    if (dir.back() != L'\\' && dir.back() != L'/') dir += L'\\';
    return dir + name;
}

bool RxLogger::OpenNewFile(std::wstring* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    return OpenNewFileLocked(error);
}

bool RxLogger::OpenNewFileLocked(std::wstring* error) {
    CloseLocked();
    if (created_files_ >= max_files_ || total_bytes_ >= max_bytes_) {
        if (error) *error = L"Recording stopped: session byte/file budget reached.";
        return false;
    }

    HANDLE handle = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 32; ++attempt) {
        file_path_ = BuildFileName();
        if (file_path_.empty()) break;
        handle = CreateFileW(file_path_.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                              CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle != INVALID_HANDLE_VALUE || GetLastError() != ERROR_FILE_EXISTS) break;
    }
    if (handle == INVALID_HANDLE_VALUE) {
        file_handle_ = nullptr;
        if (error) {
            *error = L"Failed to create log file.";
        }
        return false;
    }
    file_handle_ = handle;
    ++created_files_;
    return true;
}

bool RxLogger::WriteLine(const std::wstring& line, std::wstring* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!enabled_) {
        return false;
    }
    if (!file_handle_) {
        if (!OpenNewFileLocked(error)) {
            return false;
        }
    }

    if (line.size() > 16384) {
        if (error) *error = L"Recording stopped: line limit reached.";
        enabled_ = false; CloseLocked(); return false;
    }
    std::string utf8_line = WideToUtf8(line + L"\r\n");
    if (utf8_line.empty() || total_bytes_ > max_bytes_ ||
        utf8_line.size() > max_bytes_ - total_bytes_) {
        if (error) *error = L"Recording stopped: log byte/line limit reached.";
        enabled_ = false;
        CloseLocked();
        return false;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(static_cast<HANDLE>(file_handle_), utf8_line.data(),
                        static_cast<DWORD>(utf8_line.size()), &written, nullptr);
    if (!ok || written != utf8_line.size()) {
        if (error) {
            *error = L"Failed to write log file.";
        }
        enabled_ = false;
        CloseLocked();
        return false;
    }
    written_bytes_ += written;
    total_bytes_ += written;
    return true;
}

