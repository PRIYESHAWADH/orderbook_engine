#include <iostream>
#include <memory>
#include <thread>
#include <chrono>
#include <csignal>
#include <atomic>
#include <string>
#include <vector>
#include <unordered_map>



// Core includes
#include "core/order.hpp"
#include "core/price_level.hpp"
#include "core/order_book.hpp"
#include "core/matching_engine.hpp"

// Memory management includes
#include "memory/memory_pool.hpp"
#include "memory/object_pool.hpp"

// Utility includes
#include "utils/time_utils.hpp"
#include "utils/logger.hpp"
#include "utils/lock_free_queue.hpp"
#include "utils/atomic_counter.hpp"

// Interface includes
#include "interface/cli_interface.hpp"
#include "interface/web_dashboard.hpp"

namespace orderbook {

// Global state
std::atomic<bool> g_running{true};
std::atomic<bool> g_shutdown_requested{false};

// Global order ID counter
std::atomic<uint64_t> g_order_id_counter{1};

// Generate unique order ID
uint64_t generate_order_id() noexcept {
    return g_order_id_counter.fetch_add(1, std::memory_order_relaxed);
}

// Signal handler
void signal_handler(int signal) {
    LOG_INFO("Received signal: " + std::to_string(signal));
    g_shutdown_requested.store(true);
    g_running.store(false);
}



// Performance test function
void run_performance_test() {
    LOG_INFO("Starting performance test...");
    
    // Create order book and matching engine
    auto order_book = std::make_unique<OrderBook>("BTCUSD");
    auto matching_engine = std::make_unique<MatchingEngine>("BTCUSD", order_book.get());
    
    // Start matching engine
    matching_engine->start();
    
    // Performance test parameters
    const size_t num_orders = 100000;
    const size_t batch_size = 1000;
    
    LOG_INFO("Generating " + std::to_string(num_orders) + " orders...");
    
    // Generate test orders
    std::vector<Order*> test_orders;
    test_orders.reserve(num_orders);
    
    for (size_t i = 0; i < num_orders; ++i) {
        auto* order = allocate_object<Order>();
        if (order) {
            order->id = generate_order_id();
            std::strcpy(order->symbol, "BTCUSD");
            order->side = (i % 2 == 0) ? Side::BUY : Side::SELL;
            order->price = 50000 + (i % 1000); // Price range: 50000-50999
            order->original_quantity = 100 + (i % 900); // Quantity range: 100-999
            order->remaining_quantity = order->original_quantity;
            order->type = OrderType::LIMIT;
            order->status = OrderStatus::PENDING;
            order->timestamp = std::chrono::high_resolution_clock::now();
            order->is_active.store(true);
            order->ref_count.store(1);
            
            test_orders.push_back(order);
        }
    }
    
    LOG_INFO("Generated " + std::to_string(test_orders.size()) + " test orders");
    
    // Performance measurement
    HighResolutionTimer total_timer;
    total_timer.start();
    
    // Process orders in batches
    size_t processed_orders = 0;
    for (size_t batch_start = 0; batch_start < test_orders.size(); batch_start += batch_size) {
        size_t batch_end = std::min(batch_start + batch_size, test_orders.size());
        
        HighResolutionTimer batch_timer;
        batch_timer.start();
        
        for (size_t i = batch_start; i < batch_end; ++i) {
            auto* order = test_orders[i];
            auto execution = matching_engine->process_order(order);
            
            if (execution.success) {
                processed_orders++;
            }
        }
        
        batch_timer.stop();
        auto batch_duration = batch_timer.elapsed_microseconds();
        double orders_per_second = (batch_end - batch_start) * 1000000.0 / batch_duration.count();
        
        LOG_INFO("Batch " + std::to_string(batch_start / batch_size + 1) + 
                 " processed " + std::to_string(batch_end - batch_start) + 
                 " orders in " + std::to_string(batch_duration.count()) + "μs" +
                 " (" + std::to_string(orders_per_second) + " orders/sec)");
    }
    
    total_timer.stop();
    auto total_duration = total_timer.elapsed_milliseconds();
    double total_orders_per_second = processed_orders * 1000.0 / total_duration.count();
    
    LOG_INFO("Performance test completed:");
    LOG_INFO("  Total orders processed: " + std::to_string(processed_orders));
    LOG_INFO("  Total time: " + std::to_string(total_duration.count()) + "ms");
    LOG_INFO("  Average throughput: " + std::to_string(total_orders_per_second) + " orders/sec");
    
    // Get market data snapshot
    auto market_data = order_book->get_market_data_snapshot();
    LOG_INFO("Market data snapshot (top 5 levels):");
    
    LOG_INFO("  Bids:");
    for (const auto& level : market_data.bid_levels) {
        LOG_INFO("    Price: " + std::to_string(level.price) + 
                 ", Quantity: " + std::to_string(level.quantity));
    }
    
    LOG_INFO("  Asks:");
    for (const auto& level : market_data.ask_levels) {
        LOG_INFO("    Price: " + std::to_string(level.price) + 
                 ", Quantity: " + std::to_string(level.quantity));
    }
    
    // Stop matching engine
    matching_engine->stop();
    
    // Cleanup test orders
    for (auto* order : test_orders) {
        deallocate_object(order);
    }
}

// Interactive test mode
void run_interactive_test() {
    LOG_INFO("Starting interactive test mode...");
    LOG_INFO("Commands: add <side> <price> <quantity>, cancel <id>, modify <id> <price> <quantity>, snapshot, quit");
    
    auto order_book = std::make_unique<OrderBook>("BTCUSD");
    auto matching_engine = std::make_unique<MatchingEngine>("BTCUSD", order_book.get());
    
    matching_engine->start();
    
    std::string command;
    while (g_running.load() && !g_shutdown_requested.load()) {
        std::cout << "> ";
        std::getline(std::cin, command);
        
        if (command == "quit" || command == "exit") {
            break;
        }
        
        std::istringstream iss(command);
        std::string cmd;
        iss >> cmd;
        
        if (cmd == "add") {
            std::string side_str, price_str, qty_str;
            iss >> side_str >> price_str >> qty_str;
            
            if (side_str.empty() || price_str.empty() || qty_str.empty()) {
                std::cout << "Usage: add <side> <price> <quantity>\n";
                continue;
            }
            
            auto* order = allocate_object<Order>();
            if (order) {
                order->id = generate_order_id();
                std::strcpy(order->symbol, "BTCUSD");
                order->side = (side_str == "buy") ? Side::BUY : Side::SELL;
                order->price = std::stoll(price_str);
                order->original_quantity = std::stoull(qty_str);
                order->remaining_quantity = order->original_quantity;
                order->type = OrderType::LIMIT;
                order->status = OrderStatus::PENDING;
                order->timestamp = std::chrono::high_resolution_clock::now();
                order->is_active.store(true);
                order->ref_count.store(1);
                
                auto execution = matching_engine->process_order(order);
                std::cout << "Order " << order->id << " " << (execution.success ? "accepted" : "rejected") << "\n";
            }
        }
        else if (cmd == "cancel") {
            std::string id_str;
            iss >> id_str;
            
            if (id_str.empty()) {
                std::cout << "Usage: cancel <id>\n";
                continue;
            }
            
            OrderID order_id = std::stoull(id_str);
            bool cancelled = order_book->cancel_order(order_id);
            std::cout << "Order " << order_id << (cancelled ? " cancelled" : " not found") << "\n";
        }
        else if (cmd == "modify") {
            std::string id_str, price_str, qty_str;
            iss >> id_str >> price_str >> qty_str;
            
            if (id_str.empty() || price_str.empty() || qty_str.empty()) {
                std::cout << "Usage: modify <id> <price> <quantity>\n";
                continue;
            }
            
            OrderID order_id = std::stoull(id_str);
            Price new_price = std::stoll(price_str);
            Quantity new_qty = std::stoull(qty_str);
            
            bool modified = order_book->modify_order(order_id, new_price, new_qty);
            std::cout << "Order " << order_id << (modified ? " modified" : " not found") << "\n";
        }
        else if (cmd == "snapshot") {
            auto market_data = order_book->get_market_data_snapshot();
            std::cout << "Market Data Snapshot:\n";
            
            std::cout << "Bids:\n";
            for (const auto& level : market_data.bid_levels) {
                std::cout << "  " << level.price << " @ " << level.quantity << "\n";
            }
            
            std::cout << "Asks:\n";
            for (const auto& level : market_data.ask_levels) {
                std::cout << "  " << level.price << " @ " << level.quantity << "\n";
            }
        }
        else if (cmd == "help") {
            std::cout << "Available commands:\n";
            std::cout << "  add <side> <price> <quantity> - Add a new order\n";
            std::cout << "  cancel <id> - Cancel an order\n";
            std::cout << "  modify <id> <price> <quantity> - Modify an order\n";
            std::cout << "  snapshot - Show market data snapshot\n";
            std::cout << "  help - Show this help\n";
            std::cout << "  quit/exit - Exit interactive mode\n";
        }
        else if (!cmd.empty()) {
            std::cout << "Unknown command: " << cmd << "\n";
            std::cout << "Type 'help' for available commands\n";
        }
    }
    
    matching_engine->stop();
}

// Main application class
class OrderBookApplication {
public:
    OrderBookApplication() = default;
    ~OrderBookApplication() = default;
    
    bool initialize() noexcept {
        try {
            LOG_INFO("Initializing Order Book Engine...");
            
            // Initialize memory pools
            if (!initialize_memory_system()) {
                LOG_ERROR("Failed to initialize memory system");
                return false;
            }
            
            // Initialize global timer and profiler
            g_global_timer = HighResolutionTimer{};
            // Note: PerformanceProfiler copy assignment is deleted, so we can't assign
            // The global profiler is already default-constructed
            
            LOG_INFO("Order Book Engine initialized successfully");
            return true;
            
        } catch (const std::exception& e) {
            LOG_ERROR("Initialization failed: " + std::string(e.what()));
            return false;
        }
    }
    
    void shutdown() noexcept {
        try {
            LOG_INFO("Shutting down Order Book Engine...");
            
            // Shutdown memory system
            shutdown_memory_system();
            
            // Shutdown logger
            LoggerManager::get_instance().shutdown();
            
            LOG_INFO("Order Book Engine shutdown complete");
            
        } catch (const std::exception& e) {
            std::cerr << "Shutdown error: " << e.what() << std::endl;
        }
    }
    
    int run(int argc, char* argv[]) noexcept {
        try {
            // Parse command line arguments
            std::vector<std::string> args(argv + 1, argv + argc);
            
            // Set up signal handlers
            std::signal(SIGINT, signal_handler);
            std::signal(SIGTERM, signal_handler);
            
            LOG_INFO("Order Book Engine started");
            LOG_INFO("Command line arguments: " + std::to_string(args.size()));
            
            // Determine run mode
            if (args.empty() || args[0] == "interactive") {
                run_interactive_test();
            } else if (args[0] == "performance") {
                run_performance_test();
            } else if (args[0] == "help" || args[0] == "--help" || args[0] == "-h") {
                print_usage();
                return 0;
            } else {
                LOG_ERROR("Unknown command: " + args[0]);
                print_usage();
                return 1;
            }
            
            return 0;
            
        } catch (const std::exception& e) {
            LOG_ERROR("Runtime error: " + std::string(e.what()));
            return 1;
        }
    }
    
private:
    bool initialize_memory_system() noexcept {
        try {
            LOG_INFO("Creating MemoryPoolManager...");
            // Initialize memory pool manager
            g_memory_pool_manager = new MemoryPoolManager();
            if (!g_memory_pool_manager) {
                LOG_ERROR("Failed to create MemoryPoolManager");
                return false;
            }
            LOG_INFO("MemoryPoolManager created successfully");
            
            LOG_INFO("Creating ObjectPoolManager...");
            // Initialize object pool manager
            g_object_pool_manager = new ObjectPoolManager();
            if (!g_object_pool_manager) {
                LOG_ERROR("Failed to create ObjectPoolManager");
                return false;
            }
            LOG_INFO("ObjectPoolManager created successfully");
            
            LOG_INFO("Testing ObjectPoolManager access...");
            try {
                // Test if we can access the ObjectPoolManager
                LOG_INFO("ObjectPoolManager pointer: " + std::to_string(reinterpret_cast<uintptr_t>(g_object_pool_manager)));
                LOG_INFO("ObjectPoolManager test successful");
            } catch (const std::exception& e) {
                LOG_ERROR("ObjectPoolManager access test failed: " + std::string(e.what()));
                return false;
            } catch (...) {
                LOG_ERROR("Unknown error in ObjectPoolManager access test");
                return false;
            }
            
            LOG_INFO("Testing Order object creation...");
            try {
                Order test_order;
                LOG_INFO("Order object created successfully");
            } catch (const std::exception& e) {
                LOG_ERROR("Failed to create Order object: " + std::string(e.what()));
                return false;
            } catch (...) {
                LOG_ERROR("Unknown error creating Order object");
                return false;
            }
            
            LOG_INFO("Testing direct ObjectPool<Order> creation...");
            try {
                ObjectPoolConfig order_pool_config;
                order_pool_config.initial_capacity = 0;
                order_pool_config.max_capacity = 100000;
                order_pool_config.growth_factor = 2;
                
                ObjectPool<Order> test_pool(order_pool_config);
                LOG_INFO("ObjectPool<Order> created successfully");
            } catch (const std::exception& e) {
                LOG_ERROR("Failed to create ObjectPool<Order>: " + std::string(e.what()));
                return false;
            } catch (...) {
                LOG_ERROR("Unknown error creating ObjectPool<Order>");
                return false;
            }
            
            LOG_INFO("Creating Order object pool through manager...");
            // Pre-allocate pools for common types
            ObjectPoolConfig order_pool_config;
            order_pool_config.initial_capacity = 0;  // Start with no initial capacity
            order_pool_config.max_capacity = 100000;
            order_pool_config.growth_factor = 2;
            
            LOG_INFO("About to call get_or_create_pool<Order>...");
            auto* order_pool = g_object_pool_manager->get_or_create_pool<Order>(order_pool_config);
            LOG_INFO("get_or_create_pool<Order> returned: " + std::string(order_pool ? "SUCCESS" : "FAILED"));
            
            if (!order_pool) {
                LOG_ERROR("Failed to create Order object pool");
                return false;
            }
            LOG_INFO("Order object pool created successfully");
            
            return true;
            
        } catch (const std::exception& e) {
            LOG_ERROR("Exception in initialize_memory_system: " + std::string(e.what()));
            return false;
        } catch (...) {
            LOG_ERROR("Unknown exception in initialize_memory_system");
            return false;
        }
    }
    
    void shutdown_memory_system() noexcept {
        try {
            if (g_object_pool_manager) {
                delete g_object_pool_manager;
                g_object_pool_manager = nullptr;
            }
            
            if (g_memory_pool_manager) {
                delete g_memory_pool_manager;
                g_memory_pool_manager = nullptr;
            }
        } catch (...) {
            // Ignore errors during shutdown
        }
    }
    
    void print_usage() const noexcept {
        std::cout << "Order Book Engine - High Performance Trading Engine\n";
        std::cout << "Usage: orderbook_engine [command] [options]\n\n";
        std::cout << "Commands:\n";
        std::cout << "  interactive  - Run in interactive mode (default)\n";
        std::cout << "  performance  - Run performance test\n";

        std::cout << "  help         - Show this help message\n\n";
        std::cout << "Examples:\n";
        std::cout << "  orderbook_engine                    # Interactive mode\n";
        std::cout << "  orderbook_engine interactive        # Interactive mode\n";
        std::cout << "  orderbook_engine performance        # Performance test\n";

        std::cout << "  orderbook_engine help               # Show help\n";
    }
};

} // namespace orderbook

// Global instances
orderbook::HighResolutionTimer orderbook::g_global_timer;
orderbook::PerformanceProfiler orderbook::g_global_profiler;
orderbook::MemoryPoolManager* orderbook::g_memory_pool_manager = nullptr;
orderbook::ObjectPoolManager* orderbook::g_object_pool_manager = nullptr;

int main(int argc, char* argv[]) {
    try {
        // Initialize logger
        auto console_handler = std::make_unique<orderbook::ConsoleHandler>(true);
        console_handler->set_formatter(std::make_unique<orderbook::SimpleTextFormatter>());
        
        orderbook::add_log_handler(std::move(console_handler));
        orderbook::set_log_level(orderbook::LogLevel::INFO);
        
        // Create and run application
        orderbook::OrderBookApplication app;
        
        if (!app.initialize()) {
            std::cerr << "Failed to initialize application" << std::endl;
            return 1;
        }
        
        int result = app.run(argc, argv);
        app.shutdown();
        
        return result;
        
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    } catch (...) {
        std::cerr << "Unknown fatal error" << std::endl;
        return 1;
    }
}
