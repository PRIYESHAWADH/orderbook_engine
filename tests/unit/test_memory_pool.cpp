#include <gtest/gtest.h>
#include <benchmark/benchmark.h>
#include "memory/memory_pool.hpp"
#include "memory/object_pool.hpp"
#include <thread>
#include <chrono>
#include <random>
#include <algorithm>
#include <vector>
#include <set>

using namespace orderbook;

class MemoryPoolTest : public ::testing::Test {
protected:
    void SetUp() override {
        g_memory_pool_manager = new MemoryPoolManager();
        g_object_pool_manager = new ObjectPoolManager();
    }
    
    void TearDown() override {
        delete g_memory_pool_manager;
        delete g_object_pool_manager;
        g_memory_pool_manager = nullptr;
        g_object_pool_manager = nullptr;
    }
    
    // Helper methods
    void fillMemoryPool(FixedSizeMemoryPool& pool, size_t numBlocks) {
        std::vector<void*> blocks;
        blocks.reserve(numBlocks);
        
        for (size_t i = 0; i < numBlocks; ++i) {
            void* block = pool.allocate();
            ASSERT_NE(block, nullptr);
            blocks.push_back(block);
        }
        
        // Deallocate all blocks
        for (void* block : blocks) {
            pool.deallocate(block);
        }
    }
    
    void stressTestPool(FixedSizeMemoryPool& pool, size_t numIterations, size_t numThreads) {
        std::vector<std::thread> threads;
        std::atomic<size_t> totalAllocations{0};
        std::atomic<size_t> totalDeallocations{0};
        
        auto worker = [&](int threadId) {
            std::vector<void*> blocks;
            blocks.reserve(100);
            
            for (size_t i = 0; i < numIterations; ++i) {
                // Allocate some blocks
                size_t numToAllocate = (i % 10) + 1;
                for (size_t j = 0; j < numToAllocate; ++j) {
                    void* block = pool.allocate();
                    if (block) {
                        blocks.push_back(block);
                        totalAllocations++;
                    }
                }
                
                // Deallocate some blocks
                if (!blocks.empty()) {
                    size_t numToDeallocate = std::min((i % 5) + 1, blocks.size());
                    for (size_t j = 0; j < numToDeallocate; ++j) {
                        void* block = blocks.back();
                        blocks.pop_back();
                        pool.deallocate(block);
                        totalDeallocations++;
                    }
                }
                
                // Small delay to simulate real usage
                std::this_thread::sleep_for(std::chrono::microseconds(1));
            }
            
            // Deallocate remaining blocks
            for (void* block : blocks) {
                pool.deallocate(block);
                totalDeallocations++;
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
        
        EXPECT_EQ(totalAllocations.load(), totalDeallocations.load());
    }
};

// FixedSizeMemoryPool tests
TEST_F(MemoryPoolTest, BasicAllocationDeallocation) {
    FixedSizeMemoryPool pool(64, 100, false, 1024);
    
    // Allocate a block
    void* block1 = pool.allocate();
    ASSERT_NE(block1, nullptr);
    
    // Allocate another block
    void* block2 = pool.allocate();
    ASSERT_NE(block2, nullptr);
    ASSERT_NE(block1, block2);
    
    // Deallocate blocks
    pool.deallocate(block1);
    pool.deallocate(block2);
    
    // Verify stats
    auto stats = pool.get_stats();
    EXPECT_EQ(stats.total_allocations, 2);
    EXPECT_EQ(stats.total_deallocations, 2);
    EXPECT_EQ(stats.current_usage, 0);
}

TEST_F(MemoryPoolTest, PoolExpansion) {
    FixedSizeMemoryPool pool(64, 10, false, 1024);
    
    // Allocate more blocks than initial capacity
    std::vector<void*> blocks;
    for (size_t i = 0; i < 20; ++i) {
        void* block = pool.allocate();
        ASSERT_NE(block, nullptr);
        blocks.push_back(block);
    }
    
    // Verify pool expanded
    auto stats = pool.get_stats();
    EXPECT_EQ(stats.total_allocations, 20);
    EXPECT_EQ(stats.current_usage, 20);
    EXPECT_GT(stats.total_chunks, 1); // Should have created multiple chunks
    
    // Deallocate all blocks
    for (void* block : blocks) {
        pool.deallocate(block);
    }
    
    EXPECT_EQ(pool.get_stats().current_usage, 0);
}

TEST_F(MemoryPoolTest, HugePagesSupport) {
    // Test with huge pages enabled
    FixedSizeMemoryPool pool(64, 100, true, 1024 * 1024); // 1MB chunks
    
    void* block = pool.allocate();
    ASSERT_NE(block, nullptr);
    
    pool.deallocate(block);
    
    auto stats = pool.get_stats();
    EXPECT_EQ(stats.total_allocations, 1);
    EXPECT_EQ(stats.total_deallocations, 1);
    EXPECT_EQ(stats.use_huge_pages, true);
}

TEST_F(MemoryPoolTest, MemoryReuse) {
    FixedSizeMemoryPool pool(64, 100, false, 1024);
    
    // Allocate and deallocate blocks multiple times
    for (int iteration = 0; iteration < 5; ++iteration) {
        std::vector<void*> blocks;
        
        // Allocate blocks
        for (size_t i = 0; i < 10; ++i) {
            void* block = pool.allocate();
            ASSERT_NE(block, nullptr);
            blocks.push_back(block);
        }
        
        // Deallocate blocks
        for (void* block : blocks) {
            pool.deallocate(block);
        }
    }
    
    auto stats = pool.get_stats();
    EXPECT_EQ(stats.total_allocations, 50);
    EXPECT_EQ(stats.total_deallocations, 50);
    EXPECT_EQ(stats.current_usage, 0);
}

TEST_F(MemoryPoolTest, ThreadSafety) {
    FixedSizeMemoryPool pool(64, 1000, false, 1024);
    
    // Test with multiple threads
    stressTestPool(pool, 1000, 8);
    
    auto stats = pool.get_stats();
    EXPECT_EQ(stats.current_usage, 0);
    EXPECT_GT(stats.total_allocations, 0);
    EXPECT_EQ(stats.total_allocations, stats.total_deallocations);
}

TEST_F(MemoryPoolTest, PerformanceBenchmark) {
    FixedSizeMemoryPool pool(64, 10000, false, 1024);
    
    const size_t numOperations = 100000;
    std::vector<void*> blocks;
    blocks.reserve(numOperations);
    
    // Measure allocation performance
    auto start = std::chrono::high_resolution_clock::now();
    
    for (size_t i = 0; i < numOperations; ++i) {
        void* block = pool.allocate();
        ASSERT_NE(block, nullptr);
        blocks.push_back(block);
    }
    
    auto mid = std::chrono::high_resolution_clock::now();
    
    // Measure deallocation performance
    for (void* block : blocks) {
        pool.deallocate(block);
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    
    auto allocationTime = std::chrono::duration_cast<std::chrono::microseconds>(mid - start);
    auto deallocationTime = std::chrono::duration_cast<std::chrono::microseconds>(end - mid);
    
    double allocationsPerSecond = (numOperations * 1000000.0) / allocationTime.count();
    double deallocationsPerSecond = (numOperations * 1000000.0) / deallocationTime.count();
    
    EXPECT_GT(allocationsPerSecond, 1000000); // Expect at least 1M allocations/second
    EXPECT_GT(deallocationsPerSecond, 1000000); // Expect at least 1M deallocations/second
    
    std::cout << "Memory pool performance:" << std::endl;
    std::cout << "  Allocations: " << allocationsPerSecond << " ops/sec" << std::endl;
    std::cout << "  Deallocations: " << deallocationsPerSecond << " ops/sec" << std::endl;
}

// MemoryPoolManager tests
TEST_F(MemoryPoolTest, ManagerPoolCreation) {
    MemoryPoolManager manager;
    
    // Create pools for different sizes
    void* block64 = manager.allocate(64);
    void* block128 = manager.allocate(128);
    void* block256 = manager.allocate(256);
    
    ASSERT_NE(block64, nullptr);
    ASSERT_NE(block128, nullptr);
    ASSERT_NE(block256, nullptr);
    
    // Deallocate blocks
    manager.deallocate(block64);
    manager.deallocate(block128);
    manager.deallocate(block256);
    
    auto stats = manager.get_stats();
    EXPECT_GT(stats.total_pools, 0);
}

TEST_F(MemoryPoolTest, ManagerFallbackToSystem) {
    MemoryPoolManager manager;
    
    // Try to allocate a very large block that should fall back to system allocation
    void* largeBlock = manager.allocate(1024 * 1024 * 100); // 100MB
    
    if (largeBlock != nullptr) {
        manager.deallocate(largeBlock);
    }
    
    // This should not crash and should handle gracefully
    SUCCEED();
}

TEST_F(MemoryPoolTest, ManagerStatistics) {
    MemoryPoolManager manager;
    
    // Perform some allocations
    std::vector<void*> blocks;
    for (size_t i = 0; i < 100; ++i) {
        void* block = manager.allocate(64);
        if (block) {
            blocks.push_back(block);
        }
    }
    
    // Deallocate blocks
    for (void* block : blocks) {
        manager.deallocate(block);
    }
    
    auto stats = manager.get_stats();
    EXPECT_GT(stats.total_allocations, 0);
    EXPECT_GT(stats.total_deallocations, 0);
    EXPECT_GT(stats.total_pools, 0);
}

// ThreadLocalMemoryPool tests
TEST_F(MemoryPoolTest, ThreadLocalPool) {
    ThreadLocalMemoryPool threadPool(g_memory_pool_manager);
    
    // Allocate some blocks
    std::vector<void*> blocks;
    for (size_t i = 0; i < 10; ++i) {
        void* block = threadPool.allocate(64);
        ASSERT_NE(block, nullptr);
        blocks.push_back(block);
    }
    
    // Deallocate blocks
    for (void* block : blocks) {
        threadPool.deallocate(block);
    }
    
    // Verify thread pool stats
    auto stats = threadPool.get_stats();
    EXPECT_EQ(stats.total_allocations, 10);
    EXPECT_EQ(stats.total_deallocations, 10);
}

TEST_F(MemoryPoolTest, ThreadLocalPoolThreadSafety) {
    const size_t numThreads = 8;
    const size_t operationsPerThread = 1000;
    
    std::vector<std::thread> threads;
    std::atomic<size_t> totalAllocations{0};
    std::atomic<size_t> totalDeallocations{0};
    
    auto worker = [&](int threadId) {
        ThreadLocalMemoryPool threadPool(g_memory_pool_manager);
        std::vector<void*> blocks;
        
        for (size_t i = 0; i < operationsPerThread; ++i) {
            // Allocate some blocks
            size_t numToAllocate = (i % 5) + 1;
            for (size_t j = 0; j < numToAllocate; ++j) {
                void* block = threadPool.allocate(64);
                if (block) {
                    blocks.push_back(block);
                    totalAllocations++;
                }
            }
            
            // Deallocate some blocks
            if (!blocks.empty()) {
                size_t numToDeallocate = std::min((i % 3) + 1, blocks.size());
                for (size_t j = 0; j < numToDeallocate; ++j) {
                    void* block = blocks.back();
                    blocks.pop_back();
                    threadPool.deallocate(block);
                    totalDeallocations++;
                }
            }
        }
        
        // Deallocate remaining blocks
        for (void* block : blocks) {
            threadPool.deallocate(block);
            totalDeallocations++;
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
    
    EXPECT_EQ(totalAllocations.load(), totalDeallocations.load());
}

// ObjectPool tests
TEST_F(MemoryPoolTest, ObjectPoolBasic) {
    ObjectPoolConfig config;
    config.initial_capacity = 100;
    config.max_capacity = 1000;
    config.growth_factor = 2.0;
    
    ObjectPool<int> pool(config);
    
    // Allocate objects
    std::vector<int*> objects;
    for (size_t i = 0; i < 50; ++i) {
        int* obj = pool.allocate();
        ASSERT_NE(obj, nullptr);
        *obj = static_cast<int>(i);
        objects.push_back(obj);
    }
    
    // Deallocate objects
    for (int* obj : objects) {
        pool.deallocate(obj);
    }
    
    auto stats = pool.get_stats();
    EXPECT_EQ(stats.total_allocations, 50);
    EXPECT_EQ(stats.total_deallocations, 50);
    EXPECT_EQ(stats.current_usage, 0);
}

TEST_F(MemoryPoolTest, ObjectPoolConstruction) {
    ObjectPoolConfig config;
    config.initial_capacity = 100;
    
    ObjectPool<std::string> pool(config);
    
    // Construct objects with arguments
    std::string* str1 = pool.construct("Hello");
    std::string* str2 = pool.construct("World");
    
    ASSERT_NE(str1, nullptr);
    ASSERT_NE(str2, nullptr);
    EXPECT_EQ(*str1, "Hello");
    EXPECT_EQ(*str2, "World");
    
    // Deallocate objects
    pool.deallocate(str1);
    pool.deallocate(str2);
}

TEST_F(MemoryPoolTest, ObjectPoolManager) {
    ObjectPoolManager manager;
    
    // Allocate objects of different types
    int* intObj = allocate_object<int>();
    std::string* strObj = allocate_object<std::string>();
    double* doubleObj = allocate_object<double>();
    
    ASSERT_NE(intObj, nullptr);
    ASSERT_NE(strObj, nullptr);
    ASSERT_NE(doubleObj, nullptr);
    
    // Initialize objects
    *intObj = 42;
    *strObj = "Test";
    *doubleObj = 3.14;
    
    // Deallocate objects
    deallocate_object(intObj);
    deallocate_object(strObj);
    deallocate_object(doubleObj);
    
    auto stats = manager.get_stats();
    EXPECT_GT(stats.total_pools, 0);
}

// Global allocation functions tests
TEST_F(MemoryPoolTest, GlobalAllocationFunctions) {
    // Test global allocation functions
    void* block = allocate_memory(64);
    ASSERT_NE(block, nullptr);
    
    deallocate_memory(block);
    
    // Test object allocation
    int* obj = allocate_object<int>();
    ASSERT_NE(obj, nullptr);
    
    deallocate_object(obj);
}

// Stress tests
TEST_F(MemoryPoolTest, StressTestLargeScale) {
    const size_t numPools = 10;
    const size_t numBlocks = 10000;
    const size_t numThreads = 4;
    
    std::vector<std::unique_ptr<FixedSizeMemoryPool>> pools;
    pools.reserve(numPools);
    
    // Create pools
    for (size_t i = 0; i < numPools; ++i) {
        pools.emplace_back(new FixedSizeMemoryPool(64, 1000, false, 1024));
    }
    
    // Stress test each pool
    std::vector<std::thread> threads;
    
    auto worker = [&](int threadId) {
        for (size_t poolIdx = 0; poolIdx < numPools; ++poolIdx) {
            auto& pool = pools[poolIdx];
            stressTestPool(*pool, numBlocks, 1);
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
    
    // Verify all pools are empty
    for (auto& pool : pools) {
        EXPECT_EQ(pool->get_stats().current_usage, 0);
    }
}

TEST_F(MemoryPoolTest, StressTestMemoryFragmentation) {
    FixedSizeMemoryPool pool(64, 10000, false, 1024);
    
    const size_t numIterations = 1000;
    const size_t maxBlocks = 100;
    
    std::set<void*> activeBlocks;
    
    for (size_t iteration = 0; iteration < numIterations; ++iteration) {
        // Randomly allocate or deallocate
        if (activeBlocks.size() < maxBlocks && (activeBlocks.empty() || rand() % 2 == 0)) {
            // Allocate
            void* block = pool.allocate();
            if (block) {
                activeBlocks.insert(block);
            }
        } else if (!activeBlocks.empty()) {
            // Deallocate random block
            auto it = activeBlocks.begin();
            std::advance(it, rand() % activeBlocks.size());
            void* block = *it;
            activeBlocks.erase(it);
            pool.deallocate(block);
        }
    }
    
    // Deallocate remaining blocks
    for (void* block : activeBlocks) {
        pool.deallocate(block);
    }
    
    EXPECT_EQ(pool.get_stats().current_usage, 0);
}

// Benchmark tests
static void BM_MemoryPoolAllocation(benchmark::State& state) {
    FixedSizeMemoryPool pool(64, 10000, false, 1024);
    
    for (auto _ : state) {
        void* block = pool.allocate();
        if (block) {
            pool.deallocate(block);
        }
    }
    
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_MemoryPoolAllocation);

static void BM_MemoryPoolBatchAllocation(benchmark::State& state) {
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
    
    state.SetItemsProcessed(state.iterations() * batchSize);
    state.SetComplexityN(batchSize);
}

BENCHMARK(BM_MemoryPoolBatchAllocation)
    ->RangeMultiplier(2)
    ->Range(1, 1000)
    ->Complexity(benchmark::oN);

static void BM_ObjectPoolAllocation(benchmark::State& state) {
    ObjectPoolConfig config;
    config.initial_capacity = 10000;
    ObjectPool<int> pool(config);
    
    for (auto _ : state) {
        int* obj = pool.allocate();
        if (obj) {
            pool.deallocate(obj);
        }
    }
    
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_ObjectPoolAllocation);

static void BM_ObjectPoolConstruction(benchmark::State& state) {
    ObjectPoolConfig config;
    config.initial_capacity = 10000;
    ObjectPool<std::string> pool(config);
    
    for (auto _ : state) {
        std::string* obj = pool.construct("Benchmark string");
        if (obj) {
            pool.deallocate(obj);
        }
    }
    
    state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_ObjectPoolConstruction);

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
