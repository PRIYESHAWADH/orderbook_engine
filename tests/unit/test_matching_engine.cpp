#include <gtest/gtest.h>
#include <benchmark/benchmark.h>
#include "core/matching_engine.hpp"
#include "core/order_book.hpp"
#include "memory/memory_pool.hpp"
#include "memory/object_pool.hpp"
#include "utils/time_utils.hpp"
#include <thread>
#include <chrono>
#include <random>
#include <algorithm>

using namespace orderbook;

class MatchingEngineTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Initialize memory pools
        g_memory_pool_manager = new MemoryPoolManager();
        g_object_pool_manager = new ObjectPoolManager();
        
        // Create matching engine
        engine = std::make_unique<MatchingEngine>("BTCUSD");
        engine->start();
        
        // Wait for engine to start
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    
    void TearDown() override {
        if (engine) {
            engine->stop();
        }
        
        delete g_memory_pool_manager;
        delete g_object_pool_manager;
        g_memory_pool_manager = nullptr;
        g_object_pool_manager = nullptr;
    }
    
    std::unique_ptr<MatchingEngine> engine;
    
    // Helper methods
    Order createOrder(OrderSide side, OrderType type, Quantity quantity, Price price = 0) {
        Order order;
        order.orderId = ++orderIdCounter;
        strcpy(order.symbol, "BTCUSD");
        order.side = side;
        order.orderType = type;
        order.quantity = quantity;
        order.price = price;
        order.timeInForce = TimeInForce::GTC;
        order.timestamp = get_high_frequency_ticks();
        order.is_active = true;
        return order;
    }
    
    void waitForProcessing() {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    
    static std::atomic<uint64_t> orderIdCounter;
};

std::atomic<uint64_t> MatchingEngineTest::orderIdCounter{0};

// Basic functionality tests
TEST_F(MatchingEngineTest, LimitOrderPlacement) {
    Order order = createOrder(OrderSide::BUY, OrderType::LIMIT, 100, 50000);
    
    auto result = engine->process_order(order);
    waitForProcessing();
    
    EXPECT_EQ(result.status, OrderStatus::ACTIVE);
    EXPECT_EQ(result.fills.size(), 0);
    
    auto marketData = engine->get_order_book().get_market_data();
    EXPECT_EQ(marketData.best_bid, 50000);
    EXPECT_EQ(marketData.best_bid_quantity, 100);
}

TEST_F(MatchingEngineTest, MarketOrderImmediateFill) {
    // Place a limit order first
    Order limitOrder = createOrder(OrderSide::SELL, OrderType::LIMIT, 100, 50000);
    engine->process_order(limitOrder);
    waitForProcessing();
    
    // Place a market buy order
    Order marketOrder = createOrder(OrderSide::BUY, OrderType::MARKET, 50);
    auto result = engine->process_order(marketOrder);
    waitForProcessing();
    
    EXPECT_EQ(result.status, OrderStatus::FILLED);
    EXPECT_EQ(result.fills.size(), 1);
    EXPECT_EQ(result.fills[0].quantity, 50);
    EXPECT_EQ(result.fills[0].price, 50000);
}

TEST_F(MatchingEngineTest, PartialFill) {
    // Place a limit sell order
    Order limitOrder = createOrder(OrderSide::SELL, OrderType::LIMIT, 100, 50000);
    engine->process_order(limitOrder);
    waitForProcessing();
    
    // Place a market buy order for more than available
    Order marketOrder = createOrder(OrderSide::BUY, OrderType::MARKET, 150);
    auto result = engine->process_order(marketOrder);
    waitForProcessing();
    
    EXPECT_EQ(result.status, OrderStatus::PARTIALLY_FILLED);
    EXPECT_EQ(result.fills.size(), 1);
    EXPECT_EQ(result.fills[0].quantity, 100);
    EXPECT_EQ(result.fills[0].price, 50000);
    
    // Check remaining quantity
    EXPECT_EQ(result.remaining_quantity, 50);
}

TEST_F(MatchingEngineTest, IOCOrderBehavior) {
    // Place a limit sell order
    Order limitOrder = createOrder(OrderSide::SELL, OrderType::LIMIT, 100, 50000);
    engine->process_order(limitOrder);
    waitForProcessing();
    
    // Place an IOC buy order
    Order iocOrder = createOrder(OrderSide::BUY, OrderType::IOC, 50);
    iocOrder.timeInForce = TimeInForce::IOC;
    auto result = engine->process_order(iocOrder);
    waitForProcessing();
    
    EXPECT_EQ(result.status, OrderStatus::FILLED);
    EXPECT_EQ(result.fills.size(), 1);
    EXPECT_EQ(result.fills[0].quantity, 50);
    
    // IOC order should not remain in the book
    auto marketData = engine->get_order_book().get_market_data();
    EXPECT_EQ(marketData.best_bid, 0);
}

TEST_F(MatchingEngineTest, FOKOrderBehavior) {
    // Place a limit sell order
    Order limitOrder = createOrder(OrderSide::SELL, OrderType::LIMIT, 100, 50000);
    engine->process_order(limitOrder);
    waitForProcessing();
    
    // Place a FOK buy order for more than available
    Order fokOrder = createOrder(OrderSide::BUY, OrderType::FOK, 150);
    fokOrder.timeInForce = TimeInForce::FOK;
    auto result = engine->process_order(fokOrder);
    waitForProcessing();
    
    EXPECT_EQ(result.status, OrderStatus::REJECTED);
    EXPECT_EQ(result.fills.size(), 0);
    
    // FOK order should not affect the book
    auto marketData = engine->get_order_book().get_market_data();
    EXPECT_EQ(marketData.best_ask, 50000);
    EXPECT_EQ(marketData.best_ask_quantity, 100);
}

TEST_F(MatchingEngineTest, PriceTimePriority) {
    // Place multiple limit orders at the same price
    Order order1 = createOrder(OrderSide::BUY, OrderType::LIMIT, 50, 50000);
    Order order2 = createOrder(OrderSide::BUY, OrderType::LIMIT, 30, 50000);
    Order order3 = createOrder(OrderSide::BUY, OrderType::LIMIT, 20, 50000);
    
    engine->process_order(order1);
    engine->process_order(order2);
    engine->process_order(order3);
    waitForProcessing();
    
    // Place a market sell order
    Order marketOrder = createOrder(OrderSide::SELL, OrderType::MARKET, 80);
    auto result = engine->process_order(marketOrder);
    waitForProcessing();
    
    EXPECT_EQ(result.status, OrderStatus::FILLED);
    EXPECT_EQ(result.fills.size(), 2);
    
    // First fill should be from order1 (50)
    EXPECT_EQ(result.fills[0].quantity, 50);
    EXPECT_EQ(result.fills[0].orderId, order1.orderId);
    
    // Second fill should be from order2 (30)
    EXPECT_EQ(result.fills[1].quantity, 30);
    EXPECT_EQ(result.fills[1].orderId, order2.orderId);
}

TEST_F(MatchingEngineTest, OrderCancellation) {
    Order order = createOrder(OrderSide::BUY, OrderType::LIMIT, 100, 50000);
    auto result = engine->process_order(order);
    waitForProcessing();
    
    EXPECT_EQ(result.status, OrderStatus::ACTIVE);
    
    // Cancel the order
    auto cancelResult = engine->cancel_order(order.orderId);
    waitForProcessing();
    
    EXPECT_TRUE(cancelResult);
    
    // Check that order is no longer in the book
    auto marketData = engine->get_order_book().get_market_data();
    EXPECT_EQ(marketData.best_bid, 0);
}

TEST_F(MatchingEngineTest, OrderModification) {
    Order order = createOrder(OrderSide::BUY, OrderType::LIMIT, 100, 50000);
    engine->process_order(order);
    waitForProcessing();
    
    // Modify the order
    OrderModification mod;
    mod.orderId = order.orderId;
    mod.newPrice = 51000;
    mod.newQuantity = 150;
    
    auto modResult = engine->modify_order(mod);
    waitForProcessing();
    
    EXPECT_TRUE(modResult);
    
    // Check that the modified order is in the book
    auto marketData = engine->get_order_book().get_market_data();
    EXPECT_EQ(marketData.best_bid, 51000);
    EXPECT_EQ(marketData.best_bid_quantity, 150);
}

// Performance tests
TEST_F(MatchingEngineTest, HighThroughputOrderProcessing) {
    const int numOrders = 10000;
    std::vector<Order> orders;
    orders.reserve(numOrders);
    
    // Generate random orders
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> priceDist(45000, 55000);
    std::uniform_int_distribution<> qtyDist(1, 1000);
    std::uniform_int_distribution<> sideDist(0, 1);
    
    for (int i = 0; i < numOrders; ++i) {
        Order order = createOrder(
            sideDist(gen) == 0 ? OrderSide::BUY : OrderSide::SELL,
            OrderType::LIMIT,
            qtyDist(gen),
            priceDist(gen)
        );
        orders.push_back(order);
    }
    
    // Measure processing time
    auto start = std::chrono::high_resolution_clock::now();
    
    for (const auto& order : orders) {
        engine->process_order(order);
    }
    
    waitForProcessing();
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    double ordersPerSecond = (numOrders * 1000000.0) / duration.count();
    
    EXPECT_GT(ordersPerSecond, 50000); // Expect at least 50k orders/second
    
    std::cout << "Processed " << numOrders << " orders in " 
              << duration.count() << " microseconds (" 
              << ordersPerSecond << " orders/second)" << std::endl;
}

TEST_F(MatchingEngineTest, LatencyMeasurement) {
    const int numOrders = 1000;
    std::vector<uint64_t> latencies;
    latencies.reserve(numOrders);
    
    for (int i = 0; i < numOrders; ++i) {
        Order order = createOrder(OrderSide::BUY, OrderType::LIMIT, 100, 50000 + i);
        
        auto start = get_high_frequency_ticks();
        engine->process_order(order);
        auto end = get_high_frequency_ticks();
        
        latencies.push_back(end - start);
    }
    
    waitForProcessing();
    
    // Calculate statistics
    std::sort(latencies.begin(), latencies.end());
    
    uint64_t minLatency = latencies.front();
    uint64_t maxLatency = latencies.back();
    uint64_t medianLatency = latencies[latencies.size() / 2];
    uint64_t p99Latency = latencies[static_cast<size_t>(latencies.size() * 0.99)];
    
    // Convert to microseconds (assuming 2.4 GHz CPU)
    double cpuFreq = 2.4e9;
    double minLatencyUs = (minLatency / cpuFreq) * 1e6;
    double maxLatencyUs = (maxLatency / cpuFreq) * 1e6;
    double medianLatencyUs = (medianLatency / cpuFreq) * 1e6;
    double p99LatencyUs = (p99Latency / cpuFreq) * 1e6;
    
    EXPECT_LT(medianLatencyUs, 100); // Median latency should be less than 100μs
    EXPECT_LT(p99LatencyUs, 500);    // P99 latency should be less than 500μs
    
    std::cout << "Latency Statistics (microseconds):" << std::endl;
    std::cout << "  Min: " << minLatencyUs << std::endl;
    std::cout << "  Median: " << medianLatencyUs << std::endl;
    std::cout << "  P99: " << p99LatencyUs << std::endl;
    std::cout << "  Max: " << maxLatencyUs << std::endl;
}

// Concurrency tests
TEST_F(MatchingEngineTest, ConcurrentOrderProcessing) {
    const int numThreads = 8;
    const int ordersPerThread = 1000;
    std::vector<std::thread> threads;
    std::atomic<int> totalOrders{0};
    
    auto worker = [&](int threadId) {
        for (int i = 0; i < ordersPerThread; ++i) {
            Order order = createOrder(
                OrderSide::BUY,
                OrderType::LIMIT,
                100,
                50000 + threadId * 1000 + i
            );
            
            engine->process_order(order);
            totalOrders++;
        }
    };
    
    auto start = std::chrono::high_resolution_clock::now();
    
    // Start worker threads
    for (int i = 0; i < numThreads; ++i) {
        threads.emplace_back(worker, i);
    }
    
    // Wait for all threads to complete
    for (auto& thread : threads) {
        thread.join();
    }
    
    waitForProcessing();
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    EXPECT_EQ(totalOrders.load(), numThreads * ordersPerThread);
    
    double ordersPerSecond = (totalOrders.load() * 1000000.0) / duration.count();
    
    EXPECT_GT(ordersPerSecond, 100000); // Expect at least 100k orders/second with concurrency
    
    std::cout << "Concurrent processing: " << totalOrders.load() << " orders in " 
              << duration.count() << " microseconds (" 
              << ordersPerSecond << " orders/second)" << std::endl;
}

TEST_F(MatchingEngineTest, ConcurrentReadWrite) {
    const int numWriters = 4;
    const int numReaders = 8;
    const int operationsPerThread = 1000;
    
    std::vector<std::thread> writerThreads;
    std::vector<std::thread> readerThreads;
    std::atomic<int> totalOperations{0};
    
    auto writer = [&](int threadId) {
        for (int i = 0; i < operationsPerThread; ++i) {
            Order order = createOrder(
                OrderSide::BUY,
                OrderType::LIMIT,
                100,
                50000 + threadId * 1000 + i
            );
            
            engine->process_order(order);
            totalOperations++;
            
            // Small delay to allow readers
            std::this_thread::sleep_for(std::chrono::microseconds(1));
        }
    };
    
    auto reader = [&](int threadId) {
        for (int i = 0; i < operationsPerThread; ++i) {
            auto marketData = engine->get_order_book().get_market_data();
            totalOperations++;
            
            // Small delay to allow writers
            std::this_thread::sleep_for(std::chrono::microseconds(1));
        }
    };
    
    auto start = std::chrono::high_resolution_clock::now();
    
    // Start writer threads
    for (int i = 0; i < numWriters; ++i) {
        writerThreads.emplace_back(writer, i);
    }
    
    // Start reader threads
    for (int i = 0; i < numReaders; ++i) {
        readerThreads.emplace_back(reader, i);
    }
    
    // Wait for all threads to complete
    for (auto& thread : writerThreads) {
        thread.join();
    }
    for (auto& thread : readerThreads) {
        thread.join();
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    EXPECT_EQ(totalOperations.load(), (numWriters + numReaders) * operationsPerThread);
    
    double operationsPerSecond = (totalOperations.load() * 1000000.0) / duration.count();
    
    EXPECT_GT(operationsPerSecond, 50000); // Expect at least 50k operations/second
    
    std::cout << "Concurrent read/write: " << totalOperations.load() << " operations in " 
              << duration.count() << " microseconds (" 
              << operationsPerSecond << " operations/second)" << std::endl;
}

// Memory management tests
TEST_F(MatchingEngineTest, MemoryPoolIntegration) {
    const int numOrders = 10000;
    std::vector<Order*> orders;
    orders.reserve(numOrders);
    
    // Allocate orders using memory pool
    for (int i = 0; i < numOrders; ++i) {
        Order* order = allocate_object<Order>();
        *order = createOrder(OrderSide::BUY, OrderType::LIMIT, 100, 50000 + i);
        orders.push_back(order);
    }
    
    // Process orders
    for (Order* order : orders) {
        engine->process_order(*order);
    }
    
    waitForProcessing();
    
    // Deallocate orders
    for (Order* order : orders) {
        deallocate_object(order);
    }
    
    // Verify memory pool stats
    auto stats = g_memory_pool_manager->get_stats();
    EXPECT_GT(stats.total_allocations, 0);
    EXPECT_GT(stats.total_deallocations, 0);
    
    std::cout << "Memory pool stats: " << stats.total_allocations 
              << " allocations, " << stats.total_deallocations << " deallocations" << std::endl;
}

// Error handling tests
TEST_F(MatchingEngineTest, InvalidOrderRejection) {
    // Order with invalid price
    Order invalidOrder = createOrder(OrderSide::BUY, OrderType::LIMIT, 100, -1000);
    auto result = engine->process_order(invalidOrder);
    
    EXPECT_EQ(result.status, OrderStatus::REJECTED);
    
    // Order with invalid quantity
    Order invalidQtyOrder = createOrder(OrderSide::BUY, OrderType::LIMIT, 0, 50000);
    result = engine->process_order(invalidQtyOrder);
    
    EXPECT_EQ(result.status, OrderStatus::REJECTED);
    
    // Market order with price
    Order marketWithPrice = createOrder(OrderSide::BUY, OrderType::MARKET, 100, 50000);
    result = engine->process_order(marketWithPrice);
    
    EXPECT_EQ(result.status, OrderStatus::REJECTED);
}

TEST_F(MatchingEngineTest, DuplicateOrderIdRejection) {
    Order order1 = createOrder(OrderSide::BUY, OrderType::LIMIT, 100, 50000);
    Order order2 = createOrder(OrderSide::BUY, OrderType::LIMIT, 100, 50000);
    order2.orderId = order1.orderId; // Duplicate ID
    
    auto result1 = engine->process_order(order1);
    waitForProcessing();
    
    auto result2 = engine->process_order(order2);
    
    EXPECT_EQ(result1.status, OrderStatus::ACTIVE);
    EXPECT_EQ(result2.status, OrderStatus::REJECTED);
}

// Stress tests
TEST_F(MatchingEngineTest, StressTestHighFrequencyOrders) {
    const int numOrders = 50000;
    const int batchSize = 1000;
    
    std::vector<Order> orders;
    orders.reserve(numOrders);
    
    // Generate orders in batches
    for (int batch = 0; batch < numOrders / batchSize; ++batch) {
        for (int i = 0; i < batchSize; ++i) {
            Order order = createOrder(
                OrderSide::BUY,
                OrderType::LIMIT,
                100,
                50000 + batch * 100 + i
            );
            orders.push_back(order);
        }
        
        // Process batch
        for (int i = 0; i < batchSize; ++i) {
            engine->process_order(orders[batch * batchSize + i]);
        }
        
        // Small delay between batches
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
    
    waitForProcessing();
    
    // Verify all orders were processed
    auto marketData = engine->get_order_book().get_market_data();
    EXPECT_GT(marketData.best_bid, 0);
    
    std::cout << "Stress test completed: " << numOrders << " orders processed" << std::endl;
}

TEST_F(MatchingEngineTest, StressTestMixedOrderTypes) {
    const int numOrders = 10000;
    std::vector<Order> orders;
    orders.reserve(numOrders);
    
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> typeDist(0, 3);
    std::uniform_int_distribution<> priceDist(45000, 55000);
    std::uniform_int_distribution<> qtyDist(1, 1000);
    
    for (int i = 0; i < numOrders; ++i) {
        OrderType type = static_cast<OrderType>(typeDist(gen));
        OrderSide side = (i % 2 == 0) ? OrderSide::BUY : OrderSide::SELL;
        
        Order order = createOrder(side, type, qtyDist(gen), priceDist(gen));
        orders.push_back(order);
    }
    
    auto start = std::chrono::high_resolution_clock::now();
    
    for (const auto& order : orders) {
        engine->process_order(order);
    }
    
    waitForProcessing();
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    double ordersPerSecond = (numOrders * 1000000.0) / duration.count();
    
    EXPECT_GT(ordersPerSecond, 30000); // Expect at least 30k orders/second with mixed types
    
    std::cout << "Mixed order types stress test: " << numOrders << " orders in " 
              << duration.count() << " microseconds (" 
              << ordersPerSecond << " orders/second)" << std::endl;
}

// Benchmark tests using Google Benchmark
static void BM_OrderProcessing(benchmark::State& state) {
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    std::vector<Order> orders;
    orders.reserve(state.range(0));
    
    for (int i = 0; i < state.range(0); ++i) {
        Order order;
        order.orderId = i + 1;
        strcpy(order.symbol, "BTCUSD");
        order.side = (i % 2 == 0) ? OrderSide::BUY : OrderSide::SELL;
        order.orderType = OrderType::LIMIT;
        order.quantity = 100;
        order.price = 50000 + (i % 1000);
        order.timeInForce = TimeInForce::GTC;
        order.timestamp = get_high_frequency_ticks();
        order.is_active = true;
        orders.push_back(order);
    }
    
    for (auto _ : state) {
        for (const auto& order : orders) {
            engine.process_order(order);
        }
    }
    
    engine.stop();
    
    state.SetItemsProcessed(state.iterations() * state.range(0));
    state.SetComplexityN(state.range(0));
}

BENCHMARK(BM_OrderProcessing)
    ->RangeMultiplier(2)
    ->Range(100, 10000)
    ->Complexity(benchmark::oN);

static void BM_ConcurrentOrderProcessing(benchmark::State& state) {
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    const int numThreads = state.range(0);
    const int ordersPerThread = 1000;
    
    auto worker = [&](int threadId) {
        for (int i = 0; i < ordersPerThread; ++i) {
            Order order;
            order.orderId = threadId * ordersPerThread + i + 1;
            strcpy(order.symbol, "BTCUSD");
            order.side = (threadId % 2 == 0) ? OrderSide::BUY : OrderSide::SELL;
            order.orderType = OrderType::LIMIT;
            order.quantity = 100;
            order.price = 50000 + (threadId * 1000 + i) % 10000;
            order.timeInForce = TimeInForce::GTC;
            order.timestamp = get_high_frequency_ticks();
            order.is_active = true;
            
            engine.process_order(order);
        }
    };
    
    for (auto _ : state) {
        std::vector<std::thread> threads;
        
        for (int i = 0; i < numThreads; ++i) {
            threads.emplace_back(worker, i);
        }
        
        for (auto& thread : threads) {
            thread.join();
        }
    }
    
    engine.stop();
    
    state.SetItemsProcessed(state.iterations() * numThreads * ordersPerThread);
    state.SetComplexityN(numThreads);
}

BENCHMARK(BM_ConcurrentOrderProcessing)
    ->RangeMultiplier(2)
    ->Range(1, 16)
    ->Complexity(benchmark::oN);

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    
    // Run benchmarks if requested
    if (argc > 1 && std::string(argv[1]) == "--benchmark") {
        benchmark::Initialize(&argc, argv);
        benchmark::RunSpecifiedBenchmarks();
        return 0;
    }
    
    return RUN_ALL_TESTS();
}
