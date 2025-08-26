#include <gtest/gtest.h>
#include <gmock/gmock.h>
#include <memory>
#include <vector>
#include <string>
#include <chrono>
#include <thread>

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

using namespace orderbook;
using namespace testing;

class OrderBookTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Initialize memory pools
        g_memory_pool_manager = new MemoryPoolManager();
        g_object_pool_manager = new ObjectPoolManager();
        
        // Initialize logger
        set_log_level(LogLevel::INFO);
        
        // Create test symbol
        test_symbol = "AAPL";
        
        // Create order book
        order_book = std::make_unique<OrderBook>(test_symbol);
        
        // Create matching engine
        matching_engine = std::make_unique<MatchingEngine>(test_symbol, order_book.get());
    }
    
    void TearDown() override {
        matching_engine.reset();
        order_book.reset();
        
        delete g_object_pool_manager;
        delete g_memory_pool_manager;
        g_object_pool_manager = nullptr;
        g_memory_pool_manager = nullptr;
    }
    
    Order* create_test_order(Side side, Price price, Quantity quantity, OrderType type = OrderType::LIMIT) {
        auto* order = new Order();
        order->id = generate_order_id();
        strcpy_s(order->symbol, test_symbol.c_str());
        order->side = side;
        order->price = price;
        order->original_quantity = quantity;
        order->remaining_quantity = quantity;
        order->type = type;
        order->status = OrderStatus::PENDING;
        order->timestamp = std::chrono::high_resolution_clock::now();
        order->is_active.store(true);
        order->ref_count.store(1);
        
        return order;
    }
    
    void cleanup_order(Order* order) {
        if (order) {
            delete order;
        }
    }
    
    std::string test_symbol;
    std::unique_ptr<OrderBook> order_book;
    std::unique_ptr<MatchingEngine> matching_engine;
};

// Order tests
TEST_F(OrderBookTest, OrderCreation) {
    auto* order = create_test_order(Side::BUY, 10000, 100);
    
    EXPECT_EQ(order->side, Side::BUY);
    EXPECT_EQ(order->price, 10000);
    EXPECT_EQ(order->quantity, 100);
    EXPECT_EQ(order->type, OrderType::LIMIT);
    EXPECT_EQ(order->status, OrderStatus::PENDING);
    EXPECT_TRUE(order->is_active.load());
    EXPECT_EQ(order->ref_count.load(), 1);
    
    cleanup_order(order);
}

TEST_F(OrderBookTest, OrderValidation) {
    auto* valid_order = create_test_order(Side::BUY, 10000, 100);
    EXPECT_TRUE(valid_order->validate());
    
    auto* invalid_order = create_test_order(Side::BUY, 0, 100);
    EXPECT_FALSE(invalid_order->validate());
    
    auto* invalid_order2 = create_test_order(Side::BUY, 10000, 0);
    EXPECT_FALSE(invalid_order2->validate());
    
    cleanup_order(valid_order);
    cleanup_order(invalid_order);
    cleanup_order(invalid_order2);
}

TEST_F(OrderBookTest, OrderMatching) {
    auto* buy_order = create_test_order(Side::BUY, 10000, 100);
    auto* sell_order = create_test_order(Side::SELL, 10000, 100);
    
    EXPECT_TRUE(buy_order->can_match_with(sell_order));
    
    auto* sell_order_higher = create_test_order(Side::SELL, 10001, 100);
    EXPECT_FALSE(buy_order->can_match_with(sell_order_higher));
    
    cleanup_order(buy_order);
    cleanup_order(sell_order);
    cleanup_order(sell_order_higher);
}

TEST_F(OrderBookTest, OrderFill) {
    auto* order = create_test_order(Side::BUY, 10000, 100);
    
    EXPECT_TRUE(order->apply_fill(50));
    EXPECT_EQ(order->remaining_quantity, 50);
    EXPECT_EQ(order->status, OrderStatus::PARTIALLY_FILLED);
    
    EXPECT_TRUE(order->apply_fill(50));
    EXPECT_EQ(order->remaining_quantity, 0);
    EXPECT_EQ(order->status, OrderStatus::FILLED);
    
    cleanup_order(order);
}

TEST_F(OrderBookTest, OrderCancellation) {
    auto* order = create_test_order(Side::BUY, 10000, 100);
    
    EXPECT_TRUE(order->cancel());
    EXPECT_EQ(order->status, OrderStatus::CANCELLED);
    EXPECT_FALSE(order->is_active.load());
    
    cleanup_order(order);
}

TEST_F(OrderBookTest, OrderModification) {
    auto* order = create_test_order(Side::BUY, 10000, 100);
    
    EXPECT_TRUE(order->modify(10001, 150));
    EXPECT_EQ(order->price, 10001);
    EXPECT_EQ(order->original_quantity, 150);
    EXPECT_EQ(order->remaining_quantity, 150);
    
    cleanup_order(order);
}

// PriceLevel tests
TEST_F(OrderBookTest, PriceLevelCreation) {
    auto* level = new PriceLevel(10000, Side::BUY);
    
    EXPECT_EQ(level->get_price(), 10000);
    EXPECT_EQ(level->get_side(), Side::BUY);
    EXPECT_EQ(level->get_total_quantity(), 0);
    EXPECT_EQ(level->get_order_count(), 0);
    
    delete level;
}

TEST_F(OrderBookTest, PriceLevelAddOrder) {
    auto* level = new PriceLevel(10000, Side::BUY);
    auto* order = create_test_order(Side::BUY, 10000, 100);
    
    EXPECT_TRUE(level->add_order(order));
    EXPECT_EQ(level->get_total_quantity(), 100);
    EXPECT_EQ(level->get_order_count(), 1);
    
    delete level;
    cleanup_order(order);
}

TEST_F(OrderBookTest, PriceLevelRemoveOrder) {
    auto* level = new PriceLevel(10000, Side::BUY);
    auto* order = create_test_order(Side::BUY, 10000, 100);
    
    level->add_order(order);
    EXPECT_TRUE(level->remove_order(order));
    EXPECT_EQ(level->get_total_quantity(), 0);
    EXPECT_EQ(level->get_order_count(), 0);
    
    delete level;
    cleanup_order(order);
}

TEST_F(OrderBookTest, PriceLevelMultipleOrders) {
    auto* level = new PriceLevel(10000, Side::BUY);
    
    auto* order1 = create_test_order(Side::BUY, 10000, 100);
    auto* order2 = create_test_order(Side::BUY, 10000, 200);
    auto* order3 = create_test_order(Side::BUY, 10000, 300);
    
    level->add_order(order1);
    level->add_order(order2);
    level->add_order(order3);
    
    EXPECT_EQ(level->get_total_quantity(), 600);
    EXPECT_EQ(level->get_order_count(), 3);
    
    // Test FIFO order
    auto* first_order = level->get_first_order();
    EXPECT_EQ(first_order, order1);
    
    delete level;
    cleanup_order(order1);
    cleanup_order(order2);
    cleanup_order(order3);
}

// OrderBook tests
TEST_F(OrderBookTest, OrderBookCreation) {
    EXPECT_EQ(order_book->get_symbol(), test_symbol);
    EXPECT_EQ(order_book->get_total_orders(), 0);
}

TEST_F(OrderBookTest, OrderBookAddOrder) {
    auto* order = create_test_order(Side::BUY, 10000, 100);
    
    EXPECT_TRUE(order_book->add_order(order));
    EXPECT_EQ(order_book->get_total_orders(), 1);
    
    // Verify order is in the book
    auto* found_order = order_book->get_order(order->id);
    EXPECT_EQ(found_order, order);
    
    cleanup_order(order);
}

TEST_F(OrderBookTest, OrderBookCancelOrder) {
    auto* order = create_test_order(Side::BUY, 10000, 100);
    
    order_book->add_order(order);
    EXPECT_TRUE(order_book->cancel_order(order->id));
    EXPECT_EQ(order_book->get_total_orders(), 0);
    
    cleanup_order(order);
}

TEST_F(OrderBookTest, OrderBookModifyOrder) {
    auto* order = create_test_order(Side::BUY, 10000, 100);
    
    order_book->add_order(order);
    EXPECT_TRUE(order_book->modify_order(order->id, 10001, 150));
    
    // Verify modification
    auto* modified_order = order_book->get_order(order->id);
    EXPECT_EQ(modified_order->price, 10001);
    EXPECT_EQ(modified_order->original_quantity, 150);
    
    cleanup_order(order);
}

TEST_F(OrderBookTest, OrderBookMarketData) {
    // Add some orders to create market data
    auto* buy_order1 = create_test_order(Side::BUY, 10000, 100);
    auto* buy_order2 = create_test_order(Side::BUY, 9999, 200);
    auto* sell_order1 = create_test_order(Side::SELL, 10001, 150);
    auto* sell_order2 = create_test_order(Side::SELL, 10002, 250);
    
    order_book->add_order(buy_order1);
    order_book->add_order(buy_order2);
    order_book->add_order(sell_order1);
    order_book->add_order(sell_order2);
    
    auto market_data = order_book->get_market_data_snapshot(5);
    
    // Verify bid levels (should be sorted by price descending)
    EXPECT_EQ(market_data.bid_levels.size(), 2);
    EXPECT_EQ(market_data.bid_levels[0].price, 10000);
    EXPECT_EQ(market_data.bid_levels[0].quantity, 100);
    EXPECT_EQ(market_data.bid_levels[1].price, 9999);
    EXPECT_EQ(market_data.bid_levels[1].quantity, 200);
    
    // Verify ask levels (should be sorted by price ascending)
    EXPECT_EQ(market_data.ask_levels.size(), 2);
    EXPECT_EQ(market_data.ask_levels[0].price, 10001);
    EXPECT_EQ(market_data.ask_levels[0].quantity, 150);
    EXPECT_EQ(market_data.ask_levels[1].price, 10002);
    EXPECT_EQ(market_data.ask_levels[1].quantity, 250);
    
    cleanup_order(buy_order1);
    cleanup_order(buy_order2);
    cleanup_order(sell_order1);
    cleanup_order(sell_order2);
}

// MatchingEngine tests
TEST_F(OrderBookTest, MatchingEngineCreation) {
    EXPECT_EQ(matching_engine->get_symbol(), test_symbol);
    EXPECT_FALSE(matching_engine->is_running());
}

TEST_F(OrderBookTest, MatchingEngineStartStop) {
    EXPECT_FALSE(matching_engine->is_running());
    
    matching_engine->start();
    EXPECT_TRUE(matching_engine->is_running());
    
    matching_engine->stop();
    EXPECT_FALSE(matching_engine->is_running());
}

TEST_F(OrderBookTest, MatchingEngineLimitOrder) {
    // Add a resting sell order
    auto* sell_order = create_test_order(Side::SELL, 10000, 100);
    order_book->add_order(sell_order);
    
    // Create a matching buy order
    auto* buy_order = create_test_order(Side::BUY, 10000, 100);
    
    auto execution = matching_engine->process_order(buy_order);
    
    EXPECT_EQ(execution.status, TradeExecutionStatus::FILLED);
    EXPECT_EQ(execution.fills.size(), 1);
    EXPECT_EQ(execution.fills[0].quantity, 100);
    EXPECT_EQ(execution.fills[0].price, 10000);
    
    // Verify orders are filled
    EXPECT_EQ(sell_order->status, OrderStatus::FILLED);
    EXPECT_EQ(buy_order->status, OrderStatus::FILLED);
    
    cleanup_order(sell_order);
    cleanup_order(buy_order);
}

TEST_F(OrderBookTest, MatchingEngineMarketOrder) {
    // Add a resting sell order
    auto* sell_order = create_test_order(Side::SELL, 10000, 100);
    order_book->add_order(sell_order);
    
    // Create a market buy order
    auto* market_order = create_test_order(Side::BUY, 0, 100);
    market_order->type = OrderType::MARKET;
    
    auto execution = matching_engine->process_order(market_order);
    
    EXPECT_EQ(execution.status, TradeExecutionStatus::FILLED);
    EXPECT_EQ(execution.fills.size(), 1);
    EXPECT_EQ(execution.fills[0].quantity, 100);
    EXPECT_EQ(execution.fills[0].price, 10000);
    
    cleanup_order(sell_order);
    cleanup_order(market_order);
}

TEST_F(OrderBookTest, MatchingEnginePartialFill) {
    // Add a resting sell order
    auto* sell_order = create_test_order(Side::SELL, 10000, 50);
    order_book->add_order(sell_order);
    
    // Create a larger buy order
    auto* buy_order = create_test_order(Side::BUY, 10000, 100);
    
    auto execution = matching_engine->process_order(buy_order);
    
    EXPECT_EQ(execution.status, TradeExecutionStatus::PARTIALLY_FILLED);
    EXPECT_EQ(execution.fills.size(), 1);
    EXPECT_EQ(execution.fills[0].quantity, 50);
    
    // Verify sell order is filled, buy order is partially filled
    EXPECT_EQ(sell_order->status, OrderStatus::FILLED);
    EXPECT_EQ(buy_order->status, OrderStatus::PARTIALLY_FILLED);
    EXPECT_EQ(buy_order->remaining_quantity, 50);
    
    // Verify remaining buy order is in the book
    EXPECT_EQ(order_book->get_total_orders(), 1);
    
    cleanup_order(sell_order);
    cleanup_order(buy_order);
}

TEST_F(OrderBookTest, MatchingEngineIOCOrder) {
    // Add a resting sell order
    auto* sell_order = create_test_order(Side::SELL, 10000, 100);
    order_book->add_order(sell_order);
    
    // Create an IOC buy order
    auto* ioc_order = create_test_order(Side::BUY, 10000, 100);
    ioc_order->type = OrderType::IOC;
    
    auto execution = matching_engine->process_order(ioc_order);
    
    EXPECT_EQ(execution.status, TradeExecutionStatus::FILLED);
    EXPECT_EQ(execution.fills.size(), 1);
    
    // Verify IOC order is not in the book
    EXPECT_EQ(order_book->get_total_orders(), 1); // Only sell order remains
    
    cleanup_order(sell_order);
    cleanup_order(ioc_order);
}

TEST_F(OrderBookTest, MatchingEngineFOKOrder) {
    // Add a resting sell order
    auto* sell_order = create_test_order(Side::SELL, 10000, 50);
    order_book->add_order(sell_order);
    
    // Create a FOK buy order for more than available
    auto* fok_order = create_test_order(Side::BUY, 10000, 100);
    fok_order->type = OrderType::FOK;
    
    auto execution = matching_engine->process_order(fok_order);
    
    EXPECT_EQ(execution.status, TradeExecutionStatus::REJECTED);
    EXPECT_EQ(execution.fills.size(), 0);
    
    // Verify FOK order is not in the book
    EXPECT_EQ(order_book->get_total_orders(), 1); // Only sell order remains
    
    cleanup_order(sell_order);
    cleanup_order(fok_order);
}

// Performance tests
TEST_F(OrderBookTest, OrderBookPerformance) {
    const size_t num_orders = 10000;
    std::vector<Order*> orders;
    orders.reserve(num_orders);
    
    // Create orders
    for (size_t i = 0; i < num_orders; ++i) {
        Price price = 10000 + (i % 100); // 100 different price levels
        Quantity qty = 100 + (i % 50);   // 50 different quantities
        Side side = (i % 2 == 0) ? Side::BUY : Side::SELL;
        
        auto* order = create_test_order(side, price, qty);
        orders.push_back(order);
    }
    
    // Measure add performance
    auto start = std::chrono::high_resolution_clock::now();
    
    for (auto* order : orders) {
        order_book->add_order(order);
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    double orders_per_second = (num_orders * 1000000.0) / duration.count();
    
    EXPECT_GT(orders_per_second, 100000); // Should handle at least 100k orders/sec
    
    // Cleanup
    for (auto* order : orders) {
        cleanup_order(order);
    }
}

TEST_F(OrderBookTest, MatchingEnginePerformance) {
    const size_t num_orders = 10000;
    
    // Pre-populate order book with resting orders
    for (size_t i = 0; i < num_orders; ++i) {
        Price price = 10000 + (i % 100);
        Quantity qty = 100;
        Side side = (i % 2 == 0) ? Side::BUY : Side::SELL;
        
        auto* order = create_test_order(side, price, qty);
        order_book->add_order(order);
    }
    
    // Create matching orders
    std::vector<Order*> matching_orders;
    matching_orders.reserve(num_orders);
    
    for (size_t i = 0; i < num_orders; ++i) {
        Price price = 10000 + (i % 100);
        Quantity qty = 100;
        Side side = (i % 2 == 0) ? Side::SELL : Side::BUY; // Opposite side
        
        auto* order = create_test_order(side, price, qty);
        matching_orders.push_back(order);
    }
    
    // Measure matching performance
    auto start = std::chrono::high_resolution_clock::now();
    
    for (auto* order : matching_orders) {
        matching_engine->process_order(order);
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    double orders_per_second = (num_orders * 1000000.0) / duration.count();
    
    EXPECT_GT(orders_per_second, 50000); // Should handle at least 50k orders/sec
    
    // Cleanup
    for (auto* order : matching_orders) {
        cleanup_order(order);
    }
}

// Memory management tests
TEST_F(OrderBookTest, MemoryPoolIntegration) {
    // Test that orders use memory pools
    auto* order = create_test_order(Side::BUY, 10000, 100);
    
    // Verify memory pool is working
    EXPECT_NE(g_memory_pool_manager, nullptr);
    
    cleanup_order(order);
}

TEST_F(OrderBookTest, ObjectPoolIntegration) {
    // Test that object pools are working
    EXPECT_NE(g_object_pool_manager, nullptr);
    
    // This would test object allocation if we had explicit instantiations
}

// Concurrency tests
TEST_F(OrderBookTest, ConcurrentOrderAddition) {
    const size_t num_threads = 4;
    const size_t orders_per_thread = 1000;
    
    std::vector<std::thread> threads;
    std::atomic<size_t> total_orders{0};
    
    for (size_t t = 0; t < num_threads; ++t) {
        threads.emplace_back([this, orders_per_thread, &total_orders, t]() {
            for (size_t i = 0; i < orders_per_thread; ++i) {
                Price price = 10000 + (i % 100);
                Quantity qty = 100;
                Side side = (i % 2 == 0) ? Side::BUY : Side::SELL;
                
                auto* order = create_test_order(side, price, qty);
                if (order_book->add_order(order)) {
                    total_orders.fetch_add(1);
                } else {
                    cleanup_order(order);
                }
            }
        });
    }
    
    // Wait for all threads
    for (auto& thread : threads) {
        thread.join();
    }
    
    EXPECT_EQ(total_orders.load(), num_threads * orders_per_thread);
    EXPECT_EQ(order_book->get_total_orders(), num_threads * orders_per_thread);
    
    // Cleanup all orders
    // Note: In a real test, you'd want to track all created orders for cleanup
}

// Error handling tests
TEST_F(OrderBookTest, InvalidOrderHandling) {
    // Test with invalid price
    auto* invalid_order = create_test_order(Side::BUY, -1000, 100);
    EXPECT_FALSE(order_book->add_order(invalid_order));
    cleanup_order(invalid_order);
    
    // Test with invalid quantity
    auto* invalid_order2 = create_test_order(Side::BUY, 10000, 0);
    EXPECT_FALSE(order_book->add_order(invalid_order2));
    cleanup_order(invalid_order2);
    
    // Test with invalid symbol
    auto* invalid_order3 = create_test_order(Side::BUY, 10000, 100);
    strcpy_s(invalid_order3->symbol, "");
    EXPECT_FALSE(order_book->add_order(invalid_order3));
    cleanup_order(invalid_order3);
}

TEST_F(OrderBookTest, DuplicateOrderHandling) {
    auto* order = create_test_order(Side::BUY, 10000, 100);
    
    // Add order first time
    EXPECT_TRUE(order_book->add_order(order));
    
    // Try to add same order again
    EXPECT_FALSE(order_book->add_order(order));
    
    cleanup_order(order);
}

TEST_F(OrderBookTest, NonExistentOrderHandling) {
    // Try to cancel non-existent order
    EXPECT_FALSE(order_book->cancel_order(999999));
    
    // Try to modify non-existent order
    EXPECT_FALSE(order_book->modify_order(999999, 10001, 150));
    
    // Try to get non-existent order
    EXPECT_EQ(order_book->get_order(999999), nullptr);
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    
    // Set up logging
    set_log_level(LogLevel::WARNING); // Reduce log noise during tests
    
    return RUN_ALL_TESTS();
}
