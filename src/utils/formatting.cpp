#include "formatting.hpp"
#include <chrono>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cctype>

namespace orderbook {

// Price formatting utilities
std::string format_price(int64_t price) noexcept {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << (price / 100.0);
    return oss.str();
}

std::string format_price_compact(int64_t price) noexcept {
    std::ostringstream oss;
    oss << (price / 100.0);
    return oss.str();
}

std::string format_price_with_currency(int64_t price, const std::string& currency) noexcept {
    return format_price(price) + " " + currency;
}

// Side formatting utilities
std::string get_side_string(Side side) noexcept {
    switch (side) {
        case Side::BUY: return "BUY";
        case Side::SELL: return "SELL";
        default: return "UNKNOWN";
    }
}

std::string get_side_symbol(Side side) noexcept {
    switch (side) {
        case Side::BUY: return "B";
        case Side::SELL: return "S";
        default: return "?";
    }
}

std::string get_side_description(Side side) noexcept {
    switch (side) {
        case Side::BUY: return "Buy Order";
        case Side::SELL: return "Sell Order";
        default: return "Unknown Side";
    }
}

// Order type formatting utilities
std::string get_order_type_string(OrderType type) noexcept {
    switch (type) {
        case OrderType::LIMIT: return "LIMIT";
        case OrderType::MARKET: return "MARKET";
        case OrderType::IOC: return "IOC";
        case OrderType::FOK: return "FOK";
        default: return "UNKNOWN";
    }
}

std::string get_order_type_description(OrderType type) noexcept {
    switch (type) {
        case OrderType::LIMIT: return "Limit Order";
        case OrderType::MARKET: return "Market Order";
        case OrderType::IOC: return "Immediate or Cancel";
        case OrderType::FOK: return "Fill or Kill";
        default: return "Unknown Order Type";
    }
}

// Order status formatting utilities
std::string get_order_status_string(OrderStatus status) noexcept {
    switch (status) {
        case OrderStatus::PENDING: return "PENDING";
        case OrderStatus::ACTIVE: return "ACTIVE";
        case OrderStatus::PARTIALLY_FILLED: return "PARTIALLY_FILLED";
        case OrderStatus::FILLED: return "FILLED";
        case OrderStatus::CANCELLED: return "CANCELLED";
        case OrderStatus::REJECTED: return "REJECTED";
        case OrderStatus::EXPIRED: return "EXPIRED";
        default: return "UNKNOWN";
    }
}

std::string get_order_status_description(OrderStatus status) noexcept {
    switch (status) {
        case OrderStatus::PENDING: return "Order Pending";
        case OrderStatus::ACTIVE: return "Order Active";
        case OrderStatus::PARTIALLY_FILLED: return "Partially Filled";
        case OrderStatus::FILLED: return "Fully Filled";
        case OrderStatus::CANCELLED: return "Order Cancelled";
        case OrderStatus::REJECTED: return "Order Rejected";
        case OrderStatus::EXPIRED: return "Order Expired";
        default: return "Unknown Status";
    }
}

// Quantity formatting utilities
std::string format_quantity(uint64_t quantity) noexcept {
    return std::to_string(quantity);
}

std::string format_quantity_compact(uint64_t quantity) noexcept {
    if (quantity >= 1000000) {
        return std::to_string(quantity / 1000000) + "M";
    } else if (quantity >= 1000) {
        return std::to_string(quantity / 1000) + "K";
    }
    return std::to_string(quantity);
}

std::string format_quantity_with_unit(uint64_t quantity, const std::string& unit) noexcept {
    if (unit.empty()) {
        return format_quantity(quantity);
    }
    return format_quantity(quantity) + " " + unit;
}

// Time formatting utilities
std::string format_timestamp(const std::chrono::high_resolution_clock::time_point& timestamp) noexcept {
    auto duration = timestamp.time_since_epoch();
    auto nanoseconds = std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count();
    return std::to_string(nanoseconds);
}

std::string format_timestamp_compact(const std::chrono::high_resolution_clock::time_point& timestamp) noexcept {
    auto duration = timestamp.time_since_epoch();
    auto microseconds = std::chrono::duration_cast<std::chrono::microseconds>(duration).count();
    return std::to_string(microseconds);
}

std::string format_timestamp_human_readable(const std::chrono::high_resolution_clock::time_point& timestamp) noexcept {
    auto now = std::chrono::high_resolution_clock::now();
    auto duration = now - timestamp;
    auto seconds = std::chrono::duration_cast<std::chrono::seconds>(duration).count();
    
    if (seconds < 60) return std::to_string(seconds) + "s ago";
    if (seconds < 3600) return std::to_string(seconds / 60) + "m ago";
    if (seconds < 86400) return std::to_string(seconds / 3600) + "h ago";
    return std::to_string(seconds / 86400) + "d ago";
}

// ID formatting utilities
std::string format_order_id(uint64_t id) noexcept {
    return "O" + std::to_string(id);
}

std::string format_trade_id(uint64_t id) noexcept {
    return "T" + std::to_string(id);
}

std::string format_user_id(uint64_t id) noexcept {
    return "U" + std::to_string(id);
}

// Performance formatting utilities
std::string format_latency_ns(uint64_t nanoseconds) noexcept {
    if (nanoseconds < 1000) return std::to_string(nanoseconds) + " ns";
    if (nanoseconds < 1000000) return std::to_string(nanoseconds / 1000) + " μs";
    return std::to_string(nanoseconds / 1000000) + " ms";
}

std::string format_throughput_ops_per_sec(uint64_t operations_per_second) noexcept {
    if (operations_per_second < 1000) return std::to_string(operations_per_second) + " ops/s";
    if (operations_per_second < 1000000) return std::to_string(operations_per_second / 1000) + "K ops/s";
    return std::to_string(operations_per_second / 1000000) + "M ops/s";
}

std::string format_memory_bytes(uint64_t bytes) noexcept {
    if (bytes < 1024) return std::to_string(bytes) + " B";
    if (bytes < 1024 * 1024) return std::to_string(bytes / 1024) + " KB";
    if (bytes < 1024 * 1024 * 1024) return std::to_string(bytes / (1024 * 1024)) + " MB";
    return std::to_string(bytes / (1024 * 1024 * 1024)) + " GB";
}

// Error formatting utilities
std::string format_error_code(int error_code) noexcept {
    return "ERR" + std::to_string(error_code);
}

std::string format_error_message(const std::string& error_message) noexcept {
    return "ERROR: " + error_message;
}

// Table formatting utilities
std::string format_table_header(const std::vector<std::string>& headers) noexcept {
    std::ostringstream oss;
    for (const auto& header : headers) {
        oss << "| " << header << " ";
    }
    oss << "|";
    return oss.str();
}

std::string format_table_row(const std::vector<std::string>& values) noexcept {
    std::ostringstream oss;
    for (const auto& value : values) {
        oss << "| " << value << " ";
    }
    oss << "|";
    return oss.str();
}

std::string format_table_separator(size_t total_width) noexcept {
    return std::string(total_width, '-');
}

// JSON formatting utilities
std::string format_json_key_value(const std::string& key, const std::string& value) noexcept {
    return "\"" + key + "\": \"" + value + "\"";
}

std::string format_json_string(const std::string& str) noexcept {
    return "\"" + str + "\"";
}

std::string format_json_number(double number) noexcept {
    return std::to_string(number);
}

std::string format_json_boolean(bool value) noexcept {
    return value ? "true" : "false";
}

// CSV formatting utilities
std::string format_csv_field(const std::string& field) noexcept {
    if (field.find(',') != std::string::npos || field.find('"') != std::string::npos) {
        return "\"" + field + "\"";
    }
    return field;
}

std::string format_csv_row(const std::vector<std::string>& fields) noexcept {
    std::ostringstream oss;
    for (size_t i = 0; i < fields.size(); ++i) {
        if (i > 0) oss << ",";
        oss << format_csv_field(fields[i]);
    }
    return oss.str();
}

// HTML formatting utilities
std::string format_html_tag(const std::string& tag, const std::string& content, const std::string& attributes) noexcept {
    if (attributes.empty()) {
        return "<" + tag + ">" + content + "</" + tag + ">";
    }
    return "<" + tag + " " + attributes + ">" + content + "</" + tag + ">";
}

std::string format_html_table_cell(const std::string& content, const std::string& attributes) noexcept {
    return format_html_tag("td", content, attributes);
}

std::string format_html_table_header(const std::string& content, const std::string& attributes) noexcept {
    return format_html_tag("th", content, attributes);
}

// Logging formatting utilities
std::string format_log_level(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::TRACE: return "TRACE";
        case LogLevel::DEBUG: return "DEBUG";
        case LogLevel::INFO: return "INFO";
        case LogLevel::WARNING: return "WARNING";
        case LogLevel::ERROR: return "ERROR";
        case LogLevel::CRITICAL: return "CRITICAL";
        default: return "UNKNOWN";
    }
}

std::string format_log_message(LogLevel level, const std::string& message, const std::string& source) noexcept {
    std::ostringstream oss;
    oss << "[" << format_log_level(level) << "]";
    if (!source.empty()) {
        oss << " [" << source << "]";
    }
    oss << " " << message;
    return oss.str();
}

// Debug formatting utilities
std::string format_debug_info(const std::string& key, const std::string& value) noexcept {
    return key + ": " + value;
}

std::string format_debug_object(const std::string& object_name, const std::vector<std::pair<std::string, std::string>>& fields) noexcept {
    std::ostringstream oss;
    oss << object_name << " {";
    for (size_t i = 0; i < fields.size(); ++i) {
        if (i > 0) oss << ", ";
        oss << fields[i].first << ": " << fields[i].second;
    }
    oss << "}";
    return oss.str();
}

// Statistics formatting utilities
std::string format_statistics_summary(const std::string& title, const std::vector<std::pair<std::string, std::string>>& stats) noexcept {
    std::ostringstream oss;
    oss << title << ":\n";
    for (const auto& stat : stats) {
        oss << "  " << stat.first << ": " << stat.second << "\n";
    }
    return oss.str();
}

std::string format_percentage(double percentage) noexcept {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << percentage << "%";
    return oss.str();
}

std::string format_ratio(uint64_t numerator, uint64_t denominator) noexcept {
    if (denominator == 0) return "N/A";
    double ratio = static_cast<double>(numerator) / denominator;
    return format_percentage(ratio * 100);
}

// Order type to string conversion
std::string order_type_to_string(OrderType type) noexcept {
    return get_order_type_string(type);
}

// String utilities
std::vector<std::string> split(const std::string& str, char delimiter) noexcept {
    std::vector<std::string> tokens;
    std::string token;
    std::istringstream tokenStream(str);
    while (std::getline(tokenStream, token, delimiter)) {
        tokens.push_back(token);
    }
    return tokens;
}

std::string to_lower(const std::string& str) noexcept {
    std::string result = str;
    std::transform(result.begin(), result.end(), result.begin(), ::tolower);
    return result;
}

std::string to_upper(const std::string& str) noexcept {
    std::string result = str;
    std::transform(result.begin(), result.end(), result.begin(), ::toupper);
    return result;
}

} // namespace orderbook
