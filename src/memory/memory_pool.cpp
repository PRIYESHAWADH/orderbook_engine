#include "memory_pool.hpp"
#include <iostream>
#include <cassert>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace orderbook {

// FixedSizeMemoryPool implementation

FixedSizeMemoryPool::FixedSizeMemoryPool(size_t block_size, size_t initial_blocks, 
                                         const MemoryPoolConfig& config)
    : block_size(block_size)
    , config(config)
    , free_list_head(nullptr)
    , total_blocks(0)
    , free_blocks(0)
    , stats() {
    
    // Expand to initial capacity
    if (initial_blocks > 0) {
        expand(initial_blocks);
    }
}

FixedSizeMemoryPool::~FixedSizeMemoryPool() {
    clear();
}

void* FixedSizeMemoryPool::allocate() noexcept {
    std::lock_guard<std::mutex> lock(stats_mutex);
    
    if (free_blocks == 0) {
        // Try to expand the pool
        if (!expand(1)) {
            return nullptr;
        }
    }
    
    MemoryBlockHeader* block = get_free_block();
    if (!block) {
        return nullptr;
    }
    
    // Update statistics
    free_blocks--;
    
    return reinterpret_cast<void*>(block + 1);
}

void FixedSizeMemoryPool::deallocate(void* ptr) noexcept {
    if (!ptr) return;
    
    std::lock_guard<std::mutex> lock(stats_mutex);
    
    MemoryBlockHeader* block = reinterpret_cast<MemoryBlockHeader*>(ptr) - 1;
    
    // Validate block
    if (block->size != block_size) {
        return; // Invalid pointer
    }
    
    // Return block to free list
    return_block_to_free_list(block);
    
    // Update statistics
    free_blocks++;
}

bool FixedSizeMemoryPool::expand(size_t additional_blocks) noexcept {
    if (total_blocks + additional_blocks > config.max_size / block_size) {
        return false;
    }
    
    if (!initialize_memory_chunk(additional_blocks)) {
        return false;
    }
    
    total_blocks += additional_blocks;
    free_blocks += additional_blocks;
    
    return true;
}

void FixedSizeMemoryPool::shrink(size_t blocks_to_remove) noexcept {
    if (blocks_to_remove == 0 || blocks_to_remove > total_blocks) {
        return;
    }
    
    // For simplicity, we'll just clear and reinitialize
    // In a production implementation, you'd want more sophisticated shrinking
    clear();
    expand(total_blocks - blocks_to_remove);
}

void FixedSizeMemoryPool::clear() noexcept {
    // Clear memory chunks
    memory_chunks.clear();
    
    // Reset counters
    total_blocks = 0;
    free_blocks = 0;
    free_list_head = nullptr;
}

MemoryPoolStats FixedSizeMemoryPool::get_statistics() const noexcept {
    std::lock_guard<std::mutex> lock(stats_mutex);
    MemoryPoolStats stats;
    stats.total_allocated = (total_blocks - free_blocks) * block_size;
    stats.total_reserved = total_blocks * block_size;
    stats.total_used = (total_blocks - free_blocks) * block_size;
    stats.total_free = free_blocks * block_size;
    stats.allocation_count = 0; // Would need to track this
    stats.deallocation_count = 0; // Would need to track this
    stats.pool_count = 1;
    return stats;
}

bool FixedSizeMemoryPool::initialize_memory_chunk(size_t blocks) noexcept {
    size_t total_size = blocks * (block_size + sizeof(MemoryBlockHeader));
    size_t aligned_size = calculate_aligned_size(total_size, config.alignment);
    
    // Allocate memory
    uint8_t* chunk = nullptr;
    
#ifdef _WIN32
    if (config.use_huge_pages) {
        chunk = static_cast<uint8_t*>(VirtualAlloc(nullptr, aligned_size, 
                                                  MEM_COMMIT | MEM_RESERVE | MEM_LARGE_PAGES, 
                                                  PAGE_READWRITE));
    } else {
        chunk = static_cast<uint8_t*>(VirtualAlloc(nullptr, aligned_size, 
                                                  MEM_COMMIT | MEM_RESERVE, 
                                                  PAGE_READWRITE));
    }
#else
    if (config.use_huge_pages) {
        chunk = static_cast<uint8_t*>(mmap(nullptr, aligned_size, 
                                          PROT_READ | PROT_WRITE, 
                                          MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB, -1, 0));
    } else {
        chunk = static_cast<uint8_t*>(mmap(nullptr, aligned_size, 
                                          PROT_READ | PROT_WRITE, 
                                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    }
#endif
    
    if (!chunk) {
        return false;
    }
    
    // Store chunk
    memory_chunks.emplace_back(chunk);
    
    // Initialize blocks
    uint8_t* current = chunk;
    MemoryBlockHeader* prev_block = nullptr;
    
    for (size_t i = 0; i < blocks; ++i) {
        MemoryBlockHeader* header = reinterpret_cast<MemoryBlockHeader*>(current);
        header->size = block_size;
        header->alignment = config.alignment;
        header->pool = nullptr; // FixedSizeMemoryPool doesn't inherit from MemoryPool
        header->next = nullptr;
        header->ref_count = 0;
        
        // Add to free list
        if (prev_block) {
            prev_block->next = header;
        } else if (free_list_head == nullptr) {
            free_list_head = header;
        }
        
        prev_block = header;
        current += sizeof(MemoryBlockHeader) + block_size;
    }
    
    return true;
}

MemoryBlockHeader* FixedSizeMemoryPool::get_free_block() noexcept {
    if (!free_list_head) {
        return nullptr;
    }
    
    MemoryBlockHeader* block = free_list_head;
    free_list_head = block->next;
    block->next = nullptr;
    
    return block;
}

void FixedSizeMemoryPool::return_block_to_free_list(MemoryBlockHeader* block) noexcept {
    block->next = free_list_head;
    free_list_head = block;
}

size_t FixedSizeMemoryPool::calculate_aligned_size(size_t size, size_t alignment) const noexcept {
    return (size + alignment - 1) & ~(alignment - 1);
}

void* FixedSizeMemoryPool::align_pointer(void* ptr, size_t alignment) const noexcept {
    uintptr_t addr = reinterpret_cast<uintptr_t>(ptr);
    size_t aligned_addr = (addr + alignment - 1) & ~(alignment - 1);
    return reinterpret_cast<void*>(aligned_addr);
}

bool FixedSizeMemoryPool::is_aligned(const void* ptr, size_t alignment) const noexcept {
    uintptr_t addr = reinterpret_cast<uintptr_t>(ptr);
    return (addr & (alignment - 1)) == 0;
}

// MemoryPoolManager implementation

MemoryPoolManager::MemoryPoolManager(const MemoryPoolConfig& config)
    : config(config) {
    // Initialize pools
}

void* MemoryPoolManager::allocate(size_t size) noexcept {
    if (size == 0) return nullptr;
    
    // Find or create appropriate pool
    FixedSizeMemoryPool* pool = get_or_create_pool(size);
    if (!pool) {
        return nullptr;
    }
    
    return pool->allocate();
}

void MemoryPoolManager::deallocate(void* ptr) noexcept {
    if (!ptr) return;
    
    // Find the pool that owns this pointer
    // This is a simplified implementation
    // In production, you'd want a more sophisticated pointer tracking system
}

FixedSizeMemoryPool* MemoryPoolManager::get_or_create_pool(size_t block_size) noexcept {
    // First try to find existing pool
    FixedSizeMemoryPool* pool = get_pool(block_size);
    if (pool) {
        return pool;
    }
    
    // Create new pool
    try {
        auto new_pool = std::make_unique<FixedSizeMemoryPool>(
            block_size, 
            config.initial_size / block_size, 
            config
        );
        
        pool = new_pool.get();
        
        std::lock_guard<std::mutex> lock(pools_mutex);
        pools.push_back(std::move(new_pool));
        pool_block_sizes.push_back(block_size);
        
        return pool;
    } catch (...) {
        return nullptr;
    }
}

FixedSizeMemoryPool* MemoryPoolManager::get_pool(size_t block_size) const noexcept {
    std::lock_guard<std::mutex> lock(pools_mutex);
    
    for (size_t i = 0; i < pools.size(); ++i) {
        if (pool_block_sizes[i] == block_size) {
            return pools[i].get();
        }
    }
    
    return nullptr;
}

bool MemoryPoolManager::remove_pool(size_t block_size) noexcept {
    std::lock_guard<std::mutex> lock(pools_mutex);
    
    for (size_t i = 0; i < pools.size(); ++i) {
        if (pool_block_sizes[i] == block_size) {
            pools.erase(pools.begin() + i);
            pool_block_sizes.erase(pool_block_sizes.begin() + i);
            return true;
        }
    }
    
    return false;
}

void MemoryPoolManager::set_config(const MemoryPoolConfig& new_config) noexcept {
    config = new_config;
}

MemoryPoolStats MemoryPoolManager::get_global_statistics() const noexcept {
    std::lock_guard<std::mutex> lock(stats_mutex);
    return global_stats;
}

std::vector<size_t> MemoryPoolManager::get_pool_block_sizes() const noexcept {
    std::lock_guard<std::mutex> lock(pools_mutex);
    return pool_block_sizes;
}

void MemoryPoolManager::clear_all_pools() noexcept {
    std::lock_guard<std::mutex> lock(pools_mutex);
    pools.clear();
    pool_block_sizes.clear();
}

bool MemoryPoolManager::is_empty() const noexcept {
    std::lock_guard<std::mutex> lock(pools_mutex);
    return pools.empty();
}

size_t MemoryPoolManager::find_best_pool_size(size_t requested_size) const noexcept {
    std::lock_guard<std::mutex> lock(pools_mutex);
    
    size_t best_size = 0;
    size_t best_waste = SIZE_MAX;
    
    for (size_t size : pool_block_sizes) {
        if (size >= requested_size) {
            size_t waste = size - requested_size;
            if (waste < best_waste) {
                best_waste = waste;
                best_size = size;
            }
        }
    }
    
    return best_size;
}

bool MemoryPoolManager::should_create_new_pool(size_t block_size) const noexcept {
    // Simple heuristic: create if no suitable pool exists
    return find_best_pool_size(block_size) == 0;
}

void MemoryPoolManager::update_global_statistics() noexcept {
    std::lock_guard<std::mutex> lock(stats_mutex);
    
    global_stats = MemoryPoolStats{};
    
    std::lock_guard<std::mutex> pools_lock(pools_mutex);
    for (const auto& pool : pools) {
        auto pool_stats = pool->get_statistics();
        global_stats.total_allocated += pool_stats.total_allocated;
        global_stats.total_reserved += pool_stats.total_reserved;
        global_stats.total_used += pool_stats.total_used;
        global_stats.total_free += pool_stats.total_free;
        global_stats.allocation_count += pool_stats.allocation_count;
        global_stats.deallocation_count += pool_stats.deallocation_count;
        global_stats.pool_count += pool_stats.pool_count;
    }
}

// Global instances - declared in main.cpp
extern MemoryPoolManager* g_memory_pool_manager;

// Global allocation functions
void* allocate_memory(size_t size) noexcept {
    if (g_memory_pool_manager) {
        return g_memory_pool_manager->allocate(size);
    }
    return nullptr;
}

void deallocate_memory(void* ptr) noexcept {
    if (g_memory_pool_manager) {
        g_memory_pool_manager->deallocate(ptr);
    }
}

// Thread-local allocation functions
void* allocate_thread_local(size_t size) noexcept {
    // Simplified implementation
    return allocate_memory(size);
}

void deallocate_thread_local(void* ptr) noexcept {
    // Simplified implementation
    deallocate_memory(ptr);
}

} // namespace orderbook
