#include "time_utils.hpp"
#include <iostream>
#include <iomanip>

namespace orderbook {

// Global instances - declared in main.cpp
extern HighResolutionTimer g_global_timer;
extern PerformanceProfiler g_global_profiler;

// PerformanceProfiler implementation
std::vector<PerformanceProfiler::SectionStats> PerformanceProfiler::get_all_section_stats() const noexcept {
    std::lock_guard<std::mutex> lock(sections_mutex);
    
    std::vector<SectionStats> result;
    result.reserve(sections.size());
    
    for (const auto& [name, data] : sections) {
        SectionStats stats;
        stats.name = name;
        stats.total_time = data.total_time;
        stats.call_count = data.call_count;
        stats.min_time = data.min_time;
        stats.max_time = data.max_time;
        stats.average_time = calculate_average_time(data);
        result.push_back(stats);
    }
    
    return result;
}

Nanoseconds PerformanceProfiler::calculate_average_time(const SectionData& data) const noexcept {
    if (data.call_count == 0) {
        return Nanoseconds{0};
    }
    return data.total_time / data.call_count;
}

// Non-template function implementations
void print_timer_summary(const HighResolutionTimer& timer) noexcept {
    if (timer.is_started()) {
        auto elapsed = timer.elapsed();
        auto elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(elapsed);
        std::cout << "Timer elapsed: " << elapsed_us.count() << " μs" << std::endl;
    }
}

void print_profiler_summary(const PerformanceProfiler& profiler) noexcept {
    auto stats = profiler.get_all_section_stats();
    std::cout << "Performance Profile Summary:" << std::endl;
    for (const auto& stat : stats) {
        auto total_us = std::chrono::duration_cast<std::chrono::microseconds>(stat.total_time);
        auto avg_us = std::chrono::duration_cast<std::chrono::microseconds>(stat.average_time);
        std::cout << "  " << stat.name << ": " << total_us.count() << " μs total, "
                  << stat.call_count << " calls, " << avg_us.count() << " μs avg" << std::endl;
    }
}

} // namespace orderbook
