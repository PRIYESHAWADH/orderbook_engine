#include <benchmark/benchmark.h>
#include <gtest/gtest.h>
#include "core/matching_engine.hpp"
#include "core/order_book.hpp"
#include "memory/memory_pool.hpp"
#include "memory/object_pool.hpp"
#include "utils/time_utils.hpp"
#include "utils/lock_free_queue.hpp"
#include <thread>
#include <chrono>
#include <random>
#include <vector>
#include <atomic>
#include <iostream>
#include <fstream>
#include <iomanip>

using namespace orderbook;

// Global managers for benchmarks
MemoryPoolManager* g_benchmark_memory_manager = nullptr;
ObjectPoolManager* g_benchmark_object_manager = nullptr;

// Benchmark fixtures
class LatencyBenchmarkFixture {
protected:
    void SetUp() {
        g_benchmark_memory_manager = new MemoryPoolManager();
        g_benchmark_object_manager = new ObjectPoolManager();
    }
    
    void TearDown() {
        delete g_benchmark_memory_manager;
        delete g_benchmark_object_manager;
        g_benchmark_memory_manager = nullptr;
        g_benchmark_object_manager = nullptr;
    }
    
    // Helper methods
    Order createBenchmarkOrder(uint64_t orderId, OrderSide side, OrderType type, 
                              Quantity quantity, Price price) {
        Order order;
        order.orderId = orderId;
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
    
    std::vector<Order> generateOrderSequence(size_t count, double fillRate = 0.3) {
        std::vector<Order> orders;
        orders.reserve(count);
        
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<> fillDist(0.0, 1.0);
        std::uniform_int_distribution<> priceDist(45000, 55000);
        std::uniform_int_distribution<> qtyDist(1, 1000);
        
        // Create a mix of orders that will result in some fills
        for (size_t i = 0; i < count; ++i) {
            OrderSide side = (i % 2 == 0) ? OrderSide::BUY : OrderSide::SELL;
            OrderType type = OrderType::LIMIT;
            Quantity quantity = qtyDist(gen);
            Price price = priceDist(gen);
            
            // Adjust price to create fills
            if (fillDist(gen) < fillRate) {
                if (side == OrderSide::BUY) {
                    price = 50000 + (i % 100); // Higher prices for buys
                } else {
                    price = 50000 - (i % 100); // Lower prices for sells
                }
            }
            
            orders.push_back(createBenchmarkOrder(i + 1, side, type, quantity, price));
        }
        
        return orders;
    }
    
    void warmupEngine(MatchingEngine& engine, size_t numOrders = 1000) {
        auto orders = generateOrderSequence(numOrders, 0.1);
        for (const auto& order : orders) {
            engine.process_order(order);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
};

// Basic latency benchmarks
static void BM_OrderCreationLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    for (auto _ : state) {
        Order order;
        order.orderId = 1;
        strcpy(order.symbol, "BTCUSD");
        order.side = OrderSide::BUY;
        order.orderType = OrderType::LIMIT;
        order.quantity = 100;
        order.price = 50000;
        order.timeInForce = TimeInForce::GTC;
        order.timestamp = get_high_frequency_ticks();
        order.is_active = true;
        
        benchmark::DoNotOptimize(order);
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_OrderCreationLatency);

static void BM_OrderValidationLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    Order order = fixture.createBenchmarkOrder(1, OrderSide::BUY, OrderType::LIMIT, 100, 50000);
    
    for (auto _ : state) {
        bool isValid = order.validate();
        benchmark::DoNotOptimize(isValid);
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_OrderValidationLatency);

static void BM_OrderBookAddOrderLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    OrderBook orderBook("BTCUSD");
    std::vector<Order> orders = fixture.generateOrderSequence(state.range(0));
    
    for (auto _ : state) {
        for (const auto& order : orders) {
            orderBook.add_order(order);
        }
        // Clear for next iteration
        orderBook.clear();
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * state.range(0));
    state.SetComplexityN(state.range(0));
}

BENCHMARK(BM_OrderBookAddOrderLatency)
    ->RangeMultiplier(2)
    ->Range(1, 10000)
    ->Complexity(benchmark::oN);

static void BM_OrderBookCancelOrderLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    OrderBook orderBook("BTCUSD");
    std::vector<Order> orders = fixture.generateOrderSequence(state.range(0));
    
    // Add orders first
    for (const auto& order : orders) {
        orderBook.add_order(order);
    }
    
    for (auto _ : state) {
        for (const auto& order : orders) {
            orderBook.cancel_order(order.orderId);
        }
        // Re-add for next iteration
        for (const auto& order : orders) {
            orderBook.add_order(order);
        }
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * state.range(0));
    state.SetComplexityN(state.range(0));
}

BENCHMARK(BM_OrderBookCancelOrderLatency)
    ->RangeMultiplier(2)
    ->Range(1, 10000)
    ->Complexity(benchmark::oN);

static void BM_OrderBookModifyOrderLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    OrderBook orderBook("BTCUSD");
    std::vector<Order> orders = fixture.generateOrderSequence(state.range(0));
    
    // Add orders first
    for (const auto& order : orders) {
        orderBook.add_order(order);
    }
    
    for (auto _ : state) {
        for (const auto& order : orders) {
            OrderModification mod;
            mod.orderId = order.orderId;
            mod.newPrice = order.price + 100;
            mod.newQuantity = order.quantity + 50;
            
            orderBook.modify_order(mod);
        }
        // Reset for next iteration
        orderBook.clear();
        for (const auto& order : orders) {
            orderBook.add_order(order);
        }
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * state.range(0));
    state.SetComplexityN(state.range(0));
}

BENCHMARK(BM_OrderBookModifyOrderLatency)
    ->RangeMultiplier(2)
    ->Range(1, 10000)
    ->Complexity(benchmark::oN);

// Matching engine latency benchmarks
static void BM_MatchingEngineLimitOrderLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    // Warm up the engine
    fixture.warmupEngine(engine);
    
    std::vector<Order> orders = fixture.generateOrderSequence(state.range(0), 0.1);
    
    for (auto _ : state) {
        for (const auto& order : orders) {
            auto result = engine.process_order(order);
            benchmark::DoNotOptimize(result);
        }
    }
    
    engine.stop();
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * state.range(0));
    state.SetComplexityN(state.range(0));
}

BENCHMARK(BM_MatchingEngineLimitOrderLatency)
    ->RangeMultiplier(2)
    ->Range(1, 10000)
    ->Complexity(benchmark::oN);

static void BM_MatchingEngineMarketOrderLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    // Create a book with limit orders
    auto limitOrders = fixture.generateOrderSequence(1000, 0.0);
    for (const auto& order : limitOrders) {
        engine.process_order(order);
    }
    
    // Create market orders
    std::vector<Order> marketOrders;
    marketOrders.reserve(state.range(0));
    for (size_t i = 0; i < state.range(0); ++i) {
        marketOrders.push_back(fixture.createBenchmarkOrder(
            i + 10000, OrderSide::BUY, OrderType::MARKET, 100, 0));
    }
    
    for (auto _ : state) {
        for (const auto& order : marketOrders) {
            auto result = engine.process_order(order);
            benchmark::DoNotOptimize(result);
        }
    }
    
    engine.stop();
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * state.range(0));
    state.SetComplexityN(state.range(0));
}

BENCHMARK(BM_MatchingEngineMarketOrderLatency)
    ->RangeMultiplier(2)
    ->Range(1, 10000)
    ->Complexity(benchmark::oN);

static void BM_MatchingEngineIOCOrderLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    // Create a book with limit orders
    auto limitOrders = fixture.generateOrderSequence(1000, 0.0);
    for (const auto& order : limitOrders) {
        engine.process_order(order);
    }
    
    // Create IOC orders
    std::vector<Order> iocOrders;
    iocOrders.reserve(state.range(0));
    for (size_t i = 0; i < state.range(0); ++i) {
        auto order = fixture.createBenchmarkOrder(
            i + 20000, OrderSide::BUY, OrderType::IOC, 100, 50000 + (i % 100));
        order.timeInForce = TimeInForce::IOC;
        iocOrders.push_back(order);
    }
    
    for (auto _ : state) {
        for (const auto& order : iocOrders) {
            auto result = engine.process_order(order);
            benchmark::DoNotOptimize(result);
        }
    }
    
    engine.stop();
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * state.range(0));
    state.SetComplexityN(state.range(0));
}

BENCHMARK(BM_MatchingEngineIOCOrderLatency)
    ->RangeMultiplier(2)
    ->Range(1, 10000)
    ->Complexity(benchmark::oN);

// Memory allocation latency benchmarks
static void BM_MemoryPoolAllocationLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    FixedSizeMemoryPool pool(64, 10000, false, 1024);
    
    for (auto _ : state) {
        void* block = pool.allocate();
        if (block) {
            pool.deallocate(block);
        }
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_MemoryPoolAllocationLatency);

static void BM_MemoryPoolBatchAllocationLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    FixedSizeMemoryPool pool(64, 10000, false, 1024);
    const size_t batchSize = state.range(0);
    
    for (auto _ : state) {
        std::vector<void*> blocks;
        blocks.reserve(batchSize);
        
        // Allocate batch
        for (size_t i = 0; i < batchSize; ++i) {
            void* block = pool.allocate();
            if (block) {
                blocks.push_back(block);
            }
        }
        
        // Deallocate batch
        for (void* block : blocks) {
            pool.deallocate(block);
        }
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * batchSize);
    state.SetComplexityN(batchSize);
}

BENCHMARK(BM_MemoryPoolBatchAllocationLatency)
    ->RangeMultiplier(2)
    ->Range(1, 1000)
    ->Complexity(benchmark::oN);

static void BM_ObjectPoolAllocationLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    ObjectPoolConfig config;
    config.initial_capacity = 10000;
    ObjectPool<int> pool(config);
    
    for (auto _ : state) {
        int* obj = pool.allocate();
        if (obj) {
            pool.deallocate(obj);
        }
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_ObjectPoolAllocationLatency);

static void BM_ObjectPoolConstructionLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    ObjectPoolConfig config;
    config.initial_capacity = 10000;
    ObjectPool<std::string> pool(config);
    
    for (auto _ : state) {
        std::string* obj = pool.construct("Benchmark string");
        if (obj) {
            pool.deallocate(obj);
        }
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_ObjectPoolConstructionLatency);

// Lock-free queue latency benchmarks
static void BM_LockFreeQueuePushLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    LockFreeQueue<int> queue;
    
    for (auto _ : state) {
        queue.push(42);
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_LockFreeQueuePushLatency);

static void BM_LockFreeQueuePopLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    LockFreeQueue<int> queue;
    
    // Pre-fill queue
    for (size_t i = 0; i < state.range(0); ++i) {
        queue.push(i);
    }
    
    for (auto _ : state) {
        int value;
        queue.pop(value);
        // Re-push to maintain queue size
        queue.push(value);
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations());
    state.SetComplexityN(state.range(0));
}

BENCHMARK(BM_LockFreeQueuePopLatency)
    ->RangeMultiplier(2)
    ->Range(1, 10000)
    ->Complexity(benchmark::oN);

static void BM_LockFreeQueuePushPopLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    LockFreeQueue<int> queue;
    
    for (auto _ : state) {
        queue.push(42);
        int value;
        queue.pop(value);
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_LockFreeQueuePushPopLatency);

// Concurrent latency benchmarks
static void BM_ConcurrentOrderProcessingLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numThreads = state.range(0);
    const size_t ordersPerThread = 1000;
    
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    // Warm up the engine
    fixture.warmupEngine(engine);
    
    auto worker = [&](int threadId) {
        std::vector<uint64_t> latencies;
        latencies.reserve(ordersPerThread);
        
        for (size_t i = 0; i < ordersPerThread; ++i) {
            Order order = fixture.createBenchmarkOrder(
                threadId * ordersPerThread + i + 1,
                OrderSide::BUY, OrderType::LIMIT, 100, 50000 + (i % 1000));
            
            auto start = get_high_frequency_ticks();
            auto result = engine.process_order(order);
            auto end = get_high_frequency_ticks();
            
            latencies.push_back(end - start);
        }
        
        return latencies;
    };
    
    for (auto _ : state) {
        std::vector<std::future<std::vector<uint64_t>>> futures;
        
        for (size_t i = 0; i < numThreads; ++i) {
            futures.emplace_back(std::async(std::launch::async, worker, i));
        }
        
        // Collect results
        for (auto& future : futures) {
            auto latencies = future.get();
            benchmark::DoNotOptimize(latencies);
        }
    }
    
    engine.stop();
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numThreads * ordersPerThread);
    state.SetComplexityN(numThreads);
}

BENCHMARK(BM_ConcurrentOrderProcessingLatency)
    ->RangeMultiplier(2)
    ->Range(1, 16)
    ->Complexity(benchmark::oN);

static void BM_ConcurrentMemoryAllocationLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numThreads = state.range(0);
    const size_t allocationsPerThread = 10000;
    
    auto worker = [&](int threadId) {
        std::vector<void*> blocks;
        blocks.reserve(allocationsPerThread);
        
        for (size_t i = 0; i < allocationsPerThread; ++i) {
            void* block = allocate_memory(64);
            if (block) {
                blocks.push_back(block);
            }
        }
        
        // Deallocate all blocks
        for (void* block : blocks) {
            deallocate_memory(block);
        }
        
        return blocks.size();
    };
    
    for (auto _ : state) {
        std::vector<std::future<size_t>> futures;
        
        for (size_t i = 0; i < numThreads; ++i) {
            futures.emplace_back(std::async(std::launch::async, worker, i));
        }
        
        // Collect results
        for (auto& future : futures) {
            auto result = future.get();
            benchmark::DoNotOptimize(result);
        }
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numThreads * allocationsPerThread);
    state.SetComplexityN(numThreads);
}

BENCHMARK(BM_ConcurrentMemoryAllocationLatency)
    ->RangeMultiplier(2)
    ->Range(1, 16)
    ->Complexity(benchmark::oN);

// High-frequency timer benchmarks
static void BM_HighFrequencyTimerLatency(benchmark::State& state) {
    for (auto _ : state) {
        auto ticks = get_high_frequency_ticks();
        benchmark::DoNotOptimize(ticks);
    }
    
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_HighFrequencyTimerLatency);

static void BM_CPUCycleCounterLatency(benchmark::State& state) {
    for (auto _ : state) {
        auto cycles = get_cpu_cycles();
        benchmark::DoNotOptimize(cycles);
    }
    
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_CPUCycleCounterLatency);

// Market data generation latency benchmarks
static void BM_MarketDataSnapshotLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    OrderBook orderBook("BTCUSD");
    
    // Add orders to create a realistic book
    auto orders = fixture.generateOrderSequence(state.range(0));
    for (const auto& order : orders) {
        orderBook.add_order(order);
    }
    
    for (auto _ : state) {
        auto marketData = orderBook.get_market_data();
        benchmark::DoNotOptimize(marketData);
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations());
    state.SetComplexityN(state.range(0));
}

BENCHMARK(BM_MarketDataSnapshotLatency)
    ->RangeMultiplier(2)
    ->Range(1, 10000)
    ->Complexity(benchmark::oN);

static void BM_OrderBookDepthLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    OrderBook orderBook("BTCUSD");
    
    // Add orders to create a realistic book
    auto orders = fixture.generateOrderSequence(state.range(0));
    for (const auto& order : orders) {
        orderBook.add_order(order);
    }
    
    for (auto _ : state) {
        auto depth = orderBook.get_order_book_depth(20);
        benchmark::DoNotOptimize(depth);
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations());
    state.SetComplexityN(state.range(0));
}

BENCHMARK(BM_OrderBookDepthLatency)
    ->RangeMultiplier(2)
    ->Range(1, 10000)
    ->Complexity(benchmark::oN);

// Fill report generation latency benchmarks
static void BM_FillReportGenerationLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    for (auto _ : state) {
        FillReport report;
        report.orderId = 1;
        report.symbol = "BTCUSD";
        report.side = OrderSide::BUY;
        report.quantity = 100;
        report.price = 50000;
        report.timestamp = get_high_frequency_ticks();
        
        benchmark::DoNotOptimize(report);
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_FillReportGenerationLatency);

// Order book statistics latency benchmarks
static void BM_OrderBookStatisticsLatency(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    OrderBook orderBook("BTCUSD");
    
    // Add orders to create a realistic book
    auto orders = fixture.generateOrderSequence(state.range(0));
    for (const auto& order : orders) {
        orderBook.add_order(order);
    }
    
    for (auto _ : state) {
        auto stats = orderBook.get_statistics();
        benchmark::DoNotOptimize(stats);
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations());
    state.SetComplexityN(state.range(0));
}

BENCHMARK(BM_OrderBookStatisticsLatency)
    ->RangeMultiplier(2)
    ->Range(1, 10000)
    ->Complexity(benchmark::oN);

// Custom benchmark counters and statistics
static void BM_LatencyDistribution(benchmark::State& state) {
    LatencyBenchmarkFixture fixture;
    fixture.SetUp();
    
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    // Warm up the engine
    fixture.warmupEngine(engine);
    
    std::vector<uint64_t> latencies;
    latencies.reserve(10000);
    
    for (auto _ : state) {
        for (size_t i = 0; i < 10000; ++i) {
            Order order = fixture.createBenchmarkOrder(
                i + 1, OrderSide::BUY, OrderType::LIMIT, 100, 50000 + (i % 1000));
            
            auto start = get_high_frequency_ticks();
            auto result = engine.process_order(order);
            auto end = get_high_frequency_ticks();
            
            latencies.push_back(end - start);
        }
        
        // Calculate statistics
        if (!latencies.empty()) {
            std::sort(latencies.begin(), latencies.end());
            uint64_t minLatency = latencies.front();
            uint64_t maxLatency = latencies.back();
            uint64_t medianLatency = latencies[latencies.size() / 2];
            uint64_t p99Latency = latencies[static_cast<size_t>(latencies.size() * 0.99)];
            uint64_t p999Latency = latencies[static_cast<size_t>(latencies.size() * 0.999)];
            
            // Set custom counters
            state.counters["MinLatency"] = minLatency;
            state.counters["MaxLatency"] = maxLatency;
            state.counters["MedianLatency"] = medianLatency;
            state.counters["P99Latency"] = p99Latency;
            state.counters["P999Latency"] = p999Latency;
        }
        
        latencies.clear();
    }
    
    engine.stop();
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * 10000);
}

BENCHMARK(BM_LatencyDistribution);

// Main function
int main(int argc, char** argv) {
    // Initialize Google Test
    ::testing::InitGoogleTest(&argc, argv);
    
    // Initialize Google Benchmark
    benchmark::Initialize(&argc, argv);
    
    // Add custom command line options
    if (argc > 1) {
        std::string arg = argv[1];
        if (arg == "--test") {
            // Run tests only
            return RUN_ALL_TESTS();
        } else if (arg == "--benchmark") {
            // Run benchmarks only
            benchmark::RunSpecifiedBenchmarks();
            return 0;
        }
    }
    
    // Run both tests and benchmarks
    int testResult = RUN_ALL_TESTS();
    benchmark::RunSpecifiedBenchmarks();
    
    return testResult;
}
