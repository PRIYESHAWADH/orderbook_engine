#pragma once

#include <atomic>
#include <cstdint>
#include <type_traits>

namespace orderbook {

// Forward declarations
template<typename T> class AtomicCounter;

// Atomic counter for integral types
template<typename T>
class AtomicCounter {
    static_assert(std::is_integral_v<T>, "T must be an integral type");
    
public:
    using value_type = T;
    
    // Constructor and destructor
    AtomicCounter() noexcept : value(0) {}
    explicit AtomicCounter(T initial_value) noexcept : value(initial_value) {}
    ~AtomicCounter() = default;
    
    // Disable copy constructor and assignment
    AtomicCounter(const AtomicCounter&) = delete;
    AtomicCounter& operator=(const AtomicCounter&) = delete;
    
    // Core operations
    T load(std::memory_order order = std::memory_order_seq_cst) const noexcept {
        return value.load(order);
    }
    
    void store(T desired, std::memory_order order = std::memory_order_seq_cst) noexcept {
        value.store(desired, order);
    }
    
    T exchange(T desired, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.exchange(desired, order);
    }
    
    bool compare_exchange_weak(T& expected, T desired, 
                              std::memory_order success = std::memory_order_seq_cst,
                              std::memory_order failure = std::memory_order_seq_cst) noexcept {
        return value.compare_exchange_weak(expected, desired, success, failure);
    }
    
    bool compare_exchange_strong(T& expected, T desired,
                                std::memory_order success = std::memory_order_seq_cst,
                                std::memory_order failure = std::memory_order_seq_cst) noexcept {
        return value.compare_exchange_strong(expected, desired, success, failure);
    }
    
    // Arithmetic operations
    T fetch_add(T arg, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.fetch_add(arg, order);
    }
    
    T fetch_sub(T arg, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.fetch_sub(arg, order);
    }
    
    T fetch_and(T arg, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.fetch_and(arg, order);
    }
    
    T fetch_or(T arg, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.fetch_or(arg, order);
    }
    
    T fetch_xor(T arg, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.fetch_xor(arg, order);
    }
    
    // Increment/decrement operations
    T operator++() noexcept { return ++value; }
    T operator++(int) noexcept { return value++; }
    T operator--() noexcept { return --value; }
    T operator--(int) noexcept { return value--; }
    
    // Assignment operators
    T operator+=(T arg) noexcept { return value += arg; }
    T operator-=(T arg) noexcept { return value -= arg; }
    T operator&=(T arg) noexcept { return value &= arg; }
    T operator|=(T arg) noexcept { return value |= arg; }
    T operator^=(T arg) noexcept { return value ^= arg; }
    
    // Conversion operator
    operator T() const noexcept { return value.load(); }
    
    // Utility methods
    T get() const noexcept { return value.load(); }
    void set(T new_value) noexcept { value.store(new_value); }
    void reset() noexcept { value.store(0); }
    
    // Check if counter is zero
    bool is_zero() const noexcept { return value.load() == 0; }
    
    // Check if counter is positive
    bool is_positive() const noexcept { return value.load() > 0; }
    
    // Check if counter is negative
    bool is_negative() const noexcept { return value.load() < 0; }
    
private:
    std::atomic<T> value;
};

// Specialized atomic counter for 64-bit integers
class AtomicCounter64 {
public:
    using value_type = int64_t;
    
    // Constructor and destructor
    AtomicCounter64() noexcept : value(0) {}
    explicit AtomicCounter64(int64_t initial_value) noexcept : value(initial_value) {}
    ~AtomicCounter64() = default;
    
    // Disable copy constructor and assignment
    AtomicCounter64(const AtomicCounter64&) = delete;
    AtomicCounter64& operator=(const AtomicCounter64&) = delete;
    
    // Core operations
    int64_t load(std::memory_order order = std::memory_order_seq_cst) const noexcept {
        return value.load(order);
    }
    
    void store(int64_t desired, std::memory_order order = std::memory_order_seq_cst) noexcept {
        value.store(desired, order);
    }
    
    int64_t exchange(int64_t desired, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.exchange(desired, order);
    }
    
    bool compare_exchange_weak(int64_t& expected, int64_t desired,
                              std::memory_order success = std::memory_order_seq_cst,
                              std::memory_order failure = std::memory_order_seq_cst) noexcept {
        return value.compare_exchange_weak(expected, desired, success, failure);
    }
    
    bool compare_exchange_strong(int64_t& expected, int64_t desired,
                                std::memory_order success = std::memory_order_seq_cst,
                                std::memory_order failure = std::memory_order_seq_cst) noexcept {
        return value.compare_exchange_strong(expected, desired, success, failure);
    }
    
    // Arithmetic operations
    int64_t fetch_add(int64_t arg, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.fetch_add(arg, order);
    }
    
    int64_t fetch_sub(int64_t arg, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.fetch_sub(arg, order);
    }
    
    int64_t fetch_and(int64_t arg, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.fetch_and(arg, order);
    }
    
    int64_t fetch_or(int64_t arg, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.fetch_or(arg, order);
    }
    
    int64_t fetch_xor(int64_t arg, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.fetch_xor(arg, order);
    }
    
    // Increment/decrement operations
    int64_t operator++() noexcept { return ++value; }
    int64_t operator++(int) noexcept { return value++; }
    int64_t operator--() noexcept { return --value; }
    int64_t operator--(int) noexcept { return value--; }
    
    // Assignment operators
    int64_t operator+=(int64_t arg) noexcept { return value += arg; }
    int64_t operator-=(int64_t arg) noexcept { return value -= arg; }
    int64_t operator&=(int64_t arg) noexcept { return value &= arg; }
    int64_t operator|=(int64_t arg) noexcept { return value |= arg; }
    int64_t operator^=(int64_t arg) noexcept { return value ^= arg; }
    
    // Conversion operator
    operator int64_t() const noexcept { return value.load(); }
    
    // Utility methods
    int64_t get() const noexcept { return value.load(); }
    void set(int64_t new_value) noexcept { value.store(new_value); }
    void reset() noexcept { value.store(0); }
    
    // Check if counter is zero
    bool is_zero() const noexcept { return value.load() == 0; }
    
    // Check if counter is positive
    bool is_positive() const noexcept { return value.load() > 0; }
    
    // Check if counter is negative
    bool is_negative() const noexcept { return value.load() < 0; }
    
    // High-performance methods for specific use cases
    int64_t increment_relaxed() noexcept { return value.fetch_add(1, std::memory_order_relaxed); }
    int64_t decrement_relaxed() noexcept { return value.fetch_sub(1, std::memory_order_relaxed); }
    
    int64_t increment_release() noexcept { return value.fetch_add(1, std::memory_order_release); }
    int64_t decrement_release() noexcept { return value.fetch_sub(1, std::memory_order_release); }
    
    int64_t increment_acquire() noexcept { return value.fetch_add(1, std::memory_order_acquire); }
    int64_t decrement_acquire() noexcept { return value.fetch_sub(1, std::memory_order_acquire); }
    
private:
    std::atomic<int64_t> value;
};

// Atomic counter for floating-point types
template<typename T>
class AtomicFloatCounter {
    static_assert(std::is_floating_point_v<T>, "T must be a floating-point type");
    
public:
    using value_type = T;
    
    // Constructor and destructor
    AtomicFloatCounter() noexcept : value(0.0) {}
    explicit AtomicFloatCounter(T initial_value) noexcept : value(initial_value) {}
    ~AtomicFloatCounter() = default;
    
    // Disable copy constructor and assignment
    AtomicFloatCounter(const AtomicFloatCounter&) = delete;
    AtomicFloatCounter& operator=(const AtomicFloatCounter&) = delete;
    
    // Core operations
    T load(std::memory_order order = std::memory_order_seq_cst) const noexcept {
        return value.load(order);
    }
    
    void store(T desired, std::memory_order order = std::memory_order_seq_cst) noexcept {
        value.store(desired, order);
    }
    
    T exchange(T desired, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.exchange(desired, order);
    }
    
    bool compare_exchange_weak(T& expected, T desired,
                              std::memory_order success = std::memory_order_seq_cst,
                              std::memory_order failure = std::memory_order_seq_cst) noexcept {
        return value.compare_exchange_weak(expected, desired, success, failure);
    }
    
    bool compare_exchange_strong(T& expected, T desired,
                                std::memory_order success = std::memory_order_seq_cst,
                                std::memory_order failure = std::memory_order_seq_cst) noexcept {
        return value.compare_exchange_strong(expected, desired, success, failure);
    }
    
    // Arithmetic operations
    T fetch_add(T arg, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.fetch_add(arg, order);
    }
    
    T fetch_sub(T arg, std::memory_order order = std::memory_order_seq_cst) noexcept {
        return value.fetch_sub(arg, order);
    }
    
    // Assignment operators
    T operator+=(T arg) noexcept { return value += arg; }
    T operator-=(T arg) noexcept { return value -= arg; }
    
    // Conversion operator
    operator T() const noexcept { return value.load(); }
    
    // Utility methods
    T get() const noexcept { return value.load(); }
    void set(T new_value) noexcept { value.store(new_value); }
    void reset() noexcept { value.store(0.0); }
    
    // Check if counter is zero
    bool is_zero() const noexcept { return value.load() == 0.0; }
    
    // Check if counter is positive
    bool is_positive() const noexcept { return value.load() > 0.0; }
    
    // Check if counter is negative
    bool is_negative() const noexcept { return value.load() < 0.0; }
    
private:
    std::atomic<T> value;
};

// Atomic counter statistics
struct AtomicCounterStats {
    uint64_t total_operations;
    uint64_t successful_operations;
    uint64_t failed_operations;
    double success_rate;
    
    AtomicCounterStats() noexcept 
        : total_operations(0)
        , successful_operations(0)
        , failed_operations(0)
        , success_rate(0.0) {}
};

// Utility functions for atomic counters
template<typename T>
bool is_atomic_counter_zero(const AtomicCounter<T>& counter) noexcept;

template<typename T>
T get_atomic_counter_value(const AtomicCounter<T>& counter) noexcept;

template<typename T>
void reset_atomic_counter(AtomicCounter<T>& counter) noexcept;

// Performance monitoring
template<typename T>
AtomicCounterStats get_atomic_counter_stats(const AtomicCounter<T>& counter) noexcept;

// Type aliases for common atomic counter types
using AtomicUint8 = AtomicCounter<uint8_t>;
using AtomicUint16 = AtomicCounter<uint16_t>;
using AtomicUint32 = AtomicCounter<uint32_t>;
using AtomicUint64 = AtomicCounter<uint64_t>;
using AtomicInt8 = AtomicCounter<int8_t>;
using AtomicInt16 = AtomicCounter<int16_t>;
using AtomicInt32 = AtomicCounter<int32_t>;
using AtomicInt64 = AtomicCounter<int64_t>;
using AtomicFloat = AtomicFloatCounter<float>;
using AtomicDouble = AtomicFloatCounter<double>;

} // namespace orderbook
