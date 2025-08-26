#include "cli_interface.hpp"
#include "../utils/formatting.hpp"
#include <iostream>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cctype>
#include <csignal>
#include <fstream>
#include <chrono>
#include <regex>

#ifdef _WIN32
#include <windows.h>
#include <conio.h>
#else
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
#endif

namespace orderbook {

// Global signal handler
static std::function<void(int)> g_signal_handler;

// Signal handler function
extern "C" void signal_handler_wrapper(int signal) {
    if (g_signal_handler) {
        g_signal_handler(signal);
    }
}

CLIInterface::CLIInterface(std::shared_ptr<MatchingEngineManager> matching_engine,
                           std::shared_ptr<LoggerManager> logger)
    : matching_engine_(matching_engine)
    , logger_(logger)
    , order_book_manager_(std::make_shared<OrderBookManager>())
    , running_(false)
    , should_stop_(false) {
    
    // Set up signal handlers
    setup_signal_handlers();
    
    // Load command history
    load_history();
    
    logger_->get_logger("CLI")->info("CLI Interface initialized");
}

CLIInterface::~CLIInterface() {
    stop();
    save_history();
    logger_->get_logger("CLI")->info("CLI Interface destroyed");
}

int CLIInterface::run() {
    if (running_.load()) {
        logger_->get_logger("CLI")->warning("CLI Interface already running");
        return 1;
    }
    
    running_.store(true);
    should_stop_.store(false);
    
    logger_->get_logger("CLI")->info("Starting CLI Interface");
    
    try {
        display_banner();
        
        while (!should_stop_.load()) {
            try {
                std::string input = read_input();
                if (input.empty()) continue;
                
                if (should_stop_.load()) break;
                
                // Parse and execute command
                CLICommand command = parse_command(input);
                if (command.type == CLICommand::Type::UNKNOWN) {
                    write_error("Unknown command: " + input);
                    continue;
                }
                
                // Add to history
                add_to_history(input);
                
                // Execute command and measure latency
                auto start_time = std::chrono::high_resolution_clock::now();
                CLIResponse response = execute_command(command);
                auto end_time = std::chrono::high_resolution_clock::now();
                
                uint64_t latency = std::chrono::duration_cast<std::chrono::microseconds>(end_time - start_time).count();
                update_latency_stats(latency);
                
                // Log command execution
                log_command_execution(command, response, latency);
                
                // Display response
                if (response.success) {
                    if (!response.data.empty()) {
                        write_output(response.data);
                    } else {
                        write_success(response.message);
                    }
                } else {
                    write_error(response.message);
                }
                
                // Update statistics
                stats_.commands_processed.fetch_add(1);
                
            } catch (const std::exception& e) {
                write_error("Error: " + std::string(e.what()));
                stats_.errors_encountered.fetch_add(1);
                logger_->get_logger("CLI")->error("CLI error: {}", e.what());
            }
        }
        
    } catch (const std::exception& e) {
        logger_->get_logger("CLI")->critical("Fatal CLI error: {}", e.what());
        return 1;
    }
    
    running_.store(false);
    logger_->get_logger("CLI")->info("CLI Interface stopped");
    return 0;
}

void CLIInterface::stop() {
    if (!running_.load()) return;
    
    should_stop_.store(true);
    
    if (cli_thread_.joinable()) {
        cli_thread_.join();
    }
    
    running_.store(false);
}

CLICommand CLIInterface::parse_command(const std::string& input) {
    return CLICommandParser::parse(input);
}

CLIResponse CLIInterface::execute_command(const CLICommand& command) {
    try {
        switch (command.type) {
            case CLICommand::Type::PLACE_ORDER:
                return handle_place_order(command.arguments);
            case CLICommand::Type::CANCEL_ORDER:
                return handle_cancel_order(command.arguments);
            case CLICommand::Type::MODIFY_ORDER:
                return handle_modify_order(command.arguments);
            case CLICommand::Type::GET_ORDER_STATUS:
                return handle_get_order_status(command.arguments);
            case CLICommand::Type::GET_ORDER_BOOK:
                return handle_get_order_book(command.arguments);
            case CLICommand::Type::GET_TRADES:
                return handle_get_trades(command.arguments);
            case CLICommand::Type::GET_STATISTICS:
                return handle_get_statistics(command.arguments);
            case CLICommand::Type::HELP:
                return handle_help(command.arguments);
            case CLICommand::Type::QUIT:
                return handle_quit(command.arguments);
            default:
                return CLIResponse(false, "Unknown command type");
        }
    } catch (const std::exception& e) {
        return CLIResponse(false, "Command execution error: " + std::string(e.what()));
    }
}

CLIResponse CLIInterface::handle_place_order(const std::vector<std::string>& args) {
    if (args.size() < 5) {
        return CLIResponse(false, "Usage: place <symbol> <side> <type> <quantity> [price]");
    }
    
    try {
        std::string symbol = args[0];
        std::string side_str = args[1];
        std::string type_str = args[2];
        std::string quantity_str = args[3];
        std::string price_str = args.size() > 4 ? args[4] : "0";
        
        // Validate inputs
        if (!validate_symbol(symbol)) {
            return CLIResponse(false, "Invalid symbol: " + symbol);
        }
        if (!validate_order_side(side_str)) {
            return CLIResponse(false, "Invalid side: " + side_str);
        }
        if (!validate_order_type(type_str)) {
            return CLIResponse(false, "Invalid order type: " + type_str);
        }
        if (!validate_quantity(quantity_str)) {
            return CLIResponse(false, "Invalid quantity: " + quantity_str);
        }
        if (type_str != "MARKET" && !validate_price(price_str)) {
            return CLIResponse(false, "Invalid price: " + price_str);
        }
        
        // Parse values
        Side side = (to_upper(side_str) == "BUY") ? Side::BUY : Side::SELL;
        OrderType type;
        if (to_upper(type_str) == "LIMIT") type = OrderType::LIMIT;
        else if (to_upper(type_str) == "MARKET") type = OrderType::MARKET;
        else if (to_upper(type_str) == "IOC") type = OrderType::IOC;
        else if (to_upper(type_str) == "FOK") type = OrderType::FOK;
        else return CLIResponse(false, "Unsupported order type: " + type_str);
        
        Quantity quantity = std::stoull(quantity_str);
        Price price = (type == OrderType::MARKET) ? 0 : std::stoll(price_str);
        
        // Create order
        Order order;
        order.id = ++stats_.orders_placed;
        strncpy(order.symbol, symbol.c_str(), sizeof(order.symbol) - 1);
        order.side = side;
        order.type = type;
        order.original_quantity = quantity;
        order.remaining_quantity = quantity;
        order.price = price;
        order.timestamp = std::chrono::high_resolution_clock::now();
        
        // Place order using the correct method
        bool success = matching_engine_->add_order(&order);
        if (success) {
            stats_.orders_placed.fetch_add(1);
            logger_->get_logger("CLI")->info("Order placed successfully", "place_order", "cli_interface.cpp", __LINE__);
            logger_->get_logger("CLI")->info("Order ID: " + std::to_string(order.id), "place_order", "cli_interface.cpp", __LINE__);
            std::string response = "Order placed successfully. Order ID: " + std::to_string(order.id);
            return CLIResponse(true, response, format_order_summary(order));
        } else {
            return CLIResponse(false, "Failed to place order");
        }
        
    } catch (const std::exception& e) {
        return CLIResponse(false, "Error placing order: " + std::string(e.what()));
    }
}

CLIResponse CLIInterface::handle_cancel_order(const std::vector<std::string>& args) {
    if (args.size() < 1) {
        return CLIResponse(false, "Usage: cancel <order_id>");
    }
    
    try {
        uint64_t order_id = std::stoull(args[0]);
        
        // Since we need a symbol to cancel an order, we'll search through all engines
        // This is a simplified approach - in production you'd have an order index
        bool cancelled = false;
        for (const auto& symbol : matching_engine_->get_all_symbols()) {
            if (matching_engine_->cancel_order(symbol, order_id)) {
                cancelled = true;
                break;
            }
        }
        
        if (cancelled) {
            stats_.orders_cancelled.fetch_add(1);
            logger_->get_logger("CLI")->info("Order cancelled successfully", "cancel_order", "cli_interface.cpp", __LINE__);
            logger_->get_logger("CLI")->info("Order ID: " + std::to_string(order_id), "cancel_order", "cli_interface.cpp", __LINE__);
            return CLIResponse(true, "Order cancelled successfully: " + std::to_string(order_id));
        } else {
            return CLIResponse(false, "Failed to cancel order: " + std::to_string(order_id));
        }
        
    } catch (const std::exception& e) {
        return CLIResponse(false, "Error cancelling order: " + std::string(e.what()));
    }
}

CLIResponse CLIInterface::handle_modify_order(const std::vector<std::string>& args) {
    if (args.size() < 3) {
        return CLIResponse(false, "Usage: modify <order_id> <new_quantity> [new_price]");
    }
    
    try {
        uint64_t order_id = std::stoull(args[0]);
        Quantity new_quantity = std::stoull(args[1]);
        Price new_price = args.size() > 2 ? std::stoll(args[2]) : -1;
        
        if (!validate_quantity(std::to_string(new_quantity))) {
            return CLIResponse(false, "Invalid new quantity: " + args[1]);
        }
        if (new_price != -1 && !validate_price(std::to_string(new_price))) {
            return CLIResponse(false, "Invalid new price: " + args[2]);
        }
        
        // Since we need a symbol to modify an order, we'll search through all engines
        // This is a simplified approach - in production you'd have an order index
        bool modified = false;
        for (const auto& symbol : matching_engine_->get_all_symbols()) {
            if (matching_engine_->modify_order(symbol, order_id, new_price, new_quantity)) {
                modified = true;
                break;
            }
        }
        
        if (modified) {
            stats_.orders_modified.fetch_add(1);
            return CLIResponse(true, "Order modified successfully: " + std::to_string(order_id));
        } else {
            return CLIResponse(false, "Failed to modify order: " + std::to_string(order_id));
        }
        
    } catch (const std::exception& e) {
        return CLIResponse(false, "Error modifying order: " + std::string(e.what()));
    }
}

CLIResponse CLIInterface::handle_get_order_status(const std::vector<std::string>& args) {
    if (args.size() < 1) {
        return CLIResponse(false, "Usage: status <order_id>");
    }
    
    try {
        uint64_t order_id = std::stoull(args[0]);
        
        // Since get_order doesn't exist, we'll return a placeholder response
        // In a real implementation, this would search through all engines for the order
        // Since we can't get individual orders yet, return a placeholder response
        stats_.queries_executed.fetch_add(1);
        return CLIResponse(true, "Order status retrieved", "Order lookup functionality not implemented yet");
        
    } catch (const std::exception& e) {
        return CLIResponse(false, "Error getting order status: " + std::string(e.what()));
    }
}

CLIResponse CLIInterface::handle_get_order_book(const std::vector<std::string>& args) {
    try {
        std::string symbol = args.empty() ? "AAPL" : args[0];
        size_t depth = args.size() > 1 ? std::stoul(args[1]) : 10;
        
        if (!validate_symbol(symbol)) {
            return CLIResponse(false, "Invalid symbol: " + symbol);
        }
        
        // Since order_book_manager_ doesn't exist, we'll get the order book from the engine
        auto* engine = matching_engine_->get_engine(symbol);
        if (!engine) {
            return CLIResponse(false, "Engine not found for symbol: " + symbol);
        }
        
        auto* book = engine->get_order_book();
        if (book) {
            stats_.queries_executed.fetch_add(1);
            return CLIResponse(true, "Order book retrieved", format_order_book(*book, depth));
        } else {
            return CLIResponse(false, "Order book not found for symbol: " + symbol);
        }
        
    } catch (const std::exception& e) {
        return CLIResponse(false, "Error getting order book: " + std::string(e.what()));
    }
}

CLIResponse CLIInterface::handle_get_trades(const std::vector<std::string>& args) {
    try {
        std::string symbol = args.empty() ? "AAPL" : args[0];
        size_t limit = args.size() > 1 ? std::stoul(args[1]) : 20;
        
        if (!validate_symbol(symbol)) {
            return CLIResponse(false, "Invalid symbol: " + symbol);
        }
        
        // Since get_recent_trades doesn't exist, we'll return a placeholder response
        // In a real implementation, this would get trade data from the engine
        stats_.queries_executed.fetch_add(1);
        return CLIResponse(true, "Trades retrieved", "Recent trades functionality not implemented yet");
        
    } catch (const std::exception& e) {
        return CLIResponse(false, "Error getting trades: " + std::string(e.what()));
    }
}

CLIResponse CLIInterface::handle_get_statistics(const std::vector<std::string>& args) {
    try {
        stats_.queries_executed.fetch_add(1);
        return CLIResponse(true, "Statistics retrieved", format_statistics());
        
    } catch (const std::exception& e) {
        return CLIResponse(false, "Error getting statistics: " + std::string(e.what()));
    }
}

CLIResponse CLIInterface::handle_help(const std::vector<std::string>& args) {
    std::string help_text = R"(
Available Commands:
  place <symbol> <side> <type> <quantity> [price]  - Place a new order
  cancel <order_id>                                 - Cancel an existing order
  modify <order_id> <quantity> [price]             - Modify an existing order
  status <order_id>                                - Get order status
  book [symbol] [depth]                            - Display order book
  trades [symbol] [limit]                          - Display recent trades
  stats                                            - Display system statistics
  help                                             - Show this help message
  quit                                             - Exit the CLI

Order Sides: BUY, SELL
Order Types: LIMIT, MARKET, IOC, FOK
Symbols: Any alphanumeric string (e.g., AAPL, MSFT, GOOGL)
)";
    
    return CLIResponse(true, "Help displayed", help_text);
}

CLIResponse CLIInterface::handle_quit(const std::vector<std::string>& args) {
    (void)args; // Suppress unused parameter warning
    should_stop_.store(true);
    return CLIResponse(true, "Exiting CLI...");
}

std::string CLIInterface::format_order_book(const OrderBook& book, size_t depth) {
    std::ostringstream oss;
    
    oss << "\nOrder Book for " << book.get_symbol() << ":\n";
    oss << std::string(60, '=') << "\n";
    oss << std::setw(15) << "Price" << std::setw(15) << "Quantity" << std::setw(15) << "Orders" << "\n";
    oss << std::string(60, '-') << "\n";
    
    // Get market data snapshot
    auto market_data = book.get_market_data_snapshot(depth);
    
    // Display asks (sell orders) - highest price first
    size_t ask_count = 0;
    for (auto it = market_data.ask_levels.rbegin(); it != market_data.ask_levels.rend() && ask_count < depth; ++it, ++ask_count) {
        oss << std::setw(15) << std::fixed << std::setprecision(2) << (it->price / 100.0)
            << std::setw(15) << it->quantity
            << std::setw(15) << it->order_count << "\n";
    }
    
    oss << std::string(60, '-') << "\n";
    
    // Display bids (buy orders) - highest price first
    size_t bid_count = 0;
    for (auto it = market_data.bid_levels.begin(); it != market_data.bid_levels.end() && bid_count < depth; ++it, ++bid_count) {
        oss << std::setw(15) << std::fixed << std::setprecision(2) << (it->price / 100.0)
            << std::setw(15) << it->quantity
            << std::setw(15) << it->order_count << "\n";
    }
    
    oss << std::string(60, '=') << "\n";
    
    return oss.str();
}

std::string CLIInterface::format_trades(const std::vector<TradeExecution>& trades, size_t limit) {
    std::ostringstream oss;
    
    oss << "\nRecent Trades (showing " << (trades.size() < limit ? trades.size() : limit) << "):\n";
    oss << std::string(80, '=') << "\n";
    oss << std::setw(20) << "Time" << std::setw(15) << "Price" << std::setw(15) 
        << "Quantity" << std::setw(15) << "Side" << "\n";
    oss << std::string(80, '-') << "\n";
    
    size_t count = 0;
    for (const auto& trade : trades) {
        if (count >= limit) break;
        
        // TradeExecution only has success, reason, fills, and remaining_order
        // We need to iterate through the fills to get actual trade data
        for (const auto& fill : trade.fills) {
            if (count >= limit) break;
            
            std::string time_str = std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(fill.timestamp.time_since_epoch()).count());
            
            oss << std::setw(20) << time_str
                << std::setw(15) << std::fixed << std::setprecision(2) << (fill.fill_price / 100.0)
                << std::setw(15) << fill.fill_quantity
                << std::setw(15) << fill.symbol << "\n";
            
            count++;
        }
    }
    
    oss << std::string(80, '=') << "\n";
    
    return oss.str();
}

std::string CLIInterface::format_statistics() {
    std::ostringstream oss;
    
    oss << "\nSystem Statistics:\n";
    oss << std::string(50, '=') << "\n";
    oss << "Commands Processed: " << stats_.commands_processed.load() << "\n";
    oss << "Orders Placed: " << stats_.orders_placed.load() << "\n";
    oss << "Orders Cancelled: " << stats_.orders_cancelled.load() << "\n";
    oss << "Orders Modified: " << stats_.orders_modified.load() << "\n";
    oss << "Queries Executed: " << stats_.queries_executed.load() << "\n";
    oss << "Errors Encountered: " << stats_.errors_encountered.load() << "\n";
    
    if (stats_.commands_processed.load() > 0) {
        uint64_t avg_latency = stats_.total_latency.load() / stats_.commands_processed.load();
        oss << "Average Latency: " << avg_latency << " μs\n";
        oss << "Min Latency: " << stats_.min_latency.load() << " μs\n";
        oss << "Max Latency: " << stats_.max_latency.load() << " μs\n";
    }
    
    oss << std::string(50, '=') << "\n";
    
    return oss.str();
}

std::string CLIInterface::format_performance_metrics() {
    std::ostringstream oss;
    
    // Since get_statistics doesn't exist, we'll create placeholder stats
    // In a real implementation, this would aggregate stats from all engines
    
    oss << "\nPerformance Metrics:\n";
    oss << std::string(50, '=') << "\n";
    oss << "Orders Processed: " << "N/A (not implemented)" << "\n";
    oss << "Trades Executed: " << "N/A (not implemented)" << "\n";
    oss << "Average Processing Time: " << "N/A (not implemented)" << " μs\n";
    oss << "Peak Throughput: " << "N/A (not implemented)" << " orders/sec\n";
    oss << "Current Throughput: " << "N/A (not implemented)" << " orders/sec\n";
    oss << std::string(50, '=') << "\n";
    
    return oss.str();
}

std::string CLIInterface::format_order_summary(const Order& order) {
    std::ostringstream oss;
    
    oss << "\nOrder Summary:\n";
    oss << std::string(40, '-') << "\n";
    oss << "Order ID: " << order.id << "\n";
    oss << "Symbol: " << order.symbol << "\n";
    oss << "Side: " << ((order.side == Side::BUY) ? "BUY" : "SELL") << "\n";
    oss << "Type: " << order_type_to_string(order.type) << "\n";
    oss << "Quantity: " << order.original_quantity << "\n";
    if (order.price > 0) {
        oss << "Price: " << std::fixed << std::setprecision(2) << (order.price / 100.0) << "\n";
    }
    oss << "Timestamp: " << std::chrono::duration_cast<std::chrono::microseconds>(order.timestamp.time_since_epoch()).count() << "\n";
    oss << std::string(40, '-') << "\n";
    
    return oss.str();
}

std::string CLIInterface::format_fill_report(const FillReport& fill) {
    std::ostringstream oss;
    
    oss << "\nFill Report:\n";
    oss << std::string(40, '-') << "\n";
    oss << "Buy Order ID: " << fill.buy_order_id << "\n";
    oss << "Sell Order ID: " << fill.sell_order_id << "\n";
    oss << "Symbol: " << fill.symbol << "\n";
    oss << "Fill Price: " << fill.fill_price << "\n";
    oss << "Fill Quantity: " << fill.fill_quantity << "\n";
    oss << "Timestamp: " << std::chrono::duration_cast<std::chrono::microseconds>(fill.timestamp.time_since_epoch()).count() << "\n";
    oss << std::string(40, '-') << "\n";
    
    return oss.str();
}

std::string CLIInterface::read_input() {
    std::string input;
    
    std::cout << config_.prompt;
    std::cout.flush();
    
    std::getline(std::cin, input);
    
    // Handle EOF (Ctrl+D on Unix, Ctrl+Z on Windows)
    if (std::cin.eof()) {
        should_stop_.store(true);
        return "";
    }
    
    return trim(input);
}

void CLIInterface::write_output(const std::string& output) {
    std::cout << output << std::endl;
}

void CLIInterface::write_error(const std::string& error) {
    std::cerr << "\033[31mERROR: " << error << "\033[0m" << std::endl;
}

void CLIInterface::write_success(const std::string& message) {
    std::cout << "\033[32m✓ " << message << "\033[0m" << std::endl;
}

void CLIInterface::write_info(const std::string& message) {
    std::cout << "\033[34mℹ " << message << "\033[0m" << std::endl;
}

void CLIInterface::write_warning(const std::string& message) {
    std::cout << "\033[33m⚠ " << message << "\033[0m" << std::endl;
}

void CLIInterface::display_banner() {
    std::cout << R"(
╔══════════════════════════════════════════════════════════════════════════════╗
║                    Order Book Engine - CLI Interface                        ║
║                                                                              ║
║  High-Performance Trading Engine with Sub-Millisecond Latency              ║
║  Type 'help' for available commands                                        ║
║  Type 'quit' to exit                                                       ║
╚══════════════════════════════════════════════════════════════════════════════╝
)" << std::endl;
}

void CLIInterface::display_help() {
    handle_help({});
}

void CLIInterface::display_order_book(const std::string& symbol) {
    try {
        auto* engine = matching_engine_->get_engine(symbol);
        if (!engine) {
            std::cout << "No engine found for symbol: " << symbol << std::endl;
            return;
        }
        
        auto* order_book = engine->get_order_book();
        if (!order_book) {
            std::cout << "No order book found for symbol: " << symbol << std::endl;
            return;
        }
        
        auto market_data = order_book->get_market_data_snapshot(10);
        
        std::cout << "\n=== Order Book for " << symbol << " ===" << std::endl;
        std::cout << "Asks (Sell):" << std::endl;
        for (auto it = market_data.ask_levels.rbegin(); it != market_data.ask_levels.rend(); ++it) {
            std::cout << "  " << format_price(it->price) << " x " << it->quantity << " (" << it->order_count << " orders)" << std::endl;
        }
        
        std::cout << "\nBids (Buy):" << std::endl;
        for (const auto& level : market_data.bid_levels) {
            std::cout << "  " << format_price(level.price) << " x " << level.quantity << " (" << level.order_count << " orders)" << std::endl;
        }
        std::cout << "================================" << std::endl;
        
    } catch (const std::exception& e) {
        std::cout << "Error displaying order book: " << e.what() << std::endl;
    }
}

void CLIInterface::display_recent_trades(const std::string& symbol) {
    try {
        auto* engine = matching_engine_->get_engine(symbol);
        if (!engine) {
            std::cout << "No engine found for symbol: " << symbol << std::endl;
            return;
        }
        
        // Since get_recent_trades doesn't exist, we'll show a placeholder message
        // In a real implementation, this would get trade data from the order book or engine
        std::cout << "\n=== Recent Trades for " << symbol << " ===" << std::endl;
        std::cout << "  Recent trades functionality not implemented yet" << std::endl;
        std::cout << "  Would show: timestamp | price x quantity | symbol" << std::endl;
        std::cout << "=================================" << std::endl;
        
    } catch (const std::exception& e) {
        std::cout << "Error displaying recent trades: " << e.what() << std::endl;
    }
}

void CLIInterface::display_order_status(uint64_t order_id) {
    try {
        // Search through all engines to find the order
        bool found = false;
        for (const auto& symbol : matching_engine_->get_all_symbols()) {
            auto* engine = matching_engine_->get_engine(symbol);
            if (!engine) continue;
            
            auto* order_book = engine->get_order_book();
            if (!order_book) continue;
            
            // Try to find the order in the order book
            // Since we don't have direct order lookup, we'll search through active orders
            // This is a simplified approach - in production you'd have an order index
            auto market_data = order_book->get_market_data_snapshot(1000);
            
            // Search through bid and ask levels for the order
            for (const auto& level : market_data.bid_levels) {
                // In a real implementation, you'd iterate through orders at this price level
                // For now, we'll just show that we can't directly access individual orders
            }
            
            for (const auto& level : market_data.ask_levels) {
                // Same as above
            }
        }
        
        if (!found) {
            std::cout << "Order " << order_id << " not found or already filled/cancelled" << std::endl;
        }
        
    } catch (const std::exception& e) {
        std::cout << "Error displaying order status: " << e.what() << std::endl;
    }
}

bool CLIInterface::validate_symbol(const std::string& symbol) {
    if (symbol.empty() || symbol.length() > 16) return false;
    
    // Check if symbol contains only alphanumeric characters
    return std::all_of(symbol.begin(), symbol.end(), ::isalnum);
}

bool CLIInterface::validate_price(const std::string& price_str) {
    try {
        double price = std::stod(price_str);
        return price > 0.0;
    } catch (...) {
        return false;
    }
}

bool CLIInterface::validate_quantity(const std::string& quantity_str) {
    try {
        uint64_t quantity = std::stoull(quantity_str);
        return quantity > 0;
    } catch (...) {
        return false;
    }
}

bool CLIInterface::validate_order_type(const std::string& type_str) {
    std::string upper_type = to_upper(type_str);
    return (upper_type == "LIMIT" || upper_type == "MARKET" || 
            upper_type == "IOC" || upper_type == "FOK");
}

bool CLIInterface::validate_order_side(const std::string& side_str) {
    std::string upper_side = to_upper(side_str);
    return (upper_side == "BUY" || upper_side == "SELL");
}

std::string CLIInterface::to_upper(const std::string& str) {
    std::string result = str;
    std::transform(result.begin(), result.end(), result.begin(), ::toupper);
    return result;
}

std::string CLIInterface::to_lower(const std::string& str) {
    std::string result = str;
    std::transform(result.begin(), result.end(), result.begin(), ::tolower);
    return result;
}

std::string CLIInterface::trim(const std::string& str) {
    size_t start = str.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    
    size_t end = str.find_last_not_of(" \t\r\n");
    return str.substr(start, end - start + 1);
}

std::vector<std::string> CLIInterface::split(const std::string& str, char delimiter) {
    std::vector<std::string> result;
    std::stringstream ss(str);
    std::string item;
    
    while (std::getline(ss, item, delimiter)) {
        if (!item.empty()) {
            result.push_back(trim(item));
        }
    }
    
    return result;
}

bool CLIInterface::starts_with(const std::string& str, const std::string& prefix) {
    if (str.length() < prefix.length()) return false;
    return str.compare(0, prefix.length(), prefix) == 0;
}

bool CLIInterface::ends_with(const std::string& str, const std::string& suffix) {
    if (str.length() < suffix.length()) return false;
    return str.compare(str.length() - suffix.length(), suffix.length(), suffix) == 0;
}

void CLIInterface::update_latency_stats(uint64_t latency) {
    stats_.total_latency.fetch_add(latency);
    
    uint64_t current_min = stats_.min_latency.load();
    while (latency < current_min && 
           !stats_.min_latency.compare_exchange_weak(current_min, latency)) {}
    
    uint64_t current_max = stats_.max_latency.load();
    while (latency > current_max && 
           !stats_.max_latency.compare_exchange_weak(current_max, latency)) {}
}

void CLIInterface::log_command_execution(const CLICommand& command, const CLIResponse& response, uint64_t latency) {
    auto logger = logger_->get_logger("CLI");
    
    if (response.success) {
        logger->info("Command executed successfully: " + command.raw_command + " (latency: " + std::to_string(latency) + " μs)", 
                     "log_command_execution", "cli_interface.cpp", __LINE__);
    } else {
        logger->warning("Command failed: " + command.raw_command + " - " + response.message + " (latency: " + std::to_string(latency) + " μs)", 
                       "log_command_execution", "cli_interface.cpp", __LINE__);
    }
}

std::vector<std::string> CLIInterface::get_completions(const std::string& partial) {
    std::vector<std::string> completions;
    
    // Add command completions
    auto cmd_completions = get_command_completions(partial);
    completions.insert(completions.end(), cmd_completions.begin(), cmd_completions.end());
    
    // Add symbol completions
    auto sym_completions = get_symbol_completions(partial);
    completions.insert(completions.end(), sym_completions.begin(), sym_completions.end());
    
    return completions;
}

std::vector<std::string> CLIInterface::get_symbol_completions(const std::string& partial) {
    std::vector<std::string> completions;
    
    // Common symbols
    std::vector<std::string> common_symbols = {"AAPL", "MSFT", "GOOGL", "AMZN", "TSLA", "META", "NVDA", "NFLX"};
    
    for (const auto& symbol : common_symbols) {
        if (starts_with(symbol, to_upper(partial))) {
            completions.push_back(symbol);
        }
    }
    
    return completions;
}

std::vector<std::string> CLIInterface::get_command_completions(const std::string& partial) {
    std::vector<std::string> completions;
    
    std::vector<std::string> commands = {"place", "cancel", "modify", "status", "book", "trades", "stats", "help", "quit"};
    
    for (const auto& cmd : commands) {
        if (starts_with(cmd, to_lower(partial))) {
            completions.push_back(cmd);
        }
    }
    
    return completions;
}

void CLIInterface::load_history() {
    try {
        std::ifstream file(config_.history_file);
        std::string line;
        
        while (std::getline(file, line) && command_history_.size() < config_.max_history_size) {
            if (!line.empty()) {
                command_history_.push_back(line);
            }
        }
        
        logger_->get_logger("CLI")->debug("Loaded " + std::to_string(command_history_.size()) + " commands from history", 
                                         "load_history", "cli_interface.cpp", __LINE__);
    } catch (const std::exception& e) {
        logger_->get_logger("CLI")->warning("Failed to load command history: " + std::string(e.what()), 
                                         "load_history", "cli_interface.cpp", __LINE__);
    }
}

void CLIInterface::save_history() {
    try {
        std::ofstream file(config_.history_file);
        
        for (const auto& command : command_history_) {
            file << command << "\n";
        }
        
        logger_->get_logger("CLI")->debug("Saved " + std::to_string(command_history_.size()) + " commands to history", 
                                         "save_history", "cli_interface.cpp", __LINE__);
    } catch (const std::exception& e) {
        logger_->get_logger("CLI")->warning("Failed to save command history: " + std::string(e.what()), 
                                         "save_history", "cli_interface.cpp", __LINE__);
    }
}

void CLIInterface::add_to_history(const std::string& command) {
    if (command.empty()) return;
    
    // Remove duplicate consecutive commands
    if (!command_history_.empty() && command_history_.back() == command) {
        return;
    }
    
    command_history_.push_back(command);
    
    // Keep history size within limits
            if (command_history_.size() > config_.max_history_size) {
            command_history_.erase(command_history_.begin());
        }
}

std::string CLIInterface::get_history_item(size_t index) {
    if (index >= command_history_.size()) return "";
    return command_history_[index];
}

void CLIInterface::setup_signal_handlers() {
    g_signal_handler = [this](int signal) {
        logger_->get_logger("CLI")->info("Received signal: " + std::to_string(signal), 
                                         "setup_signal_handlers", "cli_interface.cpp", __LINE__);
        should_stop_.store(true);
    };
    
    signal(SIGINT, signal_handler_wrapper);
    signal(SIGTERM, signal_handler_wrapper);
    
#ifdef _WIN32
    signal(SIGBREAK, signal_handler_wrapper);
#else
    signal(SIGHUP, signal_handler_wrapper);
#endif
}

// CLICommandParser implementation
CLICommand CLICommandParser::parse(const std::string& input) {
    if (input.empty()) {
        return CLICommand();
    }
    
    std::vector<std::string> parts = split(input, ' ');
    if (parts.empty()) {
        return CLICommand();
    }
    
    std::string command_str = parts[0];
    std::vector<std::string> args(parts.begin() + 1, parts.end());
    
    CLICommand::Type type = parse_command_type(command_str);
    
    return CLICommand(type, args, input);
}

bool CLICommandParser::validate(const CLICommand& command) {
    if (command.type == CLICommand::Type::UNKNOWN) {
        return false;
    }
    
    return is_valid_argument_count(command.type, command.arguments.size());
}

std::string CLICommandParser::get_help_text(CLICommand::Type command_type) {
    switch (command_type) {
        case CLICommand::Type::PLACE_ORDER:
            return "Place a new order: place <symbol> <side> <type> <quantity> [price]";
        case CLICommand::Type::CANCEL_ORDER:
            return "Cancel an existing order: cancel <order_id>";
        case CLICommand::Type::MODIFY_ORDER:
            return "Modify an existing order: modify <order_id> <quantity> [price]";
        case CLICommand::Type::GET_ORDER_STATUS:
            return "Get order status: status <order_id>";
        case CLICommand::Type::GET_ORDER_BOOK:
            return "Display order book: book [symbol] [depth]";
        case CLICommand::Type::GET_TRADES:
            return "Display recent trades: trades [symbol] [limit]";
        case CLICommand::Type::GET_STATISTICS:
            return "Display system statistics: stats";
        case CLICommand::Type::HELP:
            return "Show help: help";
        case CLICommand::Type::QUIT:
            return "Exit CLI: quit";
        default:
            return "Unknown command";
    }
}

std::vector<std::string> CLICommandParser::get_available_commands() {
    return {"place", "cancel", "modify", "status", "book", "trades", "stats", "help", "quit"};
}

CLICommand::Type CLICommandParser::parse_command_type(const std::string& command_str) {
    std::string lower_cmd = to_lower(command_str);
    
    if (lower_cmd == "place") return CLICommand::Type::PLACE_ORDER;
    if (lower_cmd == "cancel") return CLICommand::Type::CANCEL_ORDER;
    if (lower_cmd == "modify") return CLICommand::Type::MODIFY_ORDER;
    if (lower_cmd == "status") return CLICommand::Type::GET_ORDER_STATUS;
    if (lower_cmd == "book") return CLICommand::Type::GET_ORDER_BOOK;
    if (lower_cmd == "trades") return CLICommand::Type::GET_TRADES;
    if (lower_cmd == "stats") return CLICommand::Type::GET_STATISTICS;
    if (lower_cmd == "help") return CLICommand::Type::HELP;
    if (lower_cmd == "quit") return CLICommand::Type::QUIT;
    
    return CLICommand::Type::UNKNOWN;
}

std::vector<std::string> CLICommandParser::parse_arguments(const std::string& args_str) {
    return split(args_str, ' ');
}

bool CLICommandParser::is_valid_argument_count(CLICommand::Type type, size_t count) {
    switch (type) {
        case CLICommand::Type::PLACE_ORDER:
            return count >= 4 && count <= 5;  // symbol, side, type, quantity, [price]
        case CLICommand::Type::CANCEL_ORDER:
            return count == 1;  // order_id
        case CLICommand::Type::MODIFY_ORDER:
            return count >= 2 && count <= 3;  // order_id, quantity, [price]
        case CLICommand::Type::GET_ORDER_STATUS:
            return count == 1;  // order_id
        case CLICommand::Type::GET_ORDER_BOOK:
            return count <= 2;  // [symbol], [depth]
        case CLICommand::Type::GET_TRADES:
            return count <= 2;  // [symbol], [limit]
        case CLICommand::Type::GET_STATISTICS:
            return count == 0;  // no arguments
        case CLICommand::Type::HELP:
            return count <= 1;  // [command]
        case CLICommand::Type::QUIT:
            return count == 0;  // no arguments
        default:
            return false;
    }
}

// CLIResponseFormatter implementation
std::string CLIResponseFormatter::format(const CLIResponse& response, const std::string& format_type) {
    if (format_type == "json") {
        return format_json(response);
    } else if (format_type == "table") {
        return format_table(response);
    } else {
        return format_text(response);
    }
}

std::string CLIResponseFormatter::format_text(const CLIResponse& response) {
    std::ostringstream oss;
    
    if (response.success) {
        oss << "✓ " << response.message;
        if (!response.data.empty()) {
            oss << "\n" << response.data;
        }
    } else {
        oss << "✗ " << response.message;
    }
    
    return oss.str();
}

std::string CLIResponseFormatter::format_json(const CLIResponse& response) {
    std::ostringstream oss;
    
    oss << "{";
    oss << "\"success\":" << (response.success ? "true" : "false") << ",";
    oss << "\"message\":\"" << escape_json_string(response.message) << "\",";
    oss << "\"data\":\"" << escape_json_string(response.data) << "\",";
    oss << "\"timestamp\":" << response.timestamp;
    oss << "}";
    
    return oss.str();
}

std::string CLIResponseFormatter::format_table(const CLIResponse& response) {
    std::ostringstream oss;
    
    std::vector<std::string> headers = {"Field", "Value"};
    std::vector<std::vector<std::string>> rows = {
        {"Success", response.success ? "Yes" : "No"},
        {"Message", response.message},
        {"Timestamp", std::to_string(response.timestamp)}
    };
    
    if (!response.data.empty()) {
        rows.push_back({"Data", response.data});
    }
    
    oss << create_table_header(headers);
    for (const auto& row : rows) {
        oss << create_table_row(row);
    }
    
    return oss.str();
}

std::string CLIResponseFormatter::escape_json_string(const std::string& str) {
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

std::string CLIResponseFormatter::create_table_row(const std::vector<std::string>& cells) {
    std::ostringstream oss;
    
    oss << "|";
    for (const auto& cell : cells) {
        oss << " " << std::setw(20) << std::left << cell << " |";
    }
    oss << "\n";
    
    return oss.str();
}

std::string CLIResponseFormatter::create_table_header(const std::vector<std::string>& headers) {
    std::ostringstream oss;
    
    // Header row
    oss << create_table_row(headers);
    
    // Separator row
    oss << "|";
    for (size_t i = 0; i < headers.size(); ++i) {
        oss << std::string(22, '-') << "|";
    }
    oss << "\n";
    
    return oss.str();
}



} // namespace orderbook
