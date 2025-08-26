#include "logger.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <chrono>
#include <iomanip>
#include <algorithm>

namespace orderbook {

// Global instances
LoggerManager* g_logger_manager = nullptr;
LogLevel g_current_log_level = LogLevel::INFO;

// Global logger function
Logger* get_logger(const std::string& name) noexcept {
    if (!g_logger_manager) {
        g_logger_manager = &LoggerManager::get_instance();
    }
    return g_logger_manager->get_logger(name);
}

// LogHandler base class implementation
void LogHandler::set_formatter(std::unique_ptr<LogFormatter> formatter) noexcept {
    this->formatter = std::move(formatter);
}

LogFormatter* LogHandler::get_formatter() const noexcept {
    return formatter.get();
}

// Non-template function implementations
void set_log_level(LogLevel level) noexcept {
    g_current_log_level = level;
    if (auto* root_logger = get_logger("root")) {
        root_logger->set_level(level);
    }
}

void add_log_handler(std::unique_ptr<LogHandler> handler) noexcept {
    if (auto* root_logger = get_logger("root")) {
        root_logger->add_handler(std::move(handler));
    }
}

// SimpleTextFormatter implementation
SimpleTextFormatter::SimpleTextFormatter(const std::string& format_pattern) 
    : format_pattern(format_pattern) {}

std::string SimpleTextFormatter::format(const LogRecord& record) const {
    std::string result = format_pattern;
    
    // Replace format specifiers with actual values
    // This is a high-performance implementation
    std::string timestamp_str = format_timestamp(record);
    std::string level_str = format_level(record);
    std::string thread_str = format_thread_id(record);
    
    // Replace specifiers efficiently
    size_t pos = 0;
    while ((pos = result.find("%Y-%m-%d %H:%M:%S.%3N", pos)) != std::string::npos) {
        result.replace(pos, 23, timestamp_str);
        pos += timestamp_str.length();
    }
    
    pos = 0;
    while ((pos = result.find("%L", pos)) != std::string::npos) {
        result.replace(pos, 2, level_str);
        pos += level_str.length();
    }
    
    pos = 0;
    while ((pos = result.find("%N", pos)) != std::string::npos) {
        result.replace(pos, 2, record.logger_name);
        pos += record.logger_name.length();
    }
    
    pos = 0;
    while ((pos = result.find("%M", pos)) != std::string::npos) {
        result.replace(pos, 2, record.message);
        pos += record.message.length();
    }
    
    return result;
}

std::string SimpleTextFormatter::get_name() const {
    return "SimpleTextFormatter";
}

void SimpleTextFormatter::set_format_pattern(const std::string& pattern) noexcept {
    format_pattern = pattern;
}

std::string SimpleTextFormatter::format_timestamp(const LogRecord& record) const noexcept {
    auto time_t = std::chrono::system_clock::to_time_t(record.timestamp);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        record.timestamp.time_since_epoch()) % 1000;
    
    std::ostringstream oss;
    oss << std::put_time(std::localtime(&time_t), "%Y-%m-%d %H:%M:%S");
    oss << '.' << std::setfill('0') << std::setw(3) << ms.count();
    return oss.str();
}

std::string SimpleTextFormatter::format_level(const LogRecord& record) const noexcept {
    if (static_cast<uint8_t>(record.level) < 6) {
        return LOG_LEVEL_STRINGS[static_cast<uint8_t>(record.level)];
    }
    return "UNKNOWN";
}

std::string SimpleTextFormatter::format_thread_id(const LogRecord& record) const noexcept {
    std::ostringstream oss;
    oss << record.thread_id;
    return oss.str();
}

// ConsoleHandler implementation
ConsoleHandler::ConsoleHandler(bool use_colors) : use_colors_(use_colors) {}

void ConsoleHandler::handle(const LogRecord& record) noexcept {
    if (!enabled.load()) return;
    
    std::lock_guard<std::mutex> lock(mutex);
    
    if (formatter) {
        std::cout << formatter->format(record) << std::endl;
    } else {
        // Simple output
        std::cout << record.message << std::endl;
    }
}

void ConsoleHandler::flush() noexcept {
    std::cout.flush();
}

void ConsoleHandler::close() noexcept {
    // Nothing to do for console
}

bool ConsoleHandler::is_enabled() const noexcept {
    return enabled.load();
}

void ConsoleHandler::set_enabled(bool enabled) noexcept {
    this->enabled.store(enabled);
}



// Logger implementation
Logger::Logger(const std::string& name) : name(name) {}

void Logger::trace(const std::string& message, const std::string& function_name, 
                   const std::string& file_name, uint32_t line_number) noexcept {
    if (is_enabled(LogLevel::TRACE)) {
        log(LogLevel::TRACE, message, function_name, file_name, line_number);
    }
}

void Logger::debug(const std::string& message, const std::string& function_name,
                   const std::string& file_name, uint32_t line_number) noexcept {
    if (is_enabled(LogLevel::DEBUG)) {
        log(LogLevel::DEBUG, message, function_name, file_name, line_number);
    }
}

void Logger::info(const std::string& message, const std::string& function_name,
                  const std::string& file_name, uint32_t line_number) noexcept {
    if (is_enabled(LogLevel::INFO)) {
        log(LogLevel::INFO, message, function_name, file_name, line_number);
    }
}

void Logger::warning(const std::string& message, const std::string& function_name,
                     const std::string& file_name, uint32_t line_number) noexcept {
    if (is_enabled(LogLevel::WARNING)) {
        log(LogLevel::WARNING, message, function_name, file_name, line_number);
    }
}

void Logger::error(const std::string& message, const std::string& function_name,
                   const std::string& file_name, uint32_t line_number) noexcept {
    if (is_enabled(LogLevel::ERROR)) {
        log(LogLevel::ERROR, message, function_name, file_name, line_number);
    }
}

void Logger::critical(const std::string& message, const std::string& function_name,
                      const std::string& file_name, uint32_t line_number) noexcept {
    if (is_enabled(LogLevel::CRITICAL)) {
        log(LogLevel::CRITICAL, message, function_name, file_name, line_number);
    }
}

void Logger::set_level(LogLevel level) noexcept {
    this->level.store(level);
}

bool Logger::is_enabled(LogLevel level) const noexcept {
    return level >= this->level.load();
}

void Logger::add_handler(std::unique_ptr<LogHandler> handler) noexcept {
    std::lock_guard<std::mutex> lock(handlers_mutex);
    handlers.push_back(std::move(handler));
}

void Logger::remove_handler(LogHandler* handler) noexcept {
    std::lock_guard<std::mutex> lock(handlers_mutex);
    handlers.erase(
        std::remove_if(handlers.begin(), handlers.end(),
            [handler](const std::unique_ptr<LogHandler>& h) {
                return h.get() == handler;
            }),
        handlers.end()
    );
}

void Logger::clear_handlers() noexcept {
    std::lock_guard<std::mutex> lock(handlers_mutex);
    handlers.clear();
}

void Logger::log(LogLevel level, const std::string& message,
                 const std::string& function_name, const std::string& file_name,
                 uint32_t line_number) noexcept {
    LogRecord record = create_record(level, message, function_name, file_name, line_number);
    
    std::lock_guard<std::mutex> lock(handlers_mutex);
    for (auto& handler : handlers) {
        if (handler) {
            handler->handle(record);
        }
    }
}

LogRecord Logger::create_record(LogLevel level, const std::string& message,
                               const std::string& function_name, const std::string& file_name,
                               uint32_t line_number) noexcept {
    LogRecord record;
    record.level = level;
    record.logger_name = name;
    record.message = message;
    record.function_name = function_name;
    record.file_name = file_name;
    record.line_number = line_number;
    record.timestamp = std::chrono::system_clock::now();
    record.thread_id = std::this_thread::get_id();
    record.sequence_number = ++sequence_counter;
    return record;
}

// LoggerManager implementation
LoggerManager& LoggerManager::get_instance() noexcept {
    static LoggerManager instance;
    return instance;
}

Logger* LoggerManager::get_logger(const std::string& name) noexcept {
    std::lock_guard<std::mutex> lock(loggers_mutex);
    
    auto it = loggers.find(name);
    if (it != loggers.end()) {
        return it->second.get();
    }
    
    return create_logger(name);
}

Logger* LoggerManager::get_root_logger() noexcept {
    return get_logger("root");
}

void LoggerManager::set_default_level(LogLevel level) noexcept {
    default_level.store(level);
}

void LoggerManager::shutdown() noexcept {
    std::lock_guard<std::mutex> lock(loggers_mutex);
    loggers.clear();
}

Logger* LoggerManager::create_logger(const std::string& name) noexcept {
    auto logger = std::make_unique<Logger>(name);
    logger->set_level(default_level.load());
    
    // Add default console handler
    auto console_handler = std::make_unique<ConsoleHandler>(true);
    logger->add_handler(std::move(console_handler));
    
    Logger* logger_ptr = logger.get();
    loggers[name] = std::move(logger);
    
    return logger_ptr;
}



// LoggerManager missing implementations
LogLevel LoggerManager::get_default_level() const noexcept {
    return default_level.load();
}

// JsonFormatter missing implementations
std::string JsonFormatter::get_name() const {
    return "JsonFormatter";
}

std::string JsonFormatter::format(const LogRecord& record) const {
    // High-performance JSON formatting
    std::ostringstream oss;
    oss << "{";
    oss << "\"timestamp\":\"" << std::chrono::duration_cast<std::chrono::milliseconds>(record.timestamp.time_since_epoch()).count() << "\",";
    oss << "\"level\":\"" << LOG_LEVEL_STRINGS[static_cast<uint8_t>(record.level)] << "\",";
    oss << "\"logger\":\"" << escape_json_string(record.logger_name) << "\",";
    oss << "\"message\":\"" << escape_json_string(record.message) << "\",";
    oss << "\"function\":\"" << escape_json_string(record.function_name) << "\",";
    oss << "\"file\":\"" << escape_json_string(record.file_name) << "\",";
    oss << "\"line\":" << record.line_number << ",";
    oss << "\"thread_id\":\"" << record.thread_id << "\",";
    oss << "\"sequence\":" << record.sequence_number;
    oss << "}";
    return oss.str();
}

std::string JsonFormatter::escape_json_string(const std::string& str) const noexcept {
    std::string result;
    result.reserve(str.length());
    
    for (char c : str) {
        switch (c) {
            case '"': result += "\\\""; break;
            case '\\': result += "\\\\"; break;
            case '\b': result += "\\b"; break;
            case '\f': result += "\\f"; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default: result += c; break;
        }
    }
    return result;
}



// Explicit template instantiations for common types - commented out due to template conflicts
// template class Logger<ConsoleHandler>;
// template class Logger<FileHandler>;
// template class Logger<RotatingFileHandler>;
// template class Logger<AsyncHandler>;

} // namespace orderbook
