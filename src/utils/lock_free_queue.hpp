#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>

namespace orderbook {

// Forward declarations
template<typename T> class LockFreeQueue;

// Lock-free queue node
template<typename T>
struct alignas(64) QueueNode {
    T data;
    std::atomic<QueueNode<T>*> next;
    
    QueueNode() noexcept : next(nullptr) {}
    
    template<typename... Args>
    explicit QueueNode(Args&&... args) 
        : data(std::forward<Args>(args)...)
        , next(nullptr) {}
};

// Lock-free queue implementation using Michael-Scott algorithm
template<typename T>
class LockFreeQueue {
    static_assert(std::is_move_constructible_v<T>, "T must be move constructible");
    static_assert(std::is_move_assignable_v<T>, "T must be move assignable");
    
public:
    using value_type = T;
    using size_type = std::size_t;
    using reference = T&;
    using const_reference = const T&;
    using pointer = T*;
    using const_pointer = const T*;
    
    // Constructor and destructor
    explicit LockFreeQueue(size_t initial_capacity = 1000);
    ~LockFreeQueue();
    
    // Disable copy constructor and assignment
    LockFreeQueue(const LockFreeQueue&) = delete;
    LockFreeQueue& operator=(const LockFreeQueue&) = delete;
    
    // Core operations
    bool push(const T& value) noexcept;
    bool push(T&& value) noexcept;
    template<typename... Args>
    bool emplace(Args&&... args) noexcept;
    
    bool pop(T& value) noexcept;
    bool try_pop(T& value) noexcept;
    
    // Queue information
    bool empty() const noexcept;
    size_t size() const noexcept;
    size_t capacity() const noexcept;
    
    // Memory management
    void clear() noexcept;
    bool reserve(size_t new_capacity) noexcept;
    
    // Statistics
    size_t get_push_count() const noexcept;
    size_t get_pop_count() const noexcept;
    size_t get_failed_push_count() const noexcept;
    size_t get_failed_pop_count() const noexcept;
    
private:
    // Queue state
    std::atomic<QueueNode<T>*> head;
    std::atomic<QueueNode<T>*> tail;
    
    // Memory pool for nodes
    struct NodePool {
        std::atomic<QueueNode<T>*> free_list;
        size_t allocated_count;
        size_t free_count;
        
        NodePool() noexcept : free_list(nullptr), allocated_count(0), free_count(0) {}
    };
    
    NodePool node_pool;
    
    // Statistics
    mutable std::atomic<size_t> push_count{0};
    mutable std::atomic<size_t> pop_count{0};
    mutable std::atomic<size_t> failed_push_count{0};
    mutable std::atomic<size_t> failed_pop_count{0};
    
    // Helper methods
    QueueNode<T>* allocate_node() noexcept;
    void deallocate_node(QueueNode<T>* node) noexcept;
    QueueNode<T>* create_node(const T& value) noexcept;
    QueueNode<T>* create_node(T&& value) noexcept;
    template<typename... Args>
    QueueNode<T>* create_node(Args&&... args) noexcept;
    
    // Memory pool helpers
    void initialize_node_pool(size_t capacity) noexcept;
    void cleanup_node_pool() noexcept;
    QueueNode<T>* get_free_node() noexcept;
    void return_node_to_pool(QueueNode<T>* node) noexcept;
};

// Lock-free bounded queue (fixed size)
template<typename T>
class LockFreeBoundedQueue {
    static_assert(std::is_move_constructible_v<T>, "T must be move constructible");
    static_assert(std::is_move_assignable_v<T>, "T must be move assignable");
    
public:
    using value_type = T;
    using size_type = std::size_t;
    using reference = T&;
    using const_reference = const T&;
    using pointer = T*;
    using const_pointer = const T*;
    
    // Constructor and destructor
    explicit LockFreeBoundedQueue(size_t capacity);
    ~LockFreeBoundedQueue();
    
    // Disable copy constructor and assignment
    LockFreeBoundedQueue(const LockFreeBoundedQueue&) = delete;
    LockFreeBoundedQueue& operator=(const LockFreeBoundedQueue&) = delete;
    
    // Core operations
    bool push(const T& value) noexcept;
    bool push(T&& value) noexcept;
    template<typename... Args>
    bool emplace(Args&&... args) noexcept;
    
    bool pop(T& value) noexcept;
    bool try_pop(T& value) noexcept;
    
    // Queue information
    bool empty() const noexcept;
    bool full() const noexcept;
    size_t size() const noexcept;
    size_t capacity() const noexcept;
    
    // Memory management
    void clear() noexcept;
    
    // Statistics
    size_t get_push_count() const noexcept;
    size_t get_pop_count() const noexcept;
    size_t get_failed_push_count() const noexcept;
    size_t get_failed_pop_count() const noexcept;
    
private:
    // Queue state
    std::atomic<size_t> head{0};
    std::atomic<size_t> tail{0};
    std::atomic<size_t> size_{0};
    
    // Storage
    size_t capacity_;
    std::unique_ptr<T[]> data;
    std::unique_ptr<std::atomic<bool>[]> occupied;
    
    // Statistics
    mutable std::atomic<size_t> push_count{0};
    mutable std::atomic<size_t> pop_count{0};
    mutable std::atomic<size_t> failed_push_count{0};
    mutable std::atomic<size_t> failed_pop_count{0};
    
    // Helper methods
    size_t next_index(size_t index) const noexcept;
    bool try_acquire_slot(size_t index) noexcept;
    void release_slot(size_t index) noexcept;
};

// Lock-free priority queue (simplified implementation)
template<typename T, typename Compare = std::less<T>>
class LockFreePriorityQueue {
    static_assert(std::is_move_constructible_v<T>, "T must be move constructible");
    static_assert(std::is_move_assignable_v<T>, "T must be move assignable");
    
public:
    using value_type = T;
    using size_type = std::size_t;
    using reference = T&;
    using const_reference = const T&;
    using pointer = T*;
    using const_pointer = const T*;
    using value_compare = Compare;
    
    // Constructor and destructor
    explicit LockFreePriorityQueue(const Compare& comp = Compare{});
    ~LockFreePriorityQueue();
    
    // Disable copy constructor and assignment
    LockFreePriorityQueue(const LockFreePriorityQueue&) = delete;
    LockFreePriorityQueue& operator=(const LockFreePriorityQueue&) = delete;
    
    // Core operations
    bool push(const T& value) noexcept;
    bool push(T&& value) noexcept;
    template<typename... Args>
    bool emplace(Args&&... args) noexcept;
    
    bool pop(T& value) noexcept;
    bool try_pop(T& value) noexcept;
    
    // Queue information
    bool empty() const noexcept;
    size_t size() const noexcept;
    
    // Memory management
    void clear() noexcept;
    
    // Statistics
    size_t get_push_count() const noexcept;
    size_t get_pop_count() const noexcept;
    size_t get_failed_push_count() const noexcept;
    size_t get_failed_pop_count() const noexcept;
    
private:
    // Queue state
    std::atomic<QueueNode<T>*> head;
    
    // Comparison function
    Compare comp;
    
    // Statistics
    mutable std::atomic<size_t> push_count{0};
    mutable std::atomic<size_t> pop_count{0};
    mutable std::atomic<size_t> failed_push_count{0};
    mutable std::atomic<size_t> failed_pop_count{0};
    
    // Helper methods
    QueueNode<T>* allocate_node() noexcept;
    void deallocate_node(QueueNode<T>* node) noexcept;
    QueueNode<T>* create_node(const T& value) noexcept;
    QueueNode<T>* create_node(T&& value) noexcept;
    template<typename... Args>
    QueueNode<T>* create_node(Args&&... args) noexcept;
    
    // Priority queue helpers
    void insert_sorted(QueueNode<T>* new_node) noexcept;
    QueueNode<T>* remove_head() noexcept;
};

// Lock-free queue utilities
template<typename T>
bool is_lock_free_queue_empty(const LockFreeQueue<T>& queue) noexcept;

template<typename T>
size_t get_lock_free_queue_size(const LockFreeQueue<T>& queue) noexcept;

template<typename T>
void clear_lock_free_queue(LockFreeQueue<T>& queue) noexcept;

// Queue performance monitoring
struct QueuePerformanceStats {
    size_t total_operations;
    size_t successful_operations;
    size_t failed_operations;
    double success_rate;
    double average_operation_time_ns;
    
    QueuePerformanceStats() noexcept 
        : total_operations(0)
        , successful_operations(0)
        , failed_operations(0)
        , success_rate(0.0)
        , average_operation_time_ns(0.0) {}
};

template<typename T>
QueuePerformanceStats get_queue_performance_stats(const LockFreeQueue<T>& queue) noexcept;

} // namespace orderbook
