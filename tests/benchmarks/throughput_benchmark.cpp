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
#include <future>
#include <queue>

using namespace orderbook;

// Global managers for benchmarks
MemoryPoolManager* g_benchmark_memory_manager = nullptr;
ObjectPoolManager* g_benchmark_object_manager = nullptr;

// Benchmark fixtures
class ThroughputBenchmarkFixture {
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
    
    std::vector<Order> generateHighVolumeOrders(size_t count, double fillRate = 0.1) {
        std::vector<Order> orders;
        orders.reserve(count);
        
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<> fillDist(0.0, 1.0);
        std::uniform_int_distribution<> priceDist(45000, 55000);
        std::uniform_int_distribution<> qtyDist(1, 10000);
        std::uniform_int_distribution<> typeDist(0, 100);
        
        for (size_t i = 0; i < count; ++i) {
            OrderSide side = (i % 2 == 0) ? OrderSide::BUY : OrderSide::SELL;
            OrderType type;
            
            // Distribute order types: 70% limit, 20% market, 8% IOC, 2% FOK
            int typeRand = typeDist(gen);
            if (typeRand < 70) {
                type = OrderType::LIMIT;
            } else if (typeRand < 90) {
                type = OrderType::MARKET;
            } else if (typeRand < 98) {
                type = OrderType::IOC;
            } else {
                type = OrderType::FOK;
            }
            
            Quantity quantity = qtyDist(gen);
            Price price = 0;
            
            if (type != OrderType::MARKET) {
                price = priceDist(gen);
                
                // Adjust price to create fills
                if (fillDist(gen) < fillRate) {
                    if (side == OrderSide::BUY) {
                        price = 50000 + (i % 500); // Higher prices for buys
                    } else {
                        price = 50000 - (i % 500); // Lower prices for sells
                    }
                }
            }
            
            auto order = createBenchmarkOrder(i + 1, side, type, quantity, price);
            if (type == OrderType::IOC) {
                order.timeInForce = TimeInForce::IOC;
            } else if (type == OrderType::FOK) {
                order.timeInForce = TimeInForce::FOK;
            }
            
            orders.push_back(order);
        }
        
        return orders;
    }
    
    void warmupEngine(MatchingEngine& engine, size_t numOrders = 10000) {
        auto orders = generateHighVolumeOrders(numOrders, 0.05);
        for (const auto& order : orders) {
            engine.process_order(order);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    
    struct ThroughputResult {
        uint64_t totalOrders;
        uint64_t totalTrades;
        double ordersPerSecond;
        double tradesPerSecond;
        uint64_t totalLatency;
        double avgLatency;
        uint64_t minLatency;
        uint64_t maxLatency;
        uint64_t memoryUsage;
        double cpuUtilization;
    };
    
    ThroughputResult measureThroughput(const std::vector<Order>& orders, 
                                     MatchingEngine& engine, 
                                     size_t numThreads = 1) {
        ThroughputResult result{};
        result.totalOrders = orders.size();
        
        std::vector<std::thread> threads;
        std::atomic<uint64_t> totalProcessed{0};
        std::atomic<uint64_t> totalTrades{0};
        std::atomic<uint64_t> totalLatency{0};
        std::atomic<uint64_t> minLatency{UINT64_MAX};
        std::atomic<uint64_t> maxLatency{0};
        
        std::mutex latenciesMutex;
        std::vector<uint64_t> allLatencies;
        allLatencies.reserve(orders.size());
        
        auto worker = [&](int threadId) {
            std::vector<uint64_t> threadLatencies;
            size_t startIdx = (threadId * orders.size()) / numThreads;
            size_t endIdx = ((threadId + 1) * orders.size()) / numThreads;
            
            for (size_t i = startIdx; i < endIdx; ++i) {
                auto start = get_high_frequency_ticks();
                auto processResult = engine.process_order(orders[i]);
                auto end = get_high_frequency_ticks();
                
                uint64_t latency = end - start;
                threadLatencies.push_back(latency);
                
                totalProcessed++;
                totalTrades += processResult.fills.size();
                totalLatency += latency;
                
                // Update min/max latency atomically
                uint64_t currentMin = minLatency.load();
                while (latency < currentMin && 
                       !minLatency.compare_exchange_weak(currentMin, latency));
                
                uint64_t currentMax = maxLatency.load();
                while (latency > currentMax && 
                       !maxLatency.compare_exchange_weak(currentMax, latency));
            }
            
            // Merge latencies
            std::lock_guard<std::mutex> lock(latenciesMutex);
            allLatencies.insert(allLatencies.end(), threadLatencies.begin(), threadLatencies.end());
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
        
        auto endTime = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);
        
        // Calculate statistics
        result.ordersPerSecond = (totalProcessed.load() * 1000000.0) / duration.count();
        result.tradesPerSecond = (totalTrades.load() * 1000000.0) / duration.count();
        result.totalTrades = totalTrades.load();
        result.avgLatency = static_cast<double>(totalLatency.load()) / totalProcessed.load();
        result.minLatency = minLatency.load();
        result.maxLatency = maxLatency.load();
        
        // Get memory usage
        auto memoryStats = g_benchmark_memory_manager->get_stats();
        result.memoryUsage = memoryStats.total_allocated;
        
        return result;
    }
};

// Basic throughput benchmarks
static void BM_OrderBookThroughput(benchmark::State& state) {
    ThroughputBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numOrders = state.range(0);
    OrderBook orderBook("BTCUSD");
    std::vector<Order> orders = fixture.generateHighVolumeOrders(numOrders);
    
    for (auto _ : state) {
        for (const auto& order : orders) {
            orderBook.add_order(order);
        }
        
        // Clear for next iteration
        orderBook.clear();
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numOrders);
    state.SetComplexityN(numOrders);
}

BENCHMARK(BM_OrderBookThroughput)
    ->RangeMultiplier(4)
    ->Range(1000, 100000)
    ->Complexity(benchmark::oN);

static void BM_MatchingEngineThroughput(benchmark::State& state) {
    ThroughputBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numOrders = state.range(0);
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    // Warm up the engine
    fixture.warmupEngine(engine);
    
    std::vector<Order> orders = fixture.generateHighVolumeOrders(numOrders, 0.15);
    
    for (auto _ : state) {
        for (const auto& order : orders) {
            auto result = engine.process_order(order);
            benchmark::DoNotOptimize(result);
        }
    }
    
    engine.stop();
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numOrders);
    state.SetComplexityN(numOrders);
}

BENCHMARK(BM_MatchingEngineThroughput)
    ->RangeMultiplier(4)
    ->Range(1000, 100000)
    ->Complexity(benchmark::oN);

// Concurrent throughput benchmarks
static void BM_ConcurrentOrderBookThroughput(benchmark::State& state) {
    ThroughputBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numOrders = state.range(0);
    const size_t numThreads = state.range(1);
    
    OrderBook orderBook("BTCUSD");
    std::vector<Order> orders = fixture.generateHighVolumeOrders(numOrders);
    
    auto worker = [&](int threadId) {
        size_t startIdx = (threadId * numOrders) / numThreads;
        size_t endIdx = ((threadId + 1) * numOrders) / numThreads;
        
        for (size_t i = startIdx; i < endIdx; ++i) {
            orderBook.add_order(orders[i]);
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
        
        // Clear for next iteration
        orderBook.clear();
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numOrders);
    state.SetComplexityN(numOrders);
}

BENCHMARK(BM_ConcurrentOrderBookThroughput)
    ->Args({10000, 1})
    ->Args({10000, 2})
    ->Args({10000, 4})
    ->Args({10000, 8})
    ->Args({10000, 16})
    ->Args({50000, 1})
    ->Args({50000, 2})
    ->Args({50000, 4})
    ->Args({50000, 8})
    ->Args({50000, 16})
    ->Complexity(benchmark::oN);

static void BM_ConcurrentMatchingEngineThroughput(benchmark::State& state) {
    ThroughputBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numOrders = state.range(0);
    const size_t numThreads = state.range(1);
    
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    // Warm up the engine
    fixture.warmupEngine(engine);
    
    std::vector<Order> orders = fixture.generateHighVolumeOrders(numOrders, 0.15);
    
    auto worker = [&](int threadId) {
        size_t startIdx = (threadId * numOrders) / numThreads;
        size_t endIdx = ((threadId + 1) * numOrders) / numThreads;
        
        for (size_t i = startIdx; i < endIdx; ++i) {
            auto result = engine.process_order(orders[i]);
            benchmark::DoNotOptimize(result);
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
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numOrders);
    state.SetComplexityN(numOrders);
}

BENCHMARK(BM_ConcurrentMatchingEngineThroughput)
    ->Args({10000, 1})
    ->Args({10000, 2})
    ->Args({10000, 4})
    ->Args({10000, 8})
    ->Args({10000, 16})
    ->Args({50000, 1})
    ->Args({50000, 2})
    ->Args({50000, 4})
    ->Args({50000, 8})
    ->Args({50000, 16})
    ->Complexity(benchmark::oN);

// Memory pool throughput benchmarks
static void BM_MemoryPoolThroughput(benchmark::State& state) {
    ThroughputBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numAllocations = state.range(0);
    const size_t numThreads = state.range(1);
    
    FixedSizeMemoryPool pool(64, 100000, false, 1024);
    
    auto worker = [&](int threadId) {
        std::vector<void*> blocks;
        blocks.reserve(numAllocations / numThreads);
        
        for (size_t i = 0; i < numAllocations / numThreads; ++i) {
            void* block = pool.allocate();
            if (block) {
                blocks.push_back(block);
            }
        }
        
        // Deallocate all blocks
        for (void* block : blocks) {
            pool.deallocate(block);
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
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numAllocations);
    state.SetComplexityN(numAllocations);
}

BENCHMARK(BM_MemoryPoolThroughput)
    ->Args({100000, 1})
    ->Args({100000, 2})
    ->Args({100000, 4})
    ->Args({100000, 8})
    ->Args({100000, 16})
    ->Args({1000000, 1})
    ->Args({1000000, 2})
    ->Args({1000000, 4})
    ->Args({1000000, 8})
    ->Args({1000000, 16})
    ->Complexity(benchmark::oN);

static void BM_ObjectPoolThroughput(benchmark::State& state) {
    ThroughputBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numAllocations = state.range(0);
    const size_t numThreads = state.range(1);
    
    ObjectPoolConfig config;
    config.initial_capacity = 100000;
    config.max_capacity = 1000000;
    ObjectPool<int> pool(config);
    
    auto worker = [&](int threadId) {
        std::vector<int*> objects;
        objects.reserve(numAllocations / numThreads);
        
        for (size_t i = 0; i < numAllocations / numThreads; ++i) {
            int* obj = pool.allocate();
            if (obj) {
                *obj = static_cast<int>(i);
                objects.push_back(obj);
            }
        }
        
        // Deallocate all objects
        for (int* obj : objects) {
            pool.deallocate(obj);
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
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numAllocations);
    state.SetComplexityN(numAllocations);
}

BENCHMARK(BM_ObjectPoolThroughput)
    ->Args({100000, 1})
    ->Args({100000, 2})
    ->Args({100000, 4})
    ->Args({100000, 8})
    ->Args({100000, 16})
    ->Args({1000000, 1})
    ->Args({1000000, 2})
    ->Args({1000000, 4})
    ->Args({1000000, 8})
    ->Args({1000000, 16})
    ->Complexity(benchmark::oN);

// Lock-free queue throughput benchmarks
static void BM_LockFreeQueueThroughput(benchmark::State& state) {
    ThroughputBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numOperations = state.range(0);
    const size_t numThreads = state.range(1);
    
    LockFreeQueue<int> queue;
    
    auto producer = [&](int threadId) {
        for (size_t i = 0; i < numOperations / numThreads; ++i) {
            int value = static_cast<int>(threadId * 10000 + i);
            queue.push(value);
        }
    };
    
    auto consumer = [&](int threadId) {
        for (size_t i = 0; i < numOperations / numThreads; ++i) {
            int value;
            queue.pop(value);
        }
    };
    
    for (auto _ : state) {
        std::vector<std::thread> producerThreads;
        std::vector<std::thread> consumerThreads;
        
        // Start producers
        for (size_t i = 0; i < numThreads / 2; ++i) {
            producerThreads.emplace_back(producer, i);
        }
        
        // Start consumers
        for (size_t i = 0; i < numThreads / 2; ++i) {
            consumerThreads.emplace_back(consumer, i);
        }
        
        // Wait for all threads to complete
        for (auto& thread : producerThreads) {
            thread.join();
        }
        for (auto& thread : consumerThreads) {
            thread.join();
        }
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numOperations);
    state.SetComplexityN(numOperations);
}

BENCHMARK(BM_LockFreeQueueThroughput)
    ->Args({100000, 2})
    ->Args({100000, 4})
    ->Args({100000, 8})
    ->Args({100000, 16})
    ->Args({1000000, 2})
    ->Args({1000000, 4})
    ->Args({1000000, 8})
    ->Args({1000000, 16})
    ->Complexity(benchmark::oN);

// Multi-engine throughput benchmarks
static void BM_MultiEngineThroughput(benchmark::State& state) {
    ThroughputBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numOrders = state.range(0);
    const size_t numEngines = state.range(1);
    const size_t numThreads = state.range(2);
    
    std::vector<std::unique_ptr<MatchingEngine>> engines;
    engines.reserve(numEngines);
    
    // Create engines
    for (size_t i = 0; i < numEngines; ++i) {
        engines.emplace_back(new MatchingEngine("ENGINE" + std::to_string(i)));
        engines[i]->start();
    }
    
    // Warm up engines
    for (auto& engine : engines) {
        fixture.warmupEngine(*engine);
    }
    
    // Generate orders for each engine
    std::vector<std::vector<Order>> engineOrders;
    engineOrders.reserve(numEngines);
    
    for (size_t i = 0; i < numEngines; ++i) {
        engineOrders.push_back(fixture.generateHighVolumeOrders(numOrders / numEngines, 0.15));
    }
    
    auto worker = [&](int threadId) {
        size_t engineIdx = threadId % numEngines;
        size_t ordersPerThread = (numOrders / numEngines) / numThreads;
        size_t startIdx = (threadId / numEngines) * ordersPerThread;
        size_t endIdx = startIdx + ordersPerThread;
        
        auto& engine = *engines[engineIdx];
        auto& orders = engineOrders[engineIdx];
        
        for (size_t i = startIdx; i < endIdx; ++i) {
            auto result = engine.process_order(orders[i]);
            benchmark::DoNotOptimize(result);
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
    
    // Stop engines
    for (auto& engine : engines) {
        engine->stop();
    }
    
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numOrders);
    state.SetComplexityN(numOrders);
}

BENCHMARK(BM_MultiEngineThroughput)
    ->Args({50000, 1, 8})
    ->Args({50000, 2, 8})
    ->Args({50000, 4, 8})
    ->Args({50000, 8, 8})
    ->Args({100000, 1, 16})
    ->Args({100000, 2, 16})
    ->Args({100000, 4, 16})
    ->Args({100000, 8, 16})
    ->Complexity(benchmark::oN);

// Sustained throughput benchmarks
static void BM_SustainedThroughput(benchmark::State& state) {
    ThroughputBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numOrders = state.range(0);
    const size_t numBatches = state.range(1);
    const size_t numThreads = state.range(2);
    
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    // Warm up the engine
    fixture.warmupEngine(engine);
    
    std::vector<ThroughputResult> batchResults;
    batchResults.reserve(numBatches);
    
    for (auto _ : state) {
        for (size_t batch = 0; batch < numBatches; ++batch) {
            std::vector<Order> orders = fixture.generateHighVolumeOrders(numOrders, 0.15);
            auto result = fixture.measureThroughput(orders, engine, numThreads);
            batchResults.push_back(result);
            
            // Small delay between batches
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        
        // Calculate average throughput
        double avgOrdersPerSecond = 0;
        double avgTradesPerSecond = 0;
        
        for (const auto& result : batchResults) {
            avgOrdersPerSecond += result.ordersPerSecond;
            avgTradesPerSecond += result.tradesPerSecond;
        }
        
        avgOrdersPerSecond /= batchResults.size();
        avgTradesPerSecond /= batchResults.size();
        
        // Set custom counters
        state.counters["AvgOrdersPerSecond"] = avgOrdersPerSecond;
        state.counters["AvgTradesPerSecond"] = avgTradesPerSecond;
        state.counters["TotalBatches"] = numBatches;
        
        batchResults.clear();
    }
    
    engine.stop();
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numOrders * numBatches);
    state.SetComplexityN(numOrders);
}

BENCHMARK(BM_SustainedThroughput)
    ->Args({10000, 5, 8})
    ->Args({10000, 10, 8})
    ->Args({10000, 20, 8})
    ->Args({50000, 5, 16})
    ->Args({50000, 10, 16})
    ->Args({50000, 20, 16})
    ->Complexity(benchmark::oN);

// Memory pressure throughput benchmarks
static void BM_MemoryPressureThroughput(benchmark::State& state) {
    ThroughputBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numOrders = state.range(0);
    const size_t numThreads = state.range(1);
    
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    // Warm up the engine
    fixture.warmupEngine(engine);
    
    // Pre-allocate some memory to create pressure
    std::vector<void*> memoryBlocks;
    const size_t numBlocks = 100000;
    
    for (size_t i = 0; i < numBlocks; ++i) {
        void* block = allocate_memory(64);
        if (block) {
            memoryBlocks.push_back(block);
        }
    }
    
    std::vector<Order> orders = fixture.generateHighVolumeOrders(numOrders, 0.15);
    
    for (auto _ : state) {
        auto result = fixture.measureThroughput(orders, engine, numThreads);
        
        // Set custom counters
        state.counters["OrdersPerSecond"] = result.ordersPerSecond;
        state.counters["TradesPerSecond"] = result.tradesPerSecond;
        state.counters["AvgLatency"] = result.avgLatency;
        state.counters["MemoryUsage"] = result.memoryUsage;
    }
    
    // Free pre-allocated memory
    for (void* block : memoryBlocks) {
        deallocate_memory(block);
    }
    
    engine.stop();
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numOrders);
    state.SetComplexityN(numOrders);
}

BENCHMARK(BM_MemoryPressureThroughput)
    ->Args({10000, 8})
    ->Args({10000, 16})
    ->Args({50000, 8})
    ->Args({50000, 16})
    ->Complexity(benchmark::oN);

// Order type mix throughput benchmarks
static void BM_OrderTypeMixThroughput(benchmark::State& state) {
    ThroughputBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numOrders = state.range(0);
    const size_t numThreads = state.range(1);
    
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    // Warm up the engine
    fixture.warmupEngine(engine);
    
    // Create orders with specific type distribution
    std::vector<Order> orders;
    orders.reserve(numOrders);
    
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> priceDist(45000, 55000);
    std::uniform_int_distribution<> qtyDist(1, 10000);
    
    // 60% limit orders, 25% market orders, 12% IOC, 3% FOK
    for (size_t i = 0; i < numOrders; ++i) {
        OrderSide side = (i % 2 == 0) ? OrderSide::BUY : OrderSide::SELL;
        OrderType type;
        Price price = 0;
        TimeInForce timeInForce = TimeInForce::GTC;
        
        int typeRand = i % 100;
        if (typeRand < 60) {
            type = OrderType::LIMIT;
            price = priceDist(gen);
        } else if (typeRand < 85) {
            type = OrderType::MARKET;
        } else if (typeRand < 97) {
            type = OrderType::IOC;
            price = priceDist(gen);
            timeInForce = TimeInForce::IOC;
        } else {
            type = OrderType::FOK;
            price = priceDist(gen);
            timeInForce = TimeInForce::FOK;
        }
        
        auto order = fixture.createBenchmarkOrder(i + 1, side, type, qtyDist(gen), price);
        order.timeInForce = timeInForce;
        orders.push_back(order);
    }
    
    for (auto _ : state) {
        auto result = fixture.measureThroughput(orders, engine, numThreads);
        
        // Set custom counters
        state.counters["OrdersPerSecond"] = result.ordersPerSecond;
        state.counters["TradesPerSecond"] = result.tradesPerSecond;
        state.counters["AvgLatency"] = result.avgLatency;
        state.counters["LimitOrders"] = numOrders * 0.6;
        state.counters["MarketOrders"] = numOrders * 0.25;
        state.counters["IOCOrders"] = numOrders * 0.12;
        state.counters["FOKOrders"] = numOrders * 0.03;
    }
    
    engine.stop();
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numOrders);
    state.SetComplexityN(numOrders);
}

BENCHMARK(BM_OrderTypeMixThroughput)
    ->Args({10000, 8})
    ->Args({10000, 16})
    ->Args({50000, 8})
    ->Args({50000, 16})
    ->Complexity(benchmark::oN);

// Custom benchmark counters and statistics
static void BM_ThroughputDistribution(benchmark::State& state) {
    ThroughputBenchmarkFixture fixture;
    fixture.SetUp();
    
    const size_t numOrders = state.range(0);
    const size_t numThreads = state.range(1);
    
    MatchingEngine engine("BTCUSD");
    engine.start();
    
    // Warm up the engine
    fixture.warmupEngine(engine);
    
    std::vector<double> throughputs;
    throughputs.reserve(10);
    
    for (auto _ : state) {
        for (size_t run = 0; run < 10; ++run) {
            std::vector<Order> orders = fixture.generateHighVolumeOrders(numOrders, 0.15);
            auto result = fixture.measureThroughput(orders, engine, numThreads);
            throughputs.push_back(result.ordersPerSecond);
        }
        
        // Calculate statistics
        if (!throughputs.empty()) {
            std::sort(throughputs.begin(), throughputs.end());
            double minThroughput = throughputs.front();
            double maxThroughput = throughputs.back();
            double medianThroughput = throughputs[throughputs.size() / 2];
            double p99Throughput = throughputs[static_cast<size_t>(throughputs.size() * 0.99)];
            
            // Set custom counters
            state.counters["MinThroughput"] = minThroughput;
            state.counters["MaxThroughput"] = maxThroughput;
            state.counters["MedianThroughput"] = medianThroughput;
            state.counters["P99Throughput"] = p99Throughput;
            state.counters["ThroughputStability"] = (maxThroughput - minThroughput) / medianThroughput;
        }
        
        throughputs.clear();
    }
    
    engine.stop();
    fixture.TearDown();
    state.SetItemsProcessed(state.iterations() * numOrders * 10);
    state.SetComplexityN(numOrders);
}

BENCHMARK(BM_ThroughputDistribution)
    ->Args({10000, 8})
    ->Args({10000, 16})
    ->Args({50000, 8})
    ->Args({50000, 16})
    ->Complexity(benchmark::oN);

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
