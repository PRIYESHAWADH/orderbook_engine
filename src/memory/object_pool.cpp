#include "object_pool.hpp"
#include "../core/order.hpp"
#include <algorithm>
#include <stdexcept>

namespace orderbook {

// Global instances - declared in main.cpp
extern ObjectPoolManager* g_object_pool_manager;

// ObjectPoolManager private method implementation
void ObjectPoolManager::update_global_statistics() noexcept {
    std::lock_guard<std::mutex> lock(stats_mutex);
    
    global_stats = ObjectPoolStats{};
    
    std::lock_guard<std::mutex> pools_lock(pools_mutex);
    for (const auto& pool_info : pools) {
        if (pool_info.get_stats) {
            auto pool_stats = pool_info.get_stats(pool_info.pool.get());
            global_stats.total_objects += pool_stats.total_objects;
            global_stats.allocated_objects += pool_stats.allocated_objects;
            global_stats.free_objects += pool_stats.free_objects;
            global_stats.allocation_count += pool_stats.allocation_count;
            global_stats.deallocation_count += pool_stats.deallocation_count;
            global_stats.pool_count += pool_stats.pool_count;
        }
    }
}

// Non-template function implementations
bool initialize_object_pool_system() noexcept {
    try {
        g_object_pool_manager = new ObjectPoolManager();
        return g_object_pool_manager != nullptr;
    } catch (...) {
        return false;
    }
}

void shutdown_object_pool_system() noexcept {
    try {
        if (g_object_pool_manager) {
            delete g_object_pool_manager;
            g_object_pool_manager = nullptr;
        }
    } catch (...) {
        // Ignore errors during shutdown
    }
}

// Explicit template instantiations for common types
template class ObjectPool<int>;
template class ObjectPool<uint64_t>;
template class ObjectPool<std::string>;
template class ObjectPool<Order>;

} // namespace orderbook
