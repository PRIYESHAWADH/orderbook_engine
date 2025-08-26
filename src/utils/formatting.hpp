#pragma once

#include <string>
#include <sstream>
#include <iomanip>
#include <cstdint>
#include <chrono>
#include "../core/order.hpp"
#include "../utils/logger.hpp"



namespace orderbook {

// Price formatting utilities
std::string format_price(int64_t price) noexcept;
std::string format_price_compact(int64_t price) noexcept;
std::string format_price_with_currency(int64_t price, const std::string& currency = "USD") noexcept;

// Side formatting utilities
std::string get_side_string(Side side) noexcept;
std::string get_side_symbol(Side side) noexcept;
std::string get_side_description(Side side) noexcept;

// Order type formatting utilities
std::string get_order_type_string(OrderType type) noexcept;
std::string get_order_type_description(OrderType type) noexcept;

// Order status formatting utilities
std::string get_order_status_string(OrderStatus status) noexcept;
std::string get_order_status_description(OrderStatus status) noexcept;

// Quantity formatting utilities
std::string format_quantity(uint64_t quantity) noexcept;
std::string format_quantity_compact(uint64_t quantity) noexcept;
std::string format_quantity_with_unit(uint64_t quantity, const std::string& unit = "") noexcept;

// Time formatting utilities
std::string format_timestamp(const std::chrono::high_resolution_clock::time_point& timestamp) noexcept;
std::string format_timestamp_compact(const std::chrono::high_resolution_clock::time_point& timestamp) noexcept;
std::string format_timestamp_human_readable(const std::chrono::high_resolution_clock::time_point& timestamp) noexcept;

// ID formatting utilities
std::string format_order_id(uint64_t id) noexcept;
std::string format_trade_id(uint64_t id) noexcept;
std::string format_user_id(uint64_t id) noexcept;

// Performance formatting utilities
std::string format_latency_ns(uint64_t nanoseconds) noexcept;
std::string format_throughput_ops_per_sec(uint64_t operations_per_second) noexcept;
std::string format_memory_bytes(uint64_t bytes) noexcept;

// Error formatting utilities
std::string format_error_code(int error_code) noexcept;
std::string format_error_message(const std::string& error_message) noexcept;

// Table formatting utilities
std::string format_table_header(const std::vector<std::string>& headers) noexcept;
std::string format_table_row(const std::vector<std::string>& values) noexcept;
std::string format_table_separator(size_t total_width) noexcept;

// JSON formatting utilities
std::string format_json_key_value(const std::string& key, const std::string& value) noexcept;
std::string format_json_string(const std::string& str) noexcept;
std::string format_json_number(double number) noexcept;
std::string format_json_boolean(bool value) noexcept;

// CSV formatting utilities
std::string format_csv_field(const std::string& field) noexcept;
std::string format_csv_row(const std::vector<std::string>& fields) noexcept;

// HTML formatting utilities
std::string format_html_tag(const std::string& tag, const std::string& content, const std::string& attributes = "") noexcept;
std::string format_html_table_cell(const std::string& content, const std::string& attributes = "") noexcept;
std::string format_html_table_header(const std::string& content, const std::string& attributes = "") noexcept;

// Logging formatting utilities
std::string format_log_level(LogLevel level) noexcept;
std::string format_log_message(LogLevel level, const std::string& message, const std::string& source = "") noexcept;

// Debug formatting utilities
std::string format_debug_info(const std::string& key, const std::string& value) noexcept;
std::string format_debug_object(const std::string& object_name, const std::vector<std::pair<std::string, std::string>>& fields) noexcept;

// Statistics formatting utilities
std::string format_statistics_summary(const std::string& title, const std::vector<std::pair<std::string, std::string>>& stats) noexcept;
std::string format_percentage(double percentage) noexcept;
std::string format_ratio(uint64_t numerator, uint64_t denominator) noexcept;

        // Order type to string conversion
        std::string order_type_to_string(OrderType type) noexcept;
        
        // String utilities
        std::vector<std::string> split(const std::string& str, char delimiter) noexcept;
        std::string to_lower(const std::string& str) noexcept;
        std::string to_upper(const std::string& str) noexcept;

} // namespace orderbook
