#pragma once

#include <memory>
#include <string>
#include <vector>
#include <atomic>
#include <thread>
#include <condition_variable>
#include <mutex>
#include <queue>
#include <functional>

#include "../core/matching_engine.hpp"
#include "../core/order_book.hpp"
#include "../utils/logger.hpp"
#include "../utils/time_utils.hpp"

namespace orderbook {

/**
 * @brief Command structure for CLI operations
 */
struct CLICommand {
    enum class Type {
        PLACE_ORDER,
        CANCEL_ORDER,
        MODIFY_ORDER,
        GET_ORDER_STATUS,
        GET_ORDER_BOOK,
        GET_TRADES,
        GET_STATISTICS,
        HELP,
        QUIT,
        UNKNOWN
    };

    Type type;
    std::vector<std::string> arguments;
    std::string raw_command;
    
    CLICommand() : type(Type::UNKNOWN) {}
    CLICommand(Type t, const std::vector<std::string>& args, const std::string& raw) 
        : type(t), arguments(args), raw_command(raw) {}
};

/**
 * @brief Response structure for CLI operations
 */
struct CLIResponse {
    bool success;
    std::string message;
    std::string data;
    uint64_t timestamp;
    
    CLIResponse() : success(false), timestamp(0) {}
    CLIResponse(bool s, const std::string& msg, const std::string& d = "", uint64_t ts = 0)
        : success(s), message(msg), data(d), timestamp(ts) {}
};

/**
 * @brief CLI Interface for the Order Book Engine
 * 
 * Provides an interactive command-line interface for:
 * - Order management (place, cancel, modify)
 * - Market data queries
 * - System statistics
 * - Performance monitoring
 * - Interactive trading simulation
 */
class CLIInterface {
public:
    /**
     * @brief Constructor
     * @param matching_engine Reference to the matching engine
     * @param logger Reference to the logger
     */
    CLIInterface(std::shared_ptr<MatchingEngineManager> matching_engine, 
                 std::shared_ptr<LoggerManager> logger);
    
    /**
     * @brief Destructor
     */
    ~CLIInterface();
    
    /**
     * @brief Start the CLI interface
     * @return Exit code
     */
    int run();
    
    /**
     * @brief Stop the CLI interface
     */
    void stop();
    
    /**
     * @brief Check if CLI is running
     * @return True if running
     */
    bool is_running() const { return running_.load(); }

private:
    // Core components
    std::shared_ptr<MatchingEngineManager> matching_engine_;
    std::shared_ptr<LoggerManager> logger_;
    std::shared_ptr<OrderBookManager> order_book_manager_;
    
    // CLI state
    std::atomic<bool> running_;
    std::atomic<bool> should_stop_;
    std::thread cli_thread_;
    std::mutex input_mutex_;
    std::condition_variable input_cv_;
    
    // Command processing
    std::queue<CLICommand> command_queue_;
    std::mutex queue_mutex_;
    
    // Configuration
    struct Config {
        std::string prompt = "orderbook> ";
        std::string history_file = ".orderbook_history";
        size_t max_history_size = 1000;
        bool enable_auto_completion = true;
        bool enable_syntax_highlighting = true;
        bool enable_progress_bars = true;
        std::string date_format = "%Y-%m-%d %H:%M:%S";
        std::string time_format = "%H:%M:%S.%3N";
    } config_;
    
    // Statistics
    struct Statistics {
        std::atomic<uint64_t> commands_processed{0};
        std::atomic<uint64_t> orders_placed{0};
        std::atomic<uint64_t> orders_cancelled{0};
        std::atomic<uint64_t> orders_modified{0};
        std::atomic<uint64_t> queries_executed{0};
        std::atomic<uint64_t> errors_encountered{0};
        std::atomic<uint64_t> total_latency{0};
        std::atomic<uint64_t> min_latency{UINT64_MAX};
        std::atomic<uint64_t> max_latency{0};
    } stats_;
    
    // Command processing methods
    CLICommand parse_command(const std::string& input);
    CLIResponse execute_command(const CLICommand& command);
    void process_command_queue();
    
    // Order management commands
    CLIResponse handle_place_order(const std::vector<std::string>& args);
    CLIResponse handle_cancel_order(const std::vector<std::string>& args);
    CLIResponse handle_modify_order(const std::vector<std::string>& args);
    CLIResponse handle_get_order_status(const std::vector<std::string>& args);
    
    // Market data commands
    CLIResponse handle_get_order_book(const std::vector<std::string>& args);
    CLIResponse handle_get_trades(const std::vector<std::string>& args);
    CLIResponse handle_get_statistics(const std::vector<std::string>& args);
    
    // Utility commands
    CLIResponse handle_help(const std::vector<std::string>& args);
    CLIResponse handle_quit(const std::vector<std::string>& args);
    
    // Display methods
    void display_order_book(const std::string& symbol);
    void display_recent_trades(const std::string& symbol);
    void display_order_status(uint64_t order_id);
    
    // Helper methods
    std::string format_order_book(const OrderBook& book, size_t depth = 10);
    std::string format_trades(const std::vector<TradeExecution>& trades, size_t limit = 20);
    std::string format_statistics();
    std::string format_performance_metrics();
    std::string format_order_summary(const Order& order);
    std::string format_fill_report(const FillReport& fill);
    
    // Input/output methods
    std::string read_input();
    void write_output(const std::string& output);
    void write_error(const std::string& error);
    void write_success(const std::string& message);
    void write_info(const std::string& message);
    void write_warning(const std::string& message);
    
    // Display methods
    void display_banner();
    void display_help();
    void display_order_book(const OrderBook& book);
    void display_trades(const std::vector<TradeExecution>& trades);
    void display_statistics();
    void display_performance();
    void display_order_status(const Order& order);
    
    // Validation methods
    bool validate_symbol(const std::string& symbol);
    bool validate_price(const std::string& price_str);
    bool validate_quantity(const std::string& quantity_str);
    bool validate_order_type(const std::string& type_str);
    bool validate_order_side(const std::string& side_str);
    
    // Utility methods
    std::string to_upper(const std::string& str);
    std::string to_lower(const std::string& str);
    std::string trim(const std::string& str);
    std::vector<std::string> split(const std::string& str, char delimiter);
    bool starts_with(const std::string& str, const std::string& prefix);
    bool ends_with(const std::string& str, const std::string& suffix);
    
    // Performance monitoring
    void update_latency_stats(uint64_t latency);
    void log_command_execution(const CLICommand& command, const CLIResponse& response, uint64_t latency);
    
    // Auto-completion
    std::vector<std::string> get_completions(const std::string& partial);
    std::vector<std::string> get_symbol_completions(const std::string& partial);
    std::vector<std::string> get_command_completions(const std::string& partial);
    
    // History management
    void load_history();
    void save_history();
    void add_to_history(const std::string& command);
    std::string get_history_item(size_t index);
    
    // Signal handling
    void setup_signal_handlers();
    static void signal_handler(int signal);
    
    // Thread safety
    mutable std::mutex stats_mutex_;
    mutable std::mutex config_mutex_;
    std::vector<std::string> command_history_;
    std::mutex history_mutex_;
};

/**
 * @brief CLI Command Parser
 * 
 * Parses raw input strings into structured CLICommand objects
 */
class CLICommandParser {
public:
    /**
     * @brief Parse a command string
     * @param input Raw input string
     * @return Parsed CLICommand
     */
    static CLICommand parse(const std::string& input);
    
    /**
     * @brief Validate command arguments
     * @param command Command to validate
     * @return True if valid
     */
    static bool validate(const CLICommand& command);
    
    /**
     * @brief Get command help text
     * @param command_type Command type
     * @return Help text
     */
    static std::string get_help_text(CLICommand::Type command_type);
    
    /**
     * @brief Get all available commands
     * @return Vector of command names
     */
    static std::vector<std::string> get_available_commands();

private:
    static CLICommand::Type parse_command_type(const std::string& command_str);
    static std::vector<std::string> parse_arguments(const std::string& args_str);
    static bool is_valid_argument_count(CLICommand::Type type, size_t count);
};

/**
 * @brief CLI Response Formatter
 * 
 * Formats CLIResponse objects into human-readable output
 */
class CLIResponseFormatter {
public:
    /**
     * @brief Format a response for display
     * @param response Response to format
     * @param format_type Output format type
     * @return Formatted string
     */
    static std::string format(const CLIResponse& response, const std::string& format_type = "text");
    
    /**
     * @brief Format as text
     * @param response Response to format
     * @return Text formatted string
     */
    static std::string format_text(const CLIResponse& response);
    
    /**
     * @brief Format as JSON
     * @param response Response to format
     * @return JSON formatted string
     */
    static std::string format_json(const CLIResponse& response);
    
    /**
     * @brief Format as table
     * @param response Response to format
     * @return Table formatted string
     */
    static std::string format_table(const CLIResponse& response);

private:
    static std::string escape_json_string(const std::string& str);
    static std::string create_table_row(const std::vector<std::string>& cells);
    static std::string create_table_header(const std::vector<std::string>& headers);
};

} // namespace orderbook
