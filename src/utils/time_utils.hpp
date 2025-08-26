#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <functional>
#include <vector>
#include <memory>
#include <mutex>
#include <iostream>

namespace orderbook {

// Forward declarations
class HighResolutionTimer;
class PerformanceProfiler;
class LatencyMeasurer;

// High-resolution time types
using TimePoint = std::chrono::high_resolution_clock::time_point;
using Duration = std::chrono::high_resolution_clock::duration;
using Nanoseconds = std::chrono::nanoseconds;
using Microseconds = std::chrono::microseconds;
using Milliseconds = std::chrono::milliseconds;
using Seconds = std::chrono::seconds;

// Time constants
constexpr uint64_t NANOSECONDS_PER_SECOND = 1000000000ULL;
constexpr uint64_t MICROSECONDS_PER_SECOND = 1000000ULL;
constexpr uint64_t MILLISECONDS_PER_SECOND = 1000ULL;
constexpr uint64_t NANOSECONDS_PER_MICROSECOND = 1000ULL;
constexpr uint64_t NANOSECONDS_PER_MILLISECOND = 1000000ULL;
constexpr uint64_t MICROSECONDS_PER_MILLISECOND = 1000ULL;

// High-resolution timer for precise measurements
class HighResolutionTimer {
public:
    // Constructor and destructor
    HighResolutionTimer() noexcept;
    ~HighResolutionTimer() = default;
    
    // Timer control
    void start() noexcept;
    void stop() noexcept;
    void reset() noexcept;
    
    // Time measurement
    Nanoseconds elapsed() const noexcept;
    Microseconds elapsed_microseconds() const noexcept;
    Milliseconds elapsed_milliseconds() const noexcept;
    double elapsed_seconds() const noexcept;
    
    // Timer state
    bool is_running() const noexcept { return running; }
    bool is_started() const noexcept { return started; }
    
    // Utility methods
    void restart() noexcept;
    Nanoseconds lap() noexcept;
    
private:
    TimePoint start_time;
    TimePoint stop_time;
    bool running;
    bool started;
};

// Performance profiler for measuring code sections
class PerformanceProfiler {
public:
    // Constructor and destructor
    PerformanceProfiler() = default;
    ~PerformanceProfiler() = default;
    
    // Profiling methods
    void start_section(const std::string& section_name) noexcept;
    void end_section(const std::string& section_name) noexcept;
    void end_current_section() noexcept;
    
    // Measurement methods
    Nanoseconds get_section_time(const std::string& section_name) const noexcept;
    std::vector<std::string> get_section_names() const noexcept;
    
    // Statistics
    struct SectionStats {
        std::string name;
        Nanoseconds total_time;
        uint64_t call_count;
        Nanoseconds min_time;
        Nanoseconds max_time;
        Nanoseconds average_time;
        
        SectionStats() noexcept 
            : total_time(0)
            , call_count(0)
            , min_time(Nanoseconds::max())
            , max_time(0)
            , average_time(0) {}
    };
    
    SectionStats get_section_stats(const std::string& section_name) const noexcept;
    std::vector<SectionStats> get_all_section_stats() const noexcept;
    
    // Utility methods
    void clear() noexcept;
    void reset_section(const std::string& section_name) noexcept;
    void print_summary() const noexcept;
    
private:
    struct SectionData {
        TimePoint start_time;
        Nanoseconds total_time{0};
        uint64_t call_count{0};
        Nanoseconds min_time{Nanoseconds::max()};
        Nanoseconds max_time{0};
        bool active{false};
    };
    
    mutable std::mutex sections_mutex;
    std::unordered_map<std::string, SectionData> sections;
    std::string current_section;
    
    // Helper methods
    void update_section_stats(const std::string& section_name, Nanoseconds duration) noexcept;
    Nanoseconds calculate_average_time(const SectionData& data) const noexcept;
};

// Latency measurer for high-frequency operations
class LatencyMeasurer {
public:
    // Constructor and destructor
    explicit LatencyMeasurer(size_t max_samples = 10000);
    ~LatencyMeasurer() = default;
    
    // Measurement methods
    void start_measurement() noexcept;
    Nanoseconds end_measurement() noexcept;
    
    // Statistics
    struct LatencyStats {
        Nanoseconds min_latency;
        Nanoseconds max_latency;
        Nanoseconds average_latency;
        Nanoseconds median_latency;
        Nanoseconds p50_latency;
        Nanoseconds p95_latency;
        Nanoseconds p99_latency;
        Nanoseconds p99_9_latency;
        uint64_t sample_count;
        
        LatencyStats() noexcept 
            : min_latency(Nanoseconds::max())
            , max_latency(0)
            , average_latency(0)
            , median_latency(0)
            , p50_latency(0)
            , p95_latency(0)
            , p99_latency(0)
            , p99_9_latency(0)
            , sample_count(0) {}
    };
    
    LatencyStats get_statistics() const noexcept;
    
    // Utility methods
    void clear() noexcept;
    void reset() noexcept;
    size_t get_sample_count() const noexcept;
    void set_max_samples(size_t max_samples) noexcept;
    
    // Export methods
    std::vector<Nanoseconds> get_all_samples() const noexcept;
    void export_to_csv(const std::string& filename) const noexcept;
    
private:
    std::vector<Nanoseconds> samples;
    size_t max_samples;
    mutable std::mutex samples_mutex;
    
    // Helper methods
    void add_sample(Nanoseconds latency) noexcept;
    void calculate_percentiles(LatencyStats& stats) const noexcept;
    Nanoseconds calculate_median(const std::vector<Nanoseconds>& sorted_samples) const noexcept;
};

// Scoped timer for automatic measurement
class ScopedTimer {
public:
    explicit ScopedTimer(HighResolutionTimer& timer) noexcept;
    ~ScopedTimer() noexcept;
    
    // Disable copy constructor and assignment
    ScopedTimer(const ScopedTimer&) = delete;
    ScopedTimer& operator=(const ScopedTimer&) = delete;
    
private:
    HighResolutionTimer& timer;
};

// Function execution time measurer
template<typename Func, typename... Args>
Nanoseconds measure_execution_time(Func&& func, Args&&... args) noexcept;

// Time formatting utilities
std::string format_duration(Nanoseconds duration) noexcept;
std::string format_duration_compact(Nanoseconds duration) noexcept;
std::string format_duration_human_readable(Nanoseconds duration) noexcept;

// Time conversion utilities
template<typename FromDuration, typename ToDuration>
ToDuration convert_duration(const FromDuration& duration) noexcept;

// High-frequency clock utilities
uint64_t get_high_frequency_ticks() noexcept;
uint64_t get_high_frequency_frequency() noexcept;
Nanoseconds ticks_to_nanoseconds(uint64_t ticks) noexcept;

// CPU cycle counter utilities
uint64_t get_cpu_cycles() noexcept;
double get_cpu_frequency_mhz() noexcept;

// Sleep utilities
void sleep_nanoseconds(uint64_t nanoseconds) noexcept;
void sleep_microseconds(uint64_t microseconds) noexcept;
void sleep_milliseconds(uint64_t milliseconds) noexcept;

// Time synchronization utilities
void synchronize_time() noexcept;
bool is_time_synchronized() noexcept;

// Performance monitoring utilities
struct PerformanceMetrics {
    double cpu_usage_percent;
    uint64_t memory_usage_bytes;
    uint64_t context_switches;
    uint64_t cache_misses;
    
    PerformanceMetrics() noexcept 
        : cpu_usage_percent(0.0)
        , memory_usage_bytes(0)
        , context_switches(0)
        , cache_misses(0) {}
};

PerformanceMetrics get_current_performance_metrics() noexcept;

// Global timer instance
extern HighResolutionTimer g_global_timer;

// Global profiler instance
extern PerformanceProfiler g_global_profiler;

// Utility macros for easy profiling
#define PROFILE_SECTION(name) \
    orderbook::ScopedTimer timer_##name(orderbook::g_global_profiler.start_section(#name))

#define PROFILE_FUNCTION() \
    PROFILE_SECTION(__FUNCTION__)

#define PROFILE_BLOCK(name) \
    PROFILE_SECTION(name)

// Implementation of template functions

template<typename Func, typename... Args>
Nanoseconds measure_execution_time(Func&& func, Args&&... args) noexcept {
    HighResolutionTimer timer;
    timer.start();
    
    try {
        std::invoke(std::forward<Func>(func), std::forward<Args>(args)...);
    } catch (...) {
        // Ignore exceptions for timing purposes
    }
    
    timer.stop();
    return timer.elapsed();
}

template<typename FromDuration, typename ToDuration>
ToDuration convert_duration(const FromDuration& duration) noexcept {
    return std::chrono::duration_cast<ToDuration>(duration);
}

// ScopedTimer implementation

inline ScopedTimer::ScopedTimer(HighResolutionTimer& timer) noexcept
    : timer(timer) {
    timer.start();
}

inline ScopedTimer::~ScopedTimer() noexcept {
    timer.stop();
}

// HighResolutionTimer implementation

inline HighResolutionTimer::HighResolutionTimer() noexcept
    : running(false)
    , started(false) {
}

inline void HighResolutionTimer::start() noexcept {
    start_time = std::chrono::high_resolution_clock::now();
    running = true;
    started = true;
}

inline void HighResolutionTimer::stop() noexcept {
    if (running) {
        stop_time = std::chrono::high_resolution_clock::now();
        running = false;
    }
}

inline void HighResolutionTimer::reset() noexcept {
    running = false;
    started = false;
}

inline Nanoseconds HighResolutionTimer::elapsed() const noexcept {
    if (!started) return Nanoseconds{0};
    
    TimePoint end_time = running ? std::chrono::high_resolution_clock::now() : stop_time;
    return std::chrono::duration_cast<Nanoseconds>(end_time - start_time);
}

inline Microseconds HighResolutionTimer::elapsed_microseconds() const noexcept {
    return std::chrono::duration_cast<Microseconds>(elapsed());
}

inline Milliseconds HighResolutionTimer::elapsed_milliseconds() const noexcept {
    return std::chrono::duration_cast<Milliseconds>(elapsed());
}

inline double HighResolutionTimer::elapsed_seconds() const noexcept {
    return std::chrono::duration<double>(elapsed()).count();
}

inline void HighResolutionTimer::restart() noexcept {
    reset();
    start();
}

inline Nanoseconds HighResolutionTimer::lap() noexcept {
    if (!running) return Nanoseconds{0};
    
    TimePoint current_time = std::chrono::high_resolution_clock::now();
    Nanoseconds lap_time = std::chrono::duration_cast<Nanoseconds>(current_time - start_time);
    start_time = current_time;
    
    return lap_time;
}

} // namespace orderbook
