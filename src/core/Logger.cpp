#include "core/Logger.h"

#include <Windows.h>

#include <cstdio>
#include <iomanip>
#include <sstream>

namespace pd2dev {

Logger& Logger::Instance() {
    static Logger instance;
    return instance;
}

Logger::~Logger() {
    Shutdown();
}

bool Logger::Init(const std::filesystem::path& logFilePath) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_file.is_open()) {
        m_file.close();
    }

    m_logPath = logFilePath;
    if (m_logPath.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(m_logPath.parent_path(), ec);
    }

    m_file.open(m_logPath, std::ios::out | std::ios::app);
    return m_file.is_open();
}

void Logger::Shutdown() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_file.is_open()) {
        m_file.flush();
        m_file.close();
    }
}

void Logger::Log(LogLevel level, const std::string& message) {
    std::lock_guard<std::mutex> lock(m_mutex);

    const std::string timestamp = FormatTimestamp();
    const DWORD tid = ::GetCurrentThreadId();

    std::ostringstream line;
    line << '[' << timestamp << "] [TID:"
         << std::hex << std::uppercase << std::setw(4) << std::setfill('0') << tid
         << std::dec << "] [" << LevelToString(level) << "] "
         << message << '\n';

    const std::string formatted = line.str();
    if (m_file.is_open()) {
        m_file << formatted;
        m_file.flush();
    }

    ::OutputDebugStringA(formatted.c_str());
}

void Logger::Info(const std::string& message) {
    Log(LogLevel::Info, message);
}

void Logger::Warn(const std::string& message) {
    Log(LogLevel::Warn, message);
}

void Logger::Error(const std::string& message) {
    Log(LogLevel::Error, message);
}

const char* Logger::LevelToString(LogLevel level) {
    switch (level) {
        case LogLevel::Info:  return "INFO";
        case LogLevel::Warn:  return "WARN";
        case LogLevel::Error: return "ERROR";
        default:              return "INFO";
    }
}

std::string Logger::FormatTimestamp() {
    SYSTEMTIME st{};
    ::GetLocalTime(&st);

    char buf[32]{};
    std::snprintf(
        buf,
        sizeof(buf),
        "%04u-%02u-%02u %02u:%02u:%02u.%03u",
        static_cast<unsigned>(st.wYear),
        static_cast<unsigned>(st.wMonth),
        static_cast<unsigned>(st.wDay),
        static_cast<unsigned>(st.wHour),
        static_cast<unsigned>(st.wMinute),
        static_cast<unsigned>(st.wSecond),
        static_cast<unsigned>(st.wMilliseconds));
    return std::string(buf);
}

} // namespace pd2dev
