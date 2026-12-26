#pragma once

#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>

namespace pd2dev {

enum class LogLevel {
    Info,
    Warn,
    Error
};

class Logger {
public:
    static Logger& Instance();

    bool Init(const std::filesystem::path& logFilePath);
    void Shutdown();

    void Log(LogLevel level, const std::string& message);
    void Info(const std::string& message);
    void Warn(const std::string& message);
    void Error(const std::string& message);

    const std::filesystem::path& GetLogPath() const { return m_logPath; }
    bool IsOpen() const { return m_file.is_open(); }

private:
    Logger() = default;
    ~Logger();

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    static const char* LevelToString(LogLevel level);
    static std::string FormatTimestamp();

    std::mutex m_mutex;
    std::ofstream m_file;
    std::filesystem::path m_logPath;
};

} // namespace pd2dev
