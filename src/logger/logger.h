#pragma once

#include <string>
#include <memory>
#include <fstream>
#include <mutex>
#include <vector>
#include <iostream>

namespace aip {
namespace logger {

enum class Level { DEBUG = 0, INFO = 1, WARN = 2, ERROR = 3, FATAL = 4 };

class Logger {
public:
    void setLevel(Level lvl) { level_ = lvl; }
    Level getLevel() const { return level_; }

    void addWriter(std::shared_ptr<std::ostream> writer);
    void clearWriters();

    void debug(const char* fmt, ...);
    void info(const char* fmt, ...);
    void warn(const char* fmt, ...);
    void error(const char* fmt, ...);
    void fatal(const char* fmt, ...);

private:
    void output(Level lvl, const std::string& msg);
    mutable std::mutex mutex_;
    Level level_ = Level::INFO;
    std::vector<std::shared_ptr<std::ostream>> writers_;
};

extern Logger DefaultLogger;

void initFileLogger(const std::string& logDir, const std::string& level = "info");
void initWithConfig(const std::string& logDir, const std::string& logLevel, bool logStdout, bool logFile);

void Debug(const char* fmt, ...);
void Info(const char* fmt, ...);
void Warn(const char* fmt, ...);
void Error(const char* fmt, ...);
void Fatal(const char* fmt, ...);

} // namespace logger
} // namespace aip