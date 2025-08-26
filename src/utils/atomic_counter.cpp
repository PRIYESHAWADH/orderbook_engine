#include "atomic_counter.hpp"
#include <algorithm>
#include <stdexcept>

namespace orderbook {

// Global instances
AtomicCounter64 g_atomic_counter_64;
AtomicUint64 g_atomic_uint64;
AtomicInt64 g_atomic_int64;

// Non-template function implementations
void reset_atomic_counter(AtomicCounter<uint64_t>& counter) noexcept {
    counter.store(0, std::memory_order_relaxed);
}

AtomicCounterStats get_atomic_counter_stats(const AtomicCounter<uint64_t>& counter) noexcept {
    AtomicCounterStats stats;
    stats.total_operations = 0; // This would need to be tracked separately
    stats.successful_operations = 0; // This would need to be tracked separately
    stats.failed_operations = 0; // This would need to be tracked separately
    stats.success_rate = 0.0; // This would need to be calculated
    return stats;
}

// Explicit template instantiations for common types
template class AtomicCounter<uint8_t>;
template class AtomicCounter<uint16_t>;
template class AtomicCounter<uint32_t>;
template class AtomicCounter<uint64_t>;
template class AtomicCounter<int8_t>;
template class AtomicCounter<int16_t>;
template class AtomicCounter<int32_t>;
template class AtomicCounter<int64_t>;

} // namespace orderbook
