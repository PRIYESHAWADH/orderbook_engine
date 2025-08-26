#include <gtest/gtest.h>
#include <benchmark/benchmark.h>
#include "core/matching_engine.hpp"
#include "core/order_book.hpp"
#include "memory/memory_pool.hpp"
#include "memory/object_pool.hpp"
#include "utils/time_utils.hpp"
#include "utils/lock_free_queue.hpp"
#include <thread>
#include <chrono>
#include <random>
#include <algorithm>
#include <vector>
#include <set>
#include <atomic>
#include <future>
#include <iostream>
#include <fstream>

using namespace orderbook;

class StressTest : public ::testing::Test {
protected:
    void SetUp() override {
        g_memory_pool_manager = new MemoryPoolManager();
        g_object_pool_manager = new ObjectPoolManager();
        
        // Initialize multiple matching engines
        engines.emplace_back("BTCUSD");
        engines.emplace_back("ETHUSD");
        engines.emplace_back("ADAUSD");
        
        for (auto& engine : engines) {
            engine.start();
        }
        
        // Wait for engines to start
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    
    void TearDown() override {
        for (auto& engine : engines) {
            engine.stop();
        }
        
        delete g_memory_pool_manager;
        delete g_object_pool_manager;
        g_memory_pool_manager = nullptr;
        g_object_pool_manager = nullptr;
    }
    
    std::vector<MatchingEngine> engines;
    
    // Helper methods
    Order createRandomOrder(const std::string& symbol, uint64_t orderId) {
        static std::random_device rd;
        static std::mt19937 gen(rd());
        static std::uniform_int_distribution<> sideDist(0, 1);
        static std::uniform_int_distribution<> typeDist(0, 3);
        static std::uniform_int_distribution<> priceDist(1000, 100000);
        static std::uniform_int_distribution<> qtyDist(1, 10000);
        
        Order order;
        order.orderId = orderId;
        strcpy(order.symbol, symbol.c_str());
        order.side = (sideDist(gen) == 0) ? OrderSide::BUY : OrderSide::SELL;
        order.orderType = static_cast<OrderType>(typeDist(gen));
        order.quantity = qtyDist(gen);
        order.price = priceDist(gen);
        order.timeInForce = TimeInForce::GTC;
        order.timestamp = get_high_frequency_ticks();
        order.is_active = true;
        
        return order;
    }
    
    void waitForProcessing() {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    struct TestResult {
        uint64_t totalOrders;
        uint64_t totalTrades;
        double ordersPerSecond;
        double tradesPerSecond;
        uint64_t minLatency;
        uint64_t maxLatency;
        uint64_t medianLatency;
        uint64_t p99Latency;
        uint64_t totalMemoryUsage;
        uint64_t peakMemoryUsage;
    };
    
    TestResult runStressTest(size_t numOrders, size_t numThreads, size_t numEngines) {
        TestResult result{};
        result.totalOrders = numOrders;
        
        std::vector<std::thread> threads;
        std::atomic<uint64_t> totalProcessed{0};
        std::atomic<uint64_t> totalTrades{0};
        std::vector<uint64_t> latencies;
        latencies.reserve(numOrders);
        
        std::mutex latenciesMutex;
        
        auto worker = [&](int threadId) {
            std::vector<uint64_t> threadLatencies;
            threadLatencies.reserve(numOrders / numThreads);
            
            for (size_t i = 0; i < numOrders / numThreads; ++i) {
                size_t engineIdx = (threadId + i) % numEngines;
                auto& engine = engines[engineIdx];
                
                Order order = createRandomOrder(engine.get_symbol(), 
                                             threadId * (numOrders / numThreads) + i + 1);
                
                auto start = get_high_frequency_ticks();
                auto processResult = engine.process_order(order);
                auto end = get_high_frequency_ticks();
                
                uint64_t latency = end - start;
                threadLatencies.push_back(latency);
                
                totalProcessed++;
                totalTrades += processResult.fills.size();
            }
            
            // Merge latencies
            std::lock_guard<std::mutex> lock(latenciesMutex);
            latencies.insert(latencies.end(), threadLatencies.begin(), threadLatencies.end());
        };
        
        auto startTime = std::chrono::high_resolution_clock::now();
        
        // Start worker threads
        for (size_t i = 0; i < numThreads; ++i) {
            threads.emplace_back(worker, i);
        }
        
        // Wait for all threads to complete
        for (auto& thread : threads) {
            thread.join();
        }
        
        waitForProcessing();
        
        auto endTime = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);
        
        // Calculate statistics
        result.ordersPerSecond = (totalProcessed.load() * 1000000.0) / duration.count();
        result.tradesPerSecond = (totalTrades.load() * 1000000.0) / duration.count();
        result.totalTrades = totalTrades.load();
        
        // Calculate latency statistics
        if (!latencies.empty()) {
            std::sort(latencies.begin(), latencies.end());
            result.minLatency = latencies.front();
            result.maxLatency = latencies.back();
            result.medianLatency = latencies[latencies.size() / 2];
            result.p99Latency = latencies[static_cast<size_t>(latencies.size() * 0.99)];
        }
        
        // Get memory usage
        auto memoryStats = g_memory_pool_manager->get_stats();
        result.totalMemoryUsage = memoryStats.total_allocated;
        result.peakMemoryUsage = memoryStats.peak_usage;
        
        return result;
    }
};

// Extreme load stress tests
TEST_F(StressTest, ExtremeLoadTest) {
    const size_t numOrders = 1000000; // 1 million orders
    const size_t numThreads = 16;
    const size_t numEngines = engines.size();
    
    std::cout << "\n=== Extreme Load Stress Test ===" << std::endl;
    std::cout << "Orders: " << numOrders << ", Threads: " << numThreads 
              << ", Engines: " << numEngines << std::endl;
    
    auto result = runStressTest(numOrders, numThreads, numEngines);
    
    // Performance expectations
    EXPECT_GT(result.ordersPerSecond, 100000); // At least 100k orders/second
    EXPECT_GT(result.tradesPerSecond, 10000);  // At least 10k trades/second
    
    // Latency expectations
    EXPECT_LT(result.medianLatency, 1000);     // Median < 1μs
    EXPECT_LT(result.p99Latency, 10000);       // P99 < 10μs
    
    std::cout << "Results:" << std::endl;
    std::cout << "  Orders/sec: " << result.ordersPerSecond << std::endl;
    std::cout << "  Trades/sec: " << result.tradesPerSecond << std::endl;
    std::cout << "  Median Latency: " << result.medianLatency << " cycles" << std::endl;
    std::cout << "  P99 Latency: " << result.p99Latency << " cycles" << std::endl;
    std::cout << "  Memory Usage: " << result.totalMemoryUsage << " bytes" << std::endl;
    std::cout << "  Peak Memory: " << result.peakMemoryUsage << " bytes" << std::endl;
}

TEST_F(StressTest, SustainedLoadTest) {
    const size_t numOrders = 100000; // 100k orders per batch
    const size_t numBatches = 10;    // 10 batches
    const size_t numThreads = 8;
    const size_t numEngines = engines.size();
    
    std::cout << "\n=== Sustained Load Stress Test ===" << std::endl;
    std::cout << "Orders per batch: " << numOrders << ", Batches: " << numBatches 
              << ", Threads: " << numThreads << std::endl;
    
    std::vector<TestResult> batchResults;
    batchResults.reserve(numBatches);
    
    for (size_t batch = 0; batch < numBatches; ++batch) {
        std::cout << "Running batch " << (batch + 1) << "/" << numBatches << std::endl;
        
        auto result = runStressTest(numOrders, numThreads, numEngines);
        batchResults.push_back(result);
        
        // Small delay between batches
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    // Calculate average performance
    double avgOrdersPerSecond = 0;
    double avgTradesPerSecond = 0;
    uint64_t avgMedianLatency = 0;
    uint64_t avgP99Latency = 0;
    
    for (const auto& result : batchResults) {
        avgOrdersPerSecond += result.ordersPerSecond;
        avgTradesPerSecond += result.tradesPerSecond;
        avgMedianLatency += result.medianLatency;
        avgP99Latency += result.p99Latency;
    }
    
    avgOrdersPerSecond /= batchResults.size();
    avgTradesPerSecond /= batchResults.size();
    avgMedianLatency /= batchResults.size();
    avgP99Latency /= batchResults.size();
    
    // Performance expectations for sustained load
    EXPECT_GT(avgOrdersPerSecond, 80000);  // At least 80k orders/second sustained
    EXPECT_GT(avgTradesPerSecond, 8000);   // At least 8k trades/second sustained
    
    std::cout << "Average Results:" << std::endl;
    std::cout << "  Avg Orders/sec: " << avgOrdersPerSecond << std::endl;
    std::cout << "  Avg Trades/sec: " << avgTradesPerSecond << std::endl;
    std::cout << "  Avg Median Latency: " << avgMedianLatency << " cycles" << std::endl;
    std::cout << "  Avg P99 Latency: " << avgP99Latency << " cycles" << std::endl;
}

TEST_F(StressTest, MemoryPressureTest) {
    const size_t numOrders = 500000; // 500k orders
    const size_t numThreads = 12;
    const size_t numEngines = engines.size();
    
    std::cout << "\n=== Memory Pressure Stress Test ===" << std::endl;
    std::cout << "Orders: " << numOrders << ", Threads: " << numThreads << std::endl;
    
    // Monitor memory usage during test
    std::atomic<bool> monitoring{true};
    std::vector<uint64_t> memorySnapshots;
    
    auto memoryMonitor = std::async(std::launch::async, [&]() {
        while (monitoring.load()) {
            auto stats = g_memory_pool_manager->get_stats();
            memorySnapshots.push_back(stats.total_allocated);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    });
    
    auto result = runStressTest(numOrders, numThreads, numEngines);
    
    monitoring = false;
    memoryMonitor.wait();
    
    // Calculate memory statistics
    if (!memorySnapshots.empty()) {
        std::sort(memorySnapshots.begin(), memorySnapshots.end());
        uint64_t minMemory = memorySnapshots.front();
        uint64_t maxMemory = memorySnapshots.back();
        uint64_t medianMemory = memorySnapshots[memorySnapshots.size() / 2];
        
        std::cout << "Memory Statistics:" << std::endl;
        std::cout << "  Min: " << minMemory << " bytes" << std::endl;
        std::cout << "  Median: " << medianMemory << " bytes" << std::endl;
        std::cout << "  Max: " << maxMemory << " bytes" << std::endl;
        std::cout << "  Snapshots: " << memorySnapshots.size() << std::endl;
        
        // Memory should not grow excessively
        EXPECT_LT(maxMemory, 1024 * 1024 * 1024); // Less than 1GB
        EXPECT_LT(maxMemory / minMemory, 10);      // Memory growth factor < 10x
    }
    
    // Performance should remain good under memory pressure
    EXPECT_GT(result.ordersPerSecond, 60000); // At least 60k orders/second
    EXPECT_LT(result.p99Latency, 20000);      // P99 latency < 20μs
}

TEST_F(StressTest, ConcurrentEngineTest) {
    const size_t numOrders = 200000; // 200k orders per engine
    const size_t numThreads = 4;     // 4 threads per engine
    const size_t numEngines = engines.size();
    
    std::cout << "\n=== Concurrent Engine Stress Test ===" << std::endl;
    std::cout << "Orders per engine: " << numOrders << ", Threads per engine: " << numThreads 
              << ", Total engines: " << numEngines << std::endl;
    
    std::vector<std::future<TestResult>> futures;
    
    // Run stress test on each engine concurrently
    for (size_t engineIdx = 0; engineIdx < numEngines; ++engineIdx) {
        futures.emplace_back(std::async(std::launch::async, [&, engineIdx]() {
            return runStressTest(numOrders, numThreads, 1); // Single engine
        }));
    }
    
    // Collect results
    std::vector<TestResult> results;
    for (auto& future : futures) {
        results.push_back(future.get());
    }
    
    // Calculate total performance
    double totalOrdersPerSecond = 0;
    double totalTradesPerSecond = 0;
    
    for (const auto& result : results) {
        totalOrdersPerSecond += result.ordersPerSecond;
        totalTradesPerSecond += result.tradesPerSecond;
    }
    
    std::cout << "Total Performance:" << std::endl;
    std::cout << "  Total Orders/sec: " << totalOrdersPerSecond << std::endl;
    std::cout << "  Total Trades/sec: " << totalTradesPerSecond << std::endl;
    std::cout << "  Per Engine Orders/sec: " << (totalOrdersPerSecond / numEngines) << std::endl;
    
    // Total performance should scale with number of engines
    EXPECT_GT(totalOrdersPerSecond, 150000); // At least 150k total orders/second
    EXPECT_GT(totalOrdersPerSecond / numEngines, 40000); // At least 40k per engine
}

TEST_F(StressTest, OrderTypeMixTest) {
    const size_t numOrders = 300000; // 300k orders
    const size_t numThreads = 8;
    const size_t numEngines = engines.size();
    
    std::cout << "\n=== Order Type Mix Stress Test ===" << std::endl;
    std::cout << "Orders: " << numOrders << ", Threads: " << numThreads << std::endl;
    
    // Create orders with specific type distribution
    std::vector<Order> orders;
    orders.reserve(numOrders);
    
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> priceDist(1000, 100000);
    std::uniform_int_distribution<> qtyDist(1, 10000);
    
    // 60% limit orders, 20% market orders, 15% IOC, 5% FOK
    for (size_t i = 0; i < numOrders; ++i) {
        Order order;
        order.orderId = i + 1;
        strcpy(order.symbol, "BTCUSD");
        order.side = (i % 2 == 0) ? OrderSide::BUY : OrderSide::SELL;
        
        // Distribute order types
        int typeRand = i % 100;
        if (typeRand < 60) {
            order.orderType = OrderType::LIMIT;
            order.price = priceDist(gen);
        } else if (typeRand < 80) {
            order.orderType = OrderType::MARKET;
            order.price = 0;
        } else if (typeRand < 95) {
            order.orderType = OrderType::IOC;
            order.price = priceDist(gen);
            order.timeInForce = TimeInForce::IOC;
        } else {
            order.orderType = OrderType::FOK;
            order.price = priceDist(gen);
            order.timeInForce = TimeInForce::FOK;
        }
        
        order.quantity = qtyDist(gen);
        if (order.timeInForce == TimeInForce::GTC) {
            order.timeInForce = TimeInForce::GTC;
        }
        order.timestamp = get_high_frequency_ticks();
        order.is_active = true;
        
        orders.push_back(order);
    }
    
    // Process orders
    auto& engine = engines[0]; // Use first engine
    std::vector<uint64_t> latencies;
    latencies.reserve(numOrders);
    
    auto startTime = std::chrono::high_resolution_clock::now();
    
    for (const auto& order : orders) {
        auto start = get_high_frequency_ticks();
        auto result = engine.process_order(order);
        auto end = get_high_frequency_ticks();
        
        latencies.push_back(end - start);
    }
    
    waitForProcessing();
    
    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);
    
    double ordersPerSecond = (numOrders * 1000000.0) / duration.count();
    
    // Calculate latency statistics
    std::sort(latencies.begin(), latencies.end());
    uint64_t medianLatency = latencies[latencies.size() / 2];
    uint64_t p99Latency = latencies[static_cast<size_t>(latencies.size() * 0.99)];
    
    std::cout << "Order Type Mix Results:" << std::endl;
    std::cout << "  Orders/sec: " << ordersPerSecond << std::endl;
    std::cout << "  Median Latency: " << medianLatency << " cycles" << std::endl;
    std::cout << "  P99 Latency: " << p99Latency << " cycles" << std::endl;
    
    // Performance expectations for mixed order types
    EXPECT_GT(ordersPerSecond, 50000);  // At least 50k orders/second
    EXPECT_LT(medianLatency, 2000);     // Median < 2μs
    EXPECT_LT(p99Latency, 20000);       // P99 < 20μs
}

TEST_F(StressTest, LockFreeQueueStressTest) {
    const size_t numOperations = 1000000; // 1M operations
    const size_t numThreads = 16;
    
    std::cout << "\n=== Lock-Free Queue Stress Test ===" << std::endl;
    std::cout << "Operations: " << numOperations << ", Threads: " << numThreads << std::endl;
    
    LockFreeQueue<int> queue;
    std::atomic<uint64_t> totalPushed{0};
    std::atomic<uint64_t> totalPopped{0};
    std::atomic<uint64_t> totalFailed{0};
    
    auto startTime = std::chrono::high_resolution_clock::now();
    
    // Producer threads
    std::vector<std::thread> producers;
    for (size_t i = 0; i < numThreads / 2; ++i) {
        producers.emplace_back([&, i]() {
            for (size_t j = 0; j < numOperations / (numThreads / 2); ++j) {
                int value = static_cast<int>(i * 10000 + j);
                if (queue.push(value)) {
                    totalPushed++;
                } else {
                    totalFailed++;
                }
            }
        });
    }
    
    // Consumer threads
    std::vector<std::thread> consumers;
    for (size_t i = 0; i < numThreads / 2; ++i) {
        consumers.emplace_back([&]() {
            for (size_t j = 0; j < numOperations / (numThreads / 2); ++j) {
                int value;
                if (queue.pop(value)) {
                    totalPopped++;
                }
            }
        });
    }
    
    // Wait for all threads to complete
    for (auto& thread : producers) {
        thread.join();
    }
    for (auto& thread : consumers) {
        thread.join();
    }
    
    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);
    
    double operationsPerSecond = ((totalPushed.load() + totalPopped.load()) * 1000000.0) / duration.count();
    
    std::cout << "Lock-Free Queue Results:" << std::endl;
    std::cout << "  Total Pushed: " << totalPushed.load() << std::endl;
    std::cout << "  Total Popped: " << totalPopped.load() << std::endl;
    std::cout << "  Total Failed: " << totalFailed.load() << std::endl;
    std::cout << "  Operations/sec: " << operationsPerSecond << std::endl;
    
    // Performance expectations
    EXPECT_GT(operationsPerSecond, 2000000); // At least 2M operations/second
    EXPECT_GT(totalPushed.load(), numOperations * 0.9); // At least 90% success rate
    EXPECT_GT(totalPopped.load(), numOperations * 0.8); // At least 80% consumed
}

TEST_F(StressTest, MemoryPoolStressTest) {
    const size_t numAllocations = 1000000; // 1M allocations
    const size_t numThreads = 16;
    
    std::cout << "\n=== Memory Pool Stress Test ===" << std::endl;
    std::cout << "Allocations: " << numAllocations << ", Threads: " << numThreads << std::endl;
    
    std::atomic<uint64_t> totalAllocated{0};
    std::atomic<uint64_t> totalDeallocated{0};
    std::atomic<uint64_t> totalFailed{0};
    
    auto startTime = std::chrono::high_resolution_clock::now();
    
    std::vector<std::thread> threads;
    
    auto worker = [&](int threadId) {
        std::vector<void*> blocks;
        blocks.reserve(1000);
        
        for (size_t i = 0; i < numAllocations / numThreads; ++i) {
            // Allocate random size
            size_t size = 64 + (i % 1000) * 8;
            void* block = allocate_memory(size);
            
            if (block) {
                blocks.push_back(block);
                totalAllocated++;
                
                // Deallocate some blocks to create fragmentation
                if (blocks.size() > 100 && (i % 10 == 0)) {
                    void* blockToFree = blocks.back();
                    blocks.pop_back();
                    deallocate_memory(blockToFree);
                    totalDeallocated++;
                }
            } else {
                totalFailed++;
            }
        }
        
        // Deallocate remaining blocks
        for (void* block : blocks) {
            deallocate_memory(block);
            totalDeallocated++;
        }
    };
    
    // Start worker threads
    for (size_t i = 0; i < numThreads; ++i) {
        threads.emplace_back(worker, i);
    }
    
    // Wait for all threads to complete
    for (auto& thread : threads) {
        thread.join();
    }
    
    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);
    
    double allocationsPerSecond = (totalAllocated.load() * 1000000.0) / duration.count();
    
    std::cout << "Memory Pool Results:" << std::endl;
    std::cout << "  Total Allocated: " << totalAllocated.load() << std::endl;
    std::cout << "  Total Deallocated: " << totalDeallocated.load() << std::endl;
    std::cout << "  Total Failed: " << totalFailed.load() << std::endl;
    std::cout << "  Allocations/sec: " << allocationsPerSecond << std::endl;
    
    // Performance expectations
    EXPECT_GT(allocationsPerSecond, 1000000); // At least 1M allocations/second
    EXPECT_EQ(totalAllocated.load(), totalDeallocated.load()); // All memory should be freed
    EXPECT_LT(totalFailed.load(), numAllocations * 0.01); // Less than 1% failure rate
}

// Benchmark tests
static void BM_StressTestOrderProcessing(benchmark::State& state) {
    // Setup
    g_memory_pool_manager = new MemoryPoolManager();
    g_object_pool_manager = new ObjectPoolManager();
    
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    const size_t numOrders = state.range(0);
    std::vector<Order> orders;
    orders.reserve(numOrders);
    
    // Generate test orders
    for (size_t i = 0; i < numOrders; ++i) {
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
    delete g_memory_pool_manager;
    delete g_object_pool_manager;
    
    state.SetItemsProcessed(state.iterations() * numOrders);
    state.SetComplexityN(numOrders);
}

BENCHMARK(BM_StressTestOrderProcessing)
    ->RangeMultiplier(4)
    ->Range(1000, 100000)
    ->Complexity(benchmark::oN);

static void BM_StressTestConcurrentProcessing(benchmark::State& state) {
    // Setup
    g_memory_pool_manager = new MemoryPoolManager();
    g_object_pool_manager = new ObjectPoolManager();
    
    const size_t numThreads = state.range(0);
    const size_t ordersPerThread = 10000;
    
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    auto worker = [&](int threadId) {
        for (size_t i = 0; i < ordersPerThread; ++i) {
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
        
        for (size_t i = 0; i < numThreads; ++i) {
            threads.emplace_back(worker, i);
        }
        
        for (auto& thread : threads) {
            thread.join();
        }
    }
    
    engine.stop();
    delete g_memory_pool_manager;
    delete g_object_pool_manager;
    
    state.SetItemsProcessed(state.iterations() * numThreads * ordersPerThread);
    state.SetComplexityN(numThreads);
}

BENCHMARK(BM_StressTestConcurrentProcessing)
    ->RangeMultiplier(2)
    ->Range(1, 32)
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
