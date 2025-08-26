#pragma once

#include "memory_pool.hpp"
#include <cstddef>
#include <cstdint>
#include <atomic>
#include <mutex>
#include <vector>
#include <memory>
#include <type_traits>
#include <functional>

namespace orderbook {

// Forward declarations
template<typename T> class ObjectPool;

// Object pool statistics
struct ObjectPoolStats {
    size_t total_objects;
    size_t allocated_objects;
    size_t free_objects;
    size_t allocation_count;
    size_t deallocation_count;
    size_t pool_count;
    
    ObjectPoolStats() noexcept 
        : total_objects(0)
        , allocated_objects(0)
        , free_objects(0)
        , allocation_count(0)
        , deallocation_count(0)
        , pool_count(0) {}
};

// Object pool configuration
struct ObjectPoolConfig {
    size_t initial_capacity;        // Initial number of objects
    size_t max_capacity;            // Maximum number of objects
    size_t growth_factor;           // Growth factor for expansion
    bool enable_statistics;         // Whether to enable statistics tracking
    bool enable_validation;         // Whether to enable object validation
    bool enable_cleanup;            // Whether to enable object cleanup on return
    
    ObjectPoolConfig() noexcept 
        : initial_capacity(100)
        , max_capacity(10000)
        , growth_factor(2)
        , enable_statistics(true)
        , enable_validation(true)
        , enable_cleanup(true) {}
};

// Object pool node for free list management
template<typename T>
struct alignas(64) ObjectPoolNode {
    T* object;                      // Pointer to the object
    ObjectPoolNode<T>* next;        // Next node in free list
    std::atomic<uint32_t> ref_count; // Reference count for safety
    
    ObjectPoolNode() noexcept 
        : object(nullptr)
        , next(nullptr)
        , ref_count(0) {}
        
    ObjectPoolNode(T* obj) noexcept 
        : object(obj)
        , next(nullptr)
        , ref_count(0) {}
};

// Object pool for type T
template<typename T>
class ObjectPool {
    static_assert(std::is_default_constructible_v<T>, "T must be default constructible");
    static_assert(std::is_destructible_v<T>, "T must be destructible");
    
public:
    using ObjectType = T;
    using NodeType = ObjectPoolNode<T>;
    using Allocator = std::allocator<T>;
    using NodeAllocator = std::allocator<NodeType>;
    
    // Constructor and destructor
    explicit ObjectPool(const ObjectPoolConfig& config = ObjectPoolConfig{});
    ~ObjectPool();
    
    // Disable copy constructor and assignment
    ObjectPool(const ObjectPool&) = delete;
    ObjectPool& operator=(const ObjectPool&) = delete;
    
    // Core operations
    T* allocate() noexcept;
    void deallocate(T* obj) noexcept;
    
    // Object management
    template<typename... Args>
    T* construct(Args&&... args) noexcept;
    void destroy(T* obj) noexcept;
    
    // Pool management
    bool expand(size_t additional_capacity) noexcept;
    void shrink(size_t capacity_to_remove) noexcept;
    void clear() noexcept;
    
    // Information
    size_t get_capacity() const noexcept { return total_capacity; }
    size_t get_allocated_count() const noexcept { return allocated_count; }
    size_t get_free_count() const noexcept { return free_count; }
    bool is_empty() const noexcept { return allocated_count == 0; }
    bool is_full() const noexcept { return free_count == 0; }
    
    // Statistics
    ObjectPoolStats get_statistics() const noexcept;
    
    // Configuration
    void set_config(const ObjectPoolConfig& new_config) noexcept;
    ObjectPoolConfig get_config() const noexcept { return config; }
    
    // Customization
    using ObjectConstructor = std::function<T*()>;
    using ObjectDestructor = std::function<void(T*)>;
    using ObjectValidator = std::function<bool(const T*)>;
    
    void set_object_constructor(ObjectConstructor constructor) noexcept;
    void set_object_destructor(ObjectDestructor destructor) noexcept;
    void set_object_validator(ObjectValidator validator) noexcept;
    
private:
    // Configuration
    ObjectPoolConfig config;
    
    // Memory management
    std::vector<std::unique_ptr<T[]>> object_arrays;
    std::vector<std::unique_ptr<NodeType[]>> node_arrays;
    NodeType* free_list_head;
    
    // Capacity tracking
    size_t total_capacity;
    size_t allocated_count;
    size_t free_count;
    
    // Customization
    ObjectConstructor object_constructor;
    ObjectDestructor object_destructor;
    ObjectValidator object_validator;
    
    // Statistics
    mutable std::mutex stats_mutex;
    ObjectPoolStats stats;
    
    // Helper methods
    bool initialize_capacity(size_t capacity) noexcept;
    NodeType* get_free_node() noexcept;
    void return_node_to_free_list(NodeType* node) noexcept;
    T* create_object() noexcept;
    void destroy_object(T* obj) noexcept;
    bool validate_object(const T* obj) const noexcept;
    
    // Statistics helpers
    void update_statistics_after_allocation() noexcept;
    void update_statistics_after_deallocation() noexcept;
    
    // Memory management helpers
    size_t calculate_array_size(size_t capacity) const noexcept;
    void cleanup_object_arrays() noexcept;
};

// Object pool manager for multiple types
class ObjectPoolManager {
public:
    ObjectPoolManager() = default;
    ~ObjectPoolManager() = default;
    
    // Object pool management
    template<typename T>
    ObjectPool<T>* get_or_create_pool(const ObjectPoolConfig& config = ObjectPoolConfig{}) noexcept;
    
    template<typename T>
    ObjectPool<T>* get_pool() const noexcept;
    
    template<typename T>
    bool remove_pool() noexcept;
    
    // Global operations
    template<typename T>
    T* allocate_object() noexcept;
    
    template<typename T>
    void deallocate_object(T* obj) noexcept;
    
    // Statistics
    ObjectPoolStats get_global_statistics() const noexcept;
    std::vector<std::string> get_pool_types() const noexcept;
    
    // Memory management
    void clear_all_pools() noexcept;
    bool is_empty() const noexcept;
    
private:
    // Pool storage (type-erased)
    struct PoolInfo {
        std::string type_name;
        std::unique_ptr<void, std::function<void(void*)>> pool;
        std::function<ObjectPoolStats(void*)> get_stats;
        
        template<typename T>
        PoolInfo(ObjectPool<T>* p) 
            : type_name(typeid(T).name())
            , pool(p, [](void* ptr) { delete static_cast<ObjectPool<T>*>(ptr); })
            , get_stats([](void* ptr) { return static_cast<ObjectPool<T>*>(ptr)->get_statistics(); }) {}
    };
    
    mutable std::mutex pools_mutex;
    std::vector<PoolInfo> pools;
    
    // Helper methods
    template<typename T>
    ObjectPool<T>* find_pool() const noexcept;
    
    void update_global_statistics() noexcept;
    
    // Statistics
    mutable std::mutex stats_mutex;
    ObjectPoolStats global_stats;
};

// Global object pool instance
extern ObjectPoolManager* g_object_pool_manager;

// Global allocation functions
template<typename T>
T* allocate_object() noexcept;

template<typename T>
void deallocate_object(T* obj) noexcept;

// Object pool utilities
template<typename T>
ObjectPool<T>* get_object_pool() noexcept;

template<typename T>
bool is_object_pool_allocation(const T* obj) noexcept;

void print_object_pool_statistics() noexcept;

// Implementation of template methods

template<typename T>
ObjectPool<T>::ObjectPool(const ObjectPoolConfig& config)
    : config(config)
    , free_list_head(nullptr)
    , total_capacity(0)
    , allocated_count(0)
    , free_count(0) {
    
    // Initialize statistics
    stats = ObjectPoolStats{};
    stats.pool_count = 1;
    
    // Initialize capacity
    if (!expand(config.initial_capacity)) {
        throw std::runtime_error("Failed to initialize object pool");
    }
}

template<typename T>
ObjectPool<T>::~ObjectPool() {
    clear();
}

template<typename T>
T* ObjectPool<T>::allocate() noexcept {
    NodeType* node = get_free_node();
    if (!node) {
        // Try to expand the pool
        if (!expand(1)) {
            return nullptr; // Out of memory
        }
        node = get_free_node();
        if (!node) {
            return nullptr; // Still no nodes available
        }
    }
    
    // Mark node as allocated
    node->ref_count.store(1, std::memory_order_relaxed);
    
    // Create or get object
    T* obj = node->object;
    if (!obj) {
        obj = create_object();
        if (!obj) {
            return_node_to_free_list(node);
            return nullptr;
        }
        node->object = obj;
    }
    
    // Update statistics
    update_statistics_after_allocation();
    
    return obj;
}

template<typename T>
void ObjectPool<T>::deallocate(T* obj) noexcept {
    if (!obj) return;
    
    // Find the node that owns this object
    // This is a simplified implementation - in reality you'd need better tracking
    for (const auto& node_array : node_arrays) {
        for (size_t i = 0; i < total_capacity; ++i) {
            NodeType* node = &node_array[i];
            if (node->object == obj) {
                // Check reference count
                uint32_t ref_count = node->ref_count.fetch_sub(1, std::memory_order_relaxed);
                if (ref_count > 1) {
                    return; // Still referenced
                }
                
                // Destroy object if cleanup is enabled
                if (config.enable_cleanup) {
                    destroy_object(obj);
                }
                
                // Reset node
                node->object = nullptr;
                
                // Return to free list
                return_node_to_free_list(node);
                
                // Update statistics
                update_statistics_after_deallocation();
                
                return;
            }
        }
    }
    
    // Object not found in pool, use default deallocator
    if (object_destructor) {
        object_destructor(obj);
    } else {
        delete obj;
    }
}

template<typename T>
template<typename... Args>
T* ObjectPool<T>::construct(Args&&... args) noexcept {
    T* obj = allocate();
    if (!obj) return nullptr;
    
    try {
        new(obj) T(std::forward<Args>(args)...);
        return obj;
    } catch (...) {
        deallocate(obj);
        return nullptr;
    }
}

template<typename T>
void ObjectPool<T>::destroy(T* obj) noexcept {
    if (!obj) return;
    
    if (object_destructor) {
        object_destructor(obj);
    } else {
        obj->~T();
    }
}

template<typename T>
bool ObjectPool<T>::expand(size_t additional_capacity) noexcept {
    if (additional_capacity == 0) return true;
    
    // Check if expansion would exceed max capacity
    size_t new_total = total_capacity + additional_capacity;
    if (new_total > config.max_capacity) {
        return false;
    }
    
    // Initialize new capacity
    if (!initialize_capacity(additional_capacity)) {
        return false;
    }
    
    total_capacity += additional_capacity;
    free_count += additional_capacity;
    
    // Update statistics
    {
        std::lock_guard<std::mutex> lock(stats_mutex);
        stats.total_objects += additional_capacity;
        stats.free_objects += additional_capacity;
    }
    
    return true;
}

template<typename T>
void ObjectPool<T>::shrink(size_t capacity_to_remove) noexcept {
    if (capacity_to_remove == 0 || capacity_to_remove > total_capacity) return;
    
    // This is a simplified implementation
    // In a real system, you'd need to carefully manage which objects to remove
    
    size_t new_total = total_capacity - capacity_to_remove;
    if (new_total < allocated_count) {
        return; // Can't shrink below allocated objects
    }
    
    total_capacity = new_total;
    free_count = std::min(free_count, total_capacity - allocated_count);
    
    // Update statistics
    {
        std::lock_guard<std::mutex> lock(stats_mutex);
        stats.total_objects = total_capacity;
        stats.free_objects = free_count;
    }
}

template<typename T>
void ObjectPool<T>::clear() noexcept {
    // Clear all object arrays
    object_arrays.clear();
    node_arrays.clear();
    
    // Reset counters
    total_capacity = 0;
    allocated_count = 0;
    free_count = 0;
    free_list_head = nullptr;
    
    // Reset statistics
    {
        std::lock_guard<std::mutex> lock(stats_mutex);
        stats = ObjectPoolStats{};
        stats.pool_count = 1;
    }
}

template<typename T>
ObjectPoolStats ObjectPool<T>::get_statistics() const noexcept {
    std::lock_guard<std::mutex> lock(stats_mutex);
    return stats;
}

template<typename T>
void ObjectPool<T>::set_config(const ObjectPoolConfig& new_config) noexcept {
    config = new_config;
}

template<typename T>
void ObjectPool<T>::set_object_constructor(ObjectConstructor constructor) noexcept {
    object_constructor = std::move(constructor);
}

template<typename T>
void ObjectPool<T>::set_object_destructor(ObjectDestructor destructor) noexcept {
    object_destructor = std::move(destructor);
}

template<typename T>
void ObjectPool<T>::set_object_validator(ObjectValidator validator) noexcept {
    object_validator = std::move(validator);
}

// Private helper methods

template<typename T>
bool ObjectPool<T>::initialize_capacity(size_t capacity) noexcept {
    try {
        // Calculate array sizes
        size_t array_size = calculate_array_size(capacity);
        
        // Allocate object array
        auto object_array = std::make_unique<T[]>(array_size);
        if (!object_array) return false;
        
        // Allocate node array
        auto node_array = std::make_unique<NodeType[]>(array_size);
        if (!node_array) return false;
        
        // Initialize nodes and link them
        NodeType* prev_node = nullptr;
        for (size_t i = 0; i < array_size; ++i) {
            NodeType* node = &node_array[i];
            node->object = nullptr;
            node->next = nullptr;
            node->ref_count.store(0, std::memory_order_relaxed);
            
            // Link to free list
            if (prev_node) {
                prev_node->next = node;
            } else if (free_list_head == nullptr) {
                free_list_head = node;
            }
            
            prev_node = node;
        }
        
        // Store arrays
        object_arrays.push_back(std::move(object_array));
        node_arrays.push_back(std::move(node_array));
        
        return true;
        
    } catch (...) {
        return false;
    }
}

template<typename T>
typename ObjectPool<T>::NodeType* ObjectPool<T>::get_free_node() noexcept {
    if (!free_list_head) return nullptr;
    
    NodeType* node = free_list_head;
    free_list_head = node->next;
    node->next = nullptr;
    
    return node;
}

template<typename T>
void ObjectPool<T>::return_node_to_free_list(NodeType* node) noexcept {
    if (!node) return;
    
    // Reset node
    node->ref_count.store(0, std::memory_order_relaxed);
    
    // Add to front of free list (LIFO for better cache locality)
    node->next = free_list_head;
    free_list_head = node;
}

template<typename T>
T* ObjectPool<T>::create_object() noexcept {
    if (object_constructor) {
        return object_constructor();
    }
    
    try {
        return new T();
    } catch (...) {
        return nullptr;
    }
}

template<typename T>
void ObjectPool<T>::destroy_object(T* obj) noexcept {
    if (!obj) return;
    
    if (object_destructor) {
        object_destructor(obj);
    } else {
        delete obj;
    }
}

template<typename T>
bool ObjectPool<T>::validate_object(const T* obj) const noexcept {
    if (!obj) return false;
    
    if (object_validator) {
        return object_validator(obj);
    }
    
    return true;
}

template<typename T>
void ObjectPool<T>::update_statistics_after_allocation() noexcept {
    std::lock_guard<std::mutex> lock(stats_mutex);
    stats.allocated_objects++;
    stats.free_objects--;
    stats.allocation_count++;
}

template<typename T>
void ObjectPool<T>::update_statistics_after_deallocation() noexcept {
    std::lock_guard<std::mutex> lock(stats_mutex);
    stats.allocated_objects--;
    stats.free_objects++;
    stats.deallocation_count++;
}

template<typename T>
size_t ObjectPool<T>::calculate_array_size(size_t capacity) const noexcept {
    // Simple power-of-2 growth
    size_t size = 1;
    while (size < capacity) {
        size <<= 1;
    }
    return size;
}

template<typename T>
void ObjectPool<T>::cleanup_object_arrays() noexcept {
    // This would clean up unused object arrays
    // Implementation depends on specific requirements
}

// ObjectPoolManager template methods

template<typename T>
ObjectPool<T>* ObjectPoolManager::get_or_create_pool(const ObjectPoolConfig& config) noexcept {
    std::lock_guard<std::mutex> lock(pools_mutex);
    
    // Look for existing pool
    ObjectPool<T>* existing = find_pool<T>();
    if (existing) {
        return existing;
    }
    
    // Create new pool
    try {
        auto pool = new ObjectPool<T>(config);
        if (!pool) {
            return nullptr;
        }
        
        // Create PoolInfo
        pools.emplace_back(pool);
        
        // Don't update global statistics here to avoid deadlock
        // Statistics will be updated when needed
        
        return pool;
    } catch (const std::exception& e) {
        // Log the exception if possible
        return nullptr;
    } catch (...) {
        return nullptr;
    }
}

template<typename T>
ObjectPool<T>* ObjectPoolManager::get_pool() const noexcept {
    return find_pool<T>();
}

template<typename T>
bool ObjectPoolManager::remove_pool() noexcept {
    std::lock_guard<std::mutex> lock(pools_mutex);
    
    for (auto it = pools.begin(); it != pools.end(); ++it) {
        if (it->type_name == typeid(T).name()) {
            pools.erase(it);
            update_global_statistics();
            return true;
        }
    }
    
    return false;
}

template<typename T>
T* ObjectPoolManager::allocate_object() noexcept {
    ObjectPool<T>* pool = get_or_create_pool<T>();
    if (!pool) return nullptr;
    
    return pool->allocate();
}

template<typename T>
void ObjectPoolManager::deallocate_object(T* obj) noexcept {
    ObjectPool<T>* pool = get_pool<T>();
    if (pool) {
        pool->deallocate(obj);
    } else {
        delete obj;
    }
}

template<typename T>
ObjectPool<T>* ObjectPoolManager::find_pool() const noexcept {
    for (const auto& pool_info : pools) {
        if (pool_info.type_name == typeid(T).name()) {
            return static_cast<ObjectPool<T>*>(pool_info.pool.get());
        }
    }
    return nullptr;
}

// Global allocation functions

template<typename T>
T* allocate_object() noexcept {
    if (g_object_pool_manager) {
        return g_object_pool_manager->allocate_object<T>();
    }
    return new T();
}

template<typename T>
void deallocate_object(T* obj) noexcept {
    if (g_object_pool_manager) {
        g_object_pool_manager->deallocate_object<T>(obj);
    } else {
        delete obj;
    }
}

// Object pool utilities

template<typename T>
ObjectPool<T>* get_object_pool() noexcept {
    if (g_object_pool_manager) {
        return g_object_pool_manager->get_pool<T>();
    }
    return nullptr;
}

template<typename T>
bool is_object_pool_allocation(const T* obj) noexcept {
    if (g_object_pool_manager) {
        ObjectPool<T>* pool = g_object_pool_manager->get_pool<T>();
        return pool != nullptr;
    }
    return false;
}

} // namespace orderbook
