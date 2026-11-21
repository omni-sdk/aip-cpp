#include "logger/logger.h"
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <sstream>
#include <iomanip>
#include <filesystem>

namespace lep {
namespace logger {

Logger DefaultLogger;

void Logger::addWriter(std::shared_ptr<std::ostream> writer) {
    std::lock_guard<std::mutex> lock(mutex_);
    writers_.push_back(writer);
}

void Logger::clearWriters() {
    std::lock_guard<std::mutex> lock(mutex_);
    writers_.clear();
}

void Logger::output(Level lvl, const std::string& msg) {
    if (lvl < level_) return;
    std::lock_guard<std::mutex> lock(mutex_);
    auto t = std::time(nullptr);
    auto tm = *std::localtime(&t);
    std::ostringstream prefix;
    prefix << std::put_time(&tm, "%Y-%m-%d %H:%M:%S") << " [" 
           << (lvl == Level::DEBUG ? "DEBUG" : lvl == Level::INFO ? "INFO" : lvl == Level::WARN ? "WARN" :
               lvl == Level::ERROR ? "ERROR" : "FATAL") << "] " << msg << "\n";
    for (auto& w : writers_) {
        *w << prefix.str();
        w->flush();
    }
    if (lvl == Level::FATAL) std::exit(1);
}

void Logger::debug(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    output(Level::DEBUG, buf);
}

void Logger::info(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    output(Level::INFO, buf);
}

void Logger::warn(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    output(Level::WARN, buf);
}

void Logger::error(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    output(Level::ERROR, buf);
}

void Logger::fatal(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    output(Level::FATAL, buf);
}

void initFileLogger(const std::string& logDir, const std::string& level) {
    namespace fs = std::filesystem;
    fs::create_directories(logDir);
    auto t = std::time(nullptr);
    auto tm = *std::localtime(&t);
    std::ostringstream filename;
    filename << logDir << "/lep-" << std::put_time(&tm, "%Y-%m-%d-%H") << ".log";
    auto file = std::make_shared<std::ofstream>(filename.str(), std::ios::app);
    DefaultLogger.clearWriters();
    DefaultLogger.addWriter(file);
    if (level == "debug") DefaultLogger.setLevel(Level::DEBUG);
    else if (level == "warn") DefaultLogger.setLevel(Level::WARN);
    else if (level == "error") DefaultLogger.setLevel(Level::ERROR);
    else DefaultLogger.setLevel(Level::INFO);
}

void initWithConfig(const std::string& logDir, const std::string& logLevel, bool logStdout, bool logFile) {
    DefaultLogger.clearWriters();
    if (logStdout) DefaultLogger.addWriter(std::shared_ptr<std::ostream>(&std::cout, [](std::ostream*){}));
    if (logFile) {
        namespace fs = std::filesystem;
        fs::create_directories(logDir);
        auto t = std::time(nullptr);
        auto tm = *std::localtime(&t);
        std::ostringstream filename;
        filename << logDir << "/lep-" << std::put_time(&tm, "%Y-%m-%d-%H") << ".log";
        auto file = std::make_shared<std::ofstream>(filename.str(), std::ios::app);
        DefaultLogger.addWriter(file);
    }
    if (logLevel == "debug") DefaultLogger.setLevel(Level::DEBUG);
    else if (logLevel == "warn") DefaultLogger.setLevel(Level::WARN);
    else if (logLevel == "error") DefaultLogger.setLevel(Level::ERROR);
    else DefaultLogger.setLevel(Level::INFO);
}

void Debug(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    DefaultLogger.debug("%s", buf);
}

void Info(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    DefaultLogger.info("%s", buf);
}

void Warn(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    DefaultLogger.warn("%s", buf);
}

void Error(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    DefaultLogger.error("%s", buf);
}

void Fatal(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    DefaultLogger.fatal("%s", buf);
}

} // namespace logger
} // namespace lep