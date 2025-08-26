#pragma once

#include <string>
#include <memory>
#include <mutex>
#include <fstream>
#include <sstream>
#include <chrono>
#include <atomic>
#include <functional>
#include <vector>
#include <unordered_map>

namespace orderbook {

// Forward declarations
class Logger;
class LogFormatter;
class LogHandler;
class LogRecord;

// Log levels
enum class LogLevel : uint8_t {
    TRACE = 0,
    DEBUG = 1,
    INFO = 2,
    WARNING = 3,
    ERROR = 4,
    CRITICAL = 5,
    OFF = 6
};

// Log level strings
constexpr const char* LOG_LEVEL_STRINGS[] = {
    "TRACE",
    "DEBUG", 
    "INFO",
    "WARNING",
    "ERROR",
    "CRITICAL",
    "OFF"
};

// Log record structure
struct LogRecord {
    LogLevel level;
    std::string logger_name;
    std::string message;
    std::string function_name;
    std::string file_name;
    uint32_t line_number;
    std::chrono::system_clock::time_point timestamp;
    std::thread::id thread_id;
    uint64_t sequence_number;
    
    LogRecord() noexcept
        : level(LogLevel::INFO)
        , line_number(0)
        , sequence_number(0) {}
};

// Log formatter interface
class LogFormatter {
public:
    virtual ~LogFormatter() = default;
    virtual std::string format(const LogRecord& record) const = 0;
    virtual std::string get_name() const = 0;
};

// Simple text formatter
class SimpleTextFormatter : public LogFormatter {
public:
    explicit SimpleTextFormatter(const std::string& format_pattern = "%Y-%m-%d %H:%M:%S.%3N [%L] [%N] %M");
    
    std::string format(const LogRecord& record) const override;
    std::string get_name() const override;
    
    void set_format_pattern(const std::string& pattern) noexcept;
    
private:
    std::string format_pattern;
    
    // Format specifiers
    static constexpr char TIME_SPECIFIER = '%';
    static constexpr char YEAR_SPECIFIER = 'Y';
    static constexpr char MONTH_SPECIFIER = 'M';
    static constexpr char DAY_SPECIFIER = 'D';
    static constexpr char HOUR_SPECIFIER = 'H';
    static constexpr char MINUTE_SPECIFIER = 'm';
    static constexpr char SECOND_SPECIFIER = 'S';
    static constexpr char MILLISECOND_SPECIFIER = '3';
    static constexpr char NANOSECOND_SPECIFIER = 'N';
    static constexpr char LEVEL_SPECIFIER = 'L';
    static constexpr char LOGGER_SPECIFIER = 'N';
    static constexpr char MESSAGE_SPECIFIER = 'M';
    static constexpr char FUNCTION_SPECIFIER = 'F';
    static constexpr char FILE_SPECIFIER = 'f';
    static constexpr char LINE_SPECIFIER = 'l';
    static constexpr char THREAD_SPECIFIER = 'T';
    static constexpr char SEQUENCE_SPECIFIER = 's';
    
    std::string format_timestamp(const LogRecord& record) const noexcept;
    std::string format_level(const LogRecord& record) const noexcept;
    std::string format_thread_id(const LogRecord& record) const noexcept;
};

// JSON formatter
class JsonFormatter : public LogFormatter {
public:
    JsonFormatter() = default;
    
    std::string format(const LogRecord& record) const override;
    std::string get_name() const override;
    
private:
    std::string escape_json_string(const std::string& str) const noexcept;
};

// Log handler interface
class LogHandler {
public:
    virtual ~LogHandler() = default;
    virtual void handle(const LogRecord& record) noexcept = 0;
    virtual void flush() noexcept = 0;
    virtual void close() noexcept = 0;
    virtual bool is_enabled() const noexcept = 0;
    virtual void set_enabled(bool enabled) noexcept = 0;
    
    void set_formatter(std::unique_ptr<LogFormatter> formatter) noexcept;
    LogFormatter* get_formatter() const noexcept;
    
protected:
    std::unique_ptr<LogFormatter> formatter;
    std::atomic<bool> enabled{true};
};

// Console handler
class ConsoleHandler : public LogHandler {
public:
    explicit ConsoleHandler(bool use_colors = true);
    
    void handle(const LogRecord& record) noexcept override;
    void flush() noexcept override;
    void close() noexcept override;
    bool is_enabled() const noexcept override;
    void set_enabled(bool enabled) noexcept override;
    
    void set_use_colors(bool use_colors) noexcept;
    void set_output_stream(std::ostream& stream) noexcept;
    
private:
    bool use_colors_;
    std::ostream* output_stream;
    mutable std::mutex mutex;
    
    std::string get_level_color(LogLevel level) const noexcept;
    std::string get_reset_color() const noexcept;
};

// File handler
class FileHandler : public LogHandler {
public:
    explicit FileHandler(const std::string& filename, 
                        bool append = true,
                        size_t max_file_size = 0,
                        size_t max_files = 0);
    
    void handle(const LogRecord& record) noexcept override;
    void flush() noexcept override;
    void close() noexcept override;
    bool is_enabled() const noexcept override;
    void set_enabled(bool enabled) noexcept override;
    
    void set_filename(const std::string& filename) noexcept;
    std::string get_filename() const noexcept;
    void set_max_file_size(size_t max_size) noexcept;
    void set_max_files(size_t max_files) noexcept;
    
private:
    std::string filename;
    std::ofstream file_stream;
    size_t max_file_size;
    size_t max_files;
    size_t current_file_size;
    mutable std::mutex file_mutex;
    
    void rotate_file() noexcept;
    void open_file() noexcept;
    bool should_rotate() const noexcept;
};

// Rotating file handler
class RotatingFileHandler : public LogHandler {
public:
    explicit RotatingFileHandler(const std::string& base_filename,
                                size_t max_file_size,
                                size_t max_files = 5);
    
    void handle(const LogRecord& record) noexcept override;
    void flush() noexcept override;
    void close() noexcept override;
    bool is_enabled() const noexcept override;
    void set_enabled(bool enabled) noexcept override;
    
private:
    std::string base_filename;
    size_t max_file_size;
    size_t max_files;
    size_t current_file_size;
    std::ofstream current_file;
    mutable std::mutex file_mutex;
    
    void rotate_files() noexcept;
    std::string get_filename_with_suffix(size_t suffix) const noexcept;
    void remove_old_files() noexcept;
};

// Async handler for high-performance logging
class AsyncHandler : public LogHandler {
public:
    explicit AsyncHandler(std::unique_ptr<LogHandler> handler,
                         size_t queue_size = 10000,
                         size_t flush_interval_ms = 100);
    
    void handle(const LogRecord& record) noexcept override;
    void flush() noexcept override;
    void close() noexcept override;
    bool is_enabled() const noexcept override;
    void set_enabled(bool enabled) noexcept override;
    
    void start() noexcept;
    void stop() noexcept;
    bool is_running() const noexcept;
    
private:
    std::unique_ptr<LogHandler> wrapped_handler;
    std::vector<LogRecord> record_queue;
    size_t queue_size;
    size_t flush_interval_ms;
    std::atomic<bool> running{false};
    std::thread worker_thread;
    mutable std::mutex queue_mutex;
    std::condition_variable queue_cv;
    
    void worker_loop() noexcept;
    void process_queue() noexcept;
};

// Main logger class
class Logger {
public:
    explicit Logger(const std::string& name);
    ~Logger() = default;
    
    // Logging methods
    void trace(const std::string& message, 
               const std::string& function_name = "",
               const std::string& file_name = "",
               uint32_t line_number = 0) noexcept;
               
    void debug(const std::string& message,
               const std::string& function_name = "",
               const std::string& file_name = "",
               uint32_t line_number = 0) noexcept;
               
    void info(const std::string& message,
              const std::string& function_name = "",
              const std::string& file_name = "",
              uint32_t line_number = 0) noexcept;
              
    void warning(const std::string& message,
                 const std::string& function_name = "",
                 const std::string& file_name = "",
                 uint32_t line_number = 0) noexcept;
                 
    void error(const std::string& message,
               const std::string& function_name = "",
               const std::string& file_name = "",
               uint32_t line_number = 0) noexcept;
               
    void critical(const std::string& message,
                  const std::string& function_name = "",
                  const std::string& file_name = "",
                  uint32_t line_number = 0) noexcept;
    
    // Log level control
    void set_level(LogLevel level) noexcept;
    LogLevel get_level() const noexcept;
    bool is_enabled(LogLevel level) const noexcept;
    
    // Handler management
    void add_handler(std::unique_ptr<LogHandler> handler) noexcept;
    void remove_handler(LogHandler* handler) noexcept;
    void clear_handlers() noexcept;
    
    // Utility methods
    const std::string& get_name() const noexcept;
    void set_name(const std::string& new_name) noexcept;
    
private:
    std::string name;
    std::atomic<LogLevel> level{LogLevel::INFO};
    std::vector<std::unique_ptr<LogHandler>> handlers;
    mutable std::mutex handlers_mutex;
    std::atomic<uint64_t> sequence_counter{0};
    
    void log(LogLevel level,
             const std::string& message,
             const std::string& function_name,
             const std::string& file_name,
             uint32_t line_number) noexcept;
             
    LogRecord create_record(LogLevel level,
                           const std::string& message,
                           const std::string& function_name,
                           const std::string& file_name,
                           uint32_t line_number) noexcept;
};

// Logger manager for global logger access
class LoggerManager {
public:
    static LoggerManager& get_instance() noexcept;
    
    Logger* get_logger(const std::string& name) noexcept;
    Logger* get_root_logger() noexcept;
    
    void set_default_level(LogLevel level) noexcept;
    LogLevel get_default_level() const noexcept;
    
    void shutdown() noexcept;
    
private:
    LoggerManager() = default;
    ~LoggerManager() = default;
    
    std::atomic<LogLevel> default_level{LogLevel::INFO};
    std::unordered_map<std::string, std::unique_ptr<Logger>> loggers;
    mutable std::mutex loggers_mutex;
    
    Logger* create_logger(const std::string& name) noexcept;
};

// Global logger functions
Logger* get_logger(const std::string& name = "root") noexcept;
void set_log_level(LogLevel level) noexcept;
void add_log_handler(std::unique_ptr<LogHandler> handler) noexcept;

// Utility macros for easy logging
#define LOG_TRACE(message) \
    orderbook::get_logger()->trace(message, __FUNCTION__, __FILE__, __LINE__)

#define LOG_DEBUG(message) \
    orderbook::get_logger()->debug(message, __FUNCTION__, __FILE__, __LINE__)

#define LOG_INFO(message) \
    orderbook::get_logger()->info(message, __FUNCTION__, __FILE__, __LINE__)

#define LOG_WARNING(message) \
    orderbook::get_logger()->warning(message, __FUNCTION__, __FILE__, __LINE__)

#define LOG_ERROR(message) \
    orderbook::get_logger()->error(message, __FUNCTION__, __FILE__, __LINE__)

#define LOG_CRITICAL(message) \
    orderbook::get_logger()->critical(message, __FUNCTION__, __FILE__, __LINE__)

// Conditional logging macros
#define LOG_TRACE_IF(condition, message) \
    if (condition) orderbook::get_logger()->trace(message, __FUNCTION__, __FILE__, __LINE__)

#define LOG_DEBUG_IF(condition, message) \
    if (condition) orderbook::get_logger()->debug(message, __FUNCTION__, __FILE__, __LINE__)

#define LOG_INFO_IF(condition, message) \
    if (condition) orderbook::get_logger()->info(message, __FUNCTION__, __FILE__, __LINE__)

#define LOG_WARNING_IF(condition, message) \
    if (condition) orderbook::get_logger()->warning(message, __FUNCTION__, __FILE__, __LINE__)

#define LOG_ERROR_IF(condition, message) \
    if (condition) orderbook::get_logger()->error(message, __FUNCTION__, __FILE__, __LINE__)

#define LOG_CRITICAL_IF(condition, message) \
    if (condition) orderbook::get_logger()->critical(message, __FUNCTION__, __FILE__, __LINE__)

// Performance logging macros
#define LOG_PERFORMANCE(operation, duration) \
    orderbook::get_logger()->info("Performance: " + std::string(operation) + " took " + \
                                 orderbook::format_duration(duration), __FUNCTION__, __FILE__, __LINE__)

#define LOG_LATENCY(operation, latency_ns) \
    orderbook::get_logger()->info("Latency: " + std::string(operation) + " = " + \
                                 std::to_string(latency_ns.count()) + "ns", __FUNCTION__, __FILE__, __LINE__)

// Stream-based logging
class LogStream {
public:
    explicit LogStream(Logger* logger, LogLevel level) noexcept;
    ~LogStream() noexcept;
    
    template<typename T>
    LogStream& operator<<(const T& value) {
        stream << value;
        return *this;
    }
    
private:
    Logger* logger;
    LogLevel level;
    std::ostringstream stream;
};

#define LOG_STREAM(level) \
    orderbook::LogStream(orderbook::get_logger(), level)

#define LOG_TRACE_STREAM() LOG_STREAM(orderbook::LogLevel::TRACE)
#define LOG_DEBUG_STREAM() LOG_STREAM(orderbook::LogLevel::DEBUG)
#define LOG_INFO_STREAM() LOG_STREAM(orderbook::LogLevel::INFO)
#define LOG_WARNING_STREAM() LOG_STREAM(orderbook::LogLevel::WARNING)
#define LOG_ERROR_STREAM() LOG_STREAM(orderbook::LogLevel::ERROR)
#define LOG_CRITICAL_STREAM() LOG_STREAM(orderbook::LogLevel::CRITICAL)

} // namespace orderbook
