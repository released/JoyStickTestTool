#pragma once

#include <string>
#include <mutex>
#include <atomic>
#include <cstdint>

class RxLogger {
public:
    explicit RxLogger(std::wstring directory = L"", uint64_t max_bytes = 64ULL * 1024 * 1024, size_t max_files = 64);
    ~RxLogger();

    bool Enable(bool enable, std::wstring* error = nullptr);
    bool IsEnabled() const { return enabled_.load(); }
    void RequestNewBudget() { reset_requested_ = true; }

    bool WriteLine(const std::wstring& line, std::wstring* error);
    void Close();

    std::wstring CurrentFile() const { std::lock_guard<std::mutex> lock(mutex_); return file_path_; }

private:
    bool OpenNewFileLocked(std::wstring* error);
    void CloseLocked();

    bool OpenNewFile(std::wstring* error);
    std::wstring BuildFileName() const;

    mutable std::mutex mutex_;
    std::atomic<bool> enabled_;
    void* file_handle_;
    std::wstring file_path_;
    std::wstring directory_;
    uint64_t max_bytes_;
    uint64_t written_bytes_ = 0;
    uint64_t total_bytes_ = 0;
    size_t max_files_;
    size_t created_files_ = 0;
    std::atomic<bool> reset_requested_{false};
};

