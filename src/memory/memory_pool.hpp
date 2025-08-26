#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include <memory>
#include <atomic>
#include <mutex>
#include <array>

namespace orderbook {

// Forward declarations
class MemoryPool;

// Memory pool statistics
struct MemoryPoolStats {
    size_t total_allocated;
    size_t total_reserved;
    size_t total_used;
    size_t total_free;
    size_t allocation_count;
    size_t deallocation_count;
    size_t pool_count;
    
    MemoryPoolStats() noexcept 
        : total_allocated(0)
        , total_reserved(0)
        , total_used(0)
        , total_free(0)
        , allocation_count(0)
        , deallocation_count(0)
        , pool_count(0) {}
};

// Memory pool configuration
struct MemoryPoolConfig {
    size_t initial_size;           // Initial pool size in bytes
    size_t max_size;               // Maximum pool size in bytes
    size_t growth_factor;          // Growth factor for pool expansion
    size_t alignment;              // Memory alignment requirement
    bool use_huge_pages;           // Whether to use huge pages
    size_t huge_page_size;         // Huge page size in bytes
    bool enable_statistics;        // Whether to enable statistics tracking
    
    MemoryPoolConfig() noexcept 
        : initial_size(1024 * 1024)    // 1MB default
        , max_size(1024 * 1024 * 1024) // 1GB default
        , growth_factor(2)              // Double size on growth
        , alignment(64)                 // Cache line alignment
        , use_huge_pages(false)
        , huge_page_size(2 * 1024 * 1024) // 2MB huge pages
        , enable_statistics(true) {}
};

// Memory block header for tracking
struct alignas(64) MemoryBlockHeader {
    size_t size;                   // Size of the block
    size_t alignment;              // Alignment of the block
    MemoryPool* pool;              // Pointer to owning pool
    MemoryBlockHeader* next;       // Next block in free list
    std::atomic<uint32_t> ref_count; // Reference count for safety
    
    MemoryBlockHeader() noexcept 
        : size(0)
        , alignment(0)
        , pool(nullptr)
        , next(nullptr)
        , ref_count(0) {}
};

// Memory pool for a specific block size
class FixedSizeMemoryPool {
public:
    explicit FixedSizeMemoryPool(size_t block_size, size_t initial_blocks, 
                                const MemoryPoolConfig& config = MemoryPoolConfig{});
    ~FixedSizeMemoryPool();
    
    // Disable copy constructor and assignment
    FixedSizeMemoryPool(const FixedSizeMemoryPool&) = delete;
    FixedSizeMemoryPool& operator=(const FixedSizeMemoryPool&) = delete;
    
    // Core operations
    void* allocate() noexcept;
    void deallocate(void* ptr) noexcept;
    
    // Memory management
    bool expand(size_t additional_blocks) noexcept;
    void shrink(size_t blocks_to_remove) noexcept;
    void clear() noexcept;
    
    // Information
    size_t get_block_size() const noexcept { return block_size; }
    size_t get_total_blocks() const noexcept { return total_blocks; }
    size_t get_free_blocks() const noexcept { return free_blocks; }
    size_t get_used_blocks() const noexcept { return total_blocks - free_blocks; }
    bool is_empty() const noexcept { return free_blocks == total_blocks; }
    bool is_full() const noexcept { return free_blocks == 0; }
    
    // Statistics
    MemoryPoolStats get_statistics() const noexcept;
    
private:
    // Configuration
    size_t block_size;
    MemoryPoolConfig config;
    
    // Memory management
    std::vector<std::unique_ptr<uint8_t[]>> memory_chunks;
    MemoryBlockHeader* free_list_head;
    size_t total_blocks;
    size_t free_blocks;
    
    // Statistics
    mutable std::mutex stats_mutex;
    MemoryPoolStats stats;
    
    // Helper methods
    bool initialize_memory_chunk(size_t blocks) noexcept;
    MemoryBlockHeader* get_free_block() noexcept;
    void return_block_to_free_list(MemoryBlockHeader* block) noexcept;
    void update_statistics_after_allocation() noexcept;
    void update_statistics_after_deallocation() noexcept;
    
    // Memory alignment helpers
    size_t calculate_aligned_size(size_t size, size_t alignment) const noexcept;
    void* align_pointer(void* ptr, size_t alignment) const noexcept;
    bool is_aligned(const void* ptr, size_t alignment) const noexcept;
};

// Main memory pool manager
class MemoryPoolManager {
public:
    explicit MemoryPoolManager(const MemoryPoolConfig& config = MemoryPoolConfig{});
    ~MemoryPoolManager() = default;
    
    // Core operations
    void* allocate(size_t size) noexcept;
    void deallocate(void* ptr) noexcept;
    
    // Memory pool management
    FixedSizeMemoryPool* get_or_create_pool(size_t block_size) noexcept;
    FixedSizeMemoryPool* get_pool(size_t block_size) const noexcept;
    bool remove_pool(size_t block_size) noexcept;
    
    // Configuration
    void set_config(const MemoryPoolConfig& config) noexcept;
    MemoryPoolConfig get_config() const noexcept { return config; }
    
    // Statistics
    MemoryPoolStats get_global_statistics() const noexcept;
    std::vector<size_t> get_pool_block_sizes() const noexcept;
    
    // Memory management
    void clear_all_pools() noexcept;
    bool is_empty() const noexcept;
    
private:
    // Configuration
    MemoryPoolConfig config;
    
    // Pool storage
    mutable std::mutex pools_mutex;
    std::vector<std::unique_ptr<FixedSizeMemoryPool>> pools;
    std::vector<size_t> pool_block_sizes;
    
    // Helper methods
    size_t find_best_pool_size(size_t requested_size) const noexcept;
    bool should_create_new_pool(size_t block_size) const noexcept;
    void update_global_statistics() noexcept;
    
    // Statistics
    mutable std::mutex stats_mutex;
    MemoryPoolStats global_stats;
};

// Thread-local memory pool for high-performance allocation
class ThreadLocalMemoryPool {
public:
    explicit ThreadLocalMemoryPool(MemoryPoolManager* manager = nullptr);
    ~ThreadLocalMemoryPool();
    
    // Core operations
    void* allocate(size_t size) noexcept;
    void deallocate(void* ptr) noexcept;
    
    // Pool management
    void set_manager(MemoryPoolManager* manager) noexcept;
    MemoryPoolManager* get_manager() const noexcept { return manager; }
    
    // Statistics
    MemoryPoolStats get_local_statistics() const noexcept;
    
private:
    MemoryPoolManager* manager;
    MemoryPoolStats local_stats;
    
    // Thread-local cache for small allocations
    static constexpr size_t MAX_CACHED_SIZE = 1024;
    static constexpr size_t CACHE_SIZE = 16;
    
    struct CachedBlock {
        void* ptr;
        size_t size;
        bool in_use;
        
        CachedBlock() noexcept : ptr(nullptr), size(0), in_use(false) {}
    };
    
    std::array<CachedBlock, CACHE_SIZE> block_cache;
    
    // Helper methods
    void* get_cached_block(size_t size) noexcept;
    void return_cached_block(void* ptr, size_t size) noexcept;
    void clear_cache() noexcept;
};

// Global memory pool instance
extern MemoryPoolManager* g_memory_pool_manager;

// Global allocation functions
void* allocate_memory(size_t size) noexcept;
void deallocate_memory(void* ptr) noexcept;

// Thread-local allocation functions
void* allocate_thread_local(size_t size) noexcept;
void deallocate_thread_local(void* ptr) noexcept;

// Memory pool utilities
size_t get_memory_pool_block_size(size_t requested_size) noexcept;
bool is_memory_pool_allocation(const void* ptr) noexcept;
void print_memory_pool_statistics() noexcept;

} // namespace orderbook
