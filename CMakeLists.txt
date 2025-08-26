cmake_minimum_required(VERSION 3.16)
project(OrderBookEngine VERSION 2.0.0 LANGUAGES CXX)

# Set C++ standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Compiler-specific flags for ULTRA-HIGH PERFORMANCE
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native -DNDEBUG -flto -ffast-math -funroll-loops -mavx2 -mbmi2 -mlzcnt")
    set(CMAKE_CXX_FLAGS_DEBUG "-O0 -g -fsanitize=address -fsanitize=undefined -fno-omit-frame-pointer")
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O2 -g -DNDEBUG -flto")
    set(CMAKE_CXX_FLAGS_MINSIZEREL "-Os -DNDEBUG -flto")
    
    # Enable link-time optimization for release builds
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    
    # Additional performance flags
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -DUSE_HUGE_PAGES -DUSE_LOCK_FREE -DUSE_SIMD")
    
    # Profile-guided optimization support
    option(ENABLE_PGO "Enable Profile-Guided Optimization" OFF)
    if(ENABLE_PGO)
        set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -fprofile-generate")
        set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} -fprofile-generate")
    endif()
endif()

if(MSVC)
    set(CMAKE_CXX_FLAGS_RELEASE "/O2 /Ob2 /DNDEBUG /GL /arch:AVX2 /fp:fast")
    set(CMAKE_CXX_FLAGS_DEBUG "/Od /Zi /RTC1 /fp:precise")
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "/O2 /Zi /DNDEBUG /GL")
    set(CMAKE_CXX_FLAGS_MINSIZEREL "/O1 /DNDEBUG /GL")
    
    # Enable whole program optimization
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /GL")
    set(CMAKE_EXE_LINKER_FLAGS_RELEASE "/LTCG")
    
    # Enable SIMD instructions
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /DUSE_SIMD")
endif()

# Performance optimization options
option(ENABLE_LTO "Enable Link Time Optimization" ON)
option(ENABLE_SIMD "Enable SIMD optimizations" ON)
option(ENABLE_HUGE_PAGES "Enable huge page support" OFF)
option(ENABLE_LOCK_FREE "Enable lock-free data structures" ON)
option(ENABLE_PERF_MONITORING "Enable performance monitoring" ON)

# Find required packages
find_package(Threads REQUIRED)

# Include directories
include_directories(${CMAKE_SOURCE_DIR}/src)

# Source files
set(CORE_SOURCES
    src/core/order.cpp
    src/core/price_level.cpp
    src/core/order_book.cpp
    src/core/matching_engine.cpp
)

set(MEMORY_SOURCES
    src/memory/memory_pool.cpp
    src/memory/object_pool.cpp
)

set(UTILS_SOURCES
    src/utils/lock_free_queue.cpp
    src/utils/atomic_counter.cpp
    src/utils/time_utils.cpp
    src/utils/logger.cpp
    src/utils/formatting.cpp
    src/utils/exchange_rates.cpp
)

set(INTERFACE_SOURCES
    src/interface/cli_interface.cpp
    src/interface/web_dashboard.cpp
    src/interface/http_server.cpp
    src/interface/websocket_server.cpp
)

set(MAIN_SOURCES
    src/main.cpp
)

# Main executable - ULTRA-HIGH PERFORMANCE ORDER BOOK ENGINE
add_executable(orderbook_engine
    ${MAIN_SOURCES}
    ${CORE_SOURCES}
    ${MEMORY_SOURCES}
    ${UTILS_SOURCES}
    ${INTERFACE_SOURCES}
)

# Link libraries
target_link_libraries(orderbook_engine
    Threads::Threads
)

# Set target properties for maximum performance
set_target_properties(orderbook_engine PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON
    OUTPUT_NAME "orderbook_engine_v2"
)

# Performance optimization definitions
target_compile_definitions(orderbook_engine PRIVATE
    $<$<CONFIG:Release>:USE_HUGE_PAGES=$<BOOL:${ENABLE_HUGE_PAGES}>>
    $<$<CONFIG:Release>:USE_LOCK_FREE=$<BOOL:${ENABLE_LOCK_FREE}>>
    $<$<CONFIG:Release>:USE_SIMD=$<BOOL:${ENABLE_SIMD}>>
    $<$<CONFIG:Release>:ENABLE_PERF_MONITORING=$<BOOL:${ENABLE_PERF_MONITORING}>>
    $<$<CONFIG:Release>:MAX_ORDERS_PER_SECOND=1000000>
    $<$<CONFIG:Release>:TARGET_LATENCY_NS=100>
    $<$<CONFIG:Release>:USE_MULTI_CURRENCY=1>
)

# Test targets
enable_testing()

# Unit tests
add_executable(unit_tests
    tests/unit/test_order_book.cpp
    tests/unit/test_matching_engine.cpp
    tests/unit/test_memory_pool.cpp
    tests/unit/test_exchange_rates.cpp
    ${CORE_SOURCES}
    ${MEMORY_SOURCES}
    ${UTILS_SOURCES}
)

target_link_libraries(unit_tests
    Threads::Threads
)

# Performance benchmarks
add_executable(performance_benchmarks
    tests/benchmarks/latency_benchmark.cpp
    tests/benchmarks/throughput_benchmark.cpp
    tests/benchmarks/memory_benchmark.cpp
    ${CORE_SOURCES}
    ${MEMORY_SOURCES}
    ${UTILS_SOURCES}
)

target_link_libraries(performance_benchmarks
    Threads::Threads
)

# Stress tests
add_executable(stress_tests
    tests/stress/stress_test.cpp
    ${CORE_SOURCES}
    ${MEMORY_SOURCES}
    ${UTILS_SOURCES}
)

target_link_libraries(stress_tests
    Threads::Threads
)

# Install targets
install(TARGETS orderbook_engine
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)

# Install configuration files
install(FILES 
    web/index.html
    web/script.js
    web/style.css
    DESTINATION share/orderbook_engine/web
)

# Install documentation
install(FILES 
    README.md
    LICENSE
    docs/architecture.md
    docs/performance_analysis.md
    DESTINATION share/orderbook_engine/docs
)

# Install scripts
install(PROGRAMS
    scripts/build.sh
    scripts/start_web.sh
    DESTINATION bin
)

# Performance testing target
add_custom_target(performance_test
    COMMAND ${CMAKE_BINARY_DIR}/performance_benchmarks
    DEPENDS performance_benchmarks
    COMMENT "Running performance benchmarks..."
)

# Memory profiling target
add_custom_target(memory_profile
    COMMAND valgrind --tool=massif --massif-out-file=massif.out ${CMAKE_BINARY_DIR}/orderbook_engine
    DEPENDS orderbook_engine
    COMMENT "Running memory profiling with Valgrind..."
)

# Code coverage target
option(ENABLE_COVERAGE "Enable code coverage" OFF)
if(ENABLE_COVERAGE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(unit_tests PRIVATE --coverage)
    target_link_options(unit_tests PRIVATE --coverage)
    
    add_custom_target(coverage
        COMMAND lcov --capture --directory . --output-file coverage.info
        COMMAND lcov --remove coverage.info '/usr/*' --output-file coverage.info
        COMMAND lcov --list coverage.info
        COMMAND genhtml coverage.info --output-directory coverage_report
        DEPENDS unit_tests
        COMMENT "Generating code coverage report..."
    )
endif()

# Package configuration
include(CMakePackageConfigHelpers)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/OrderBookEngineConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY AnyNewerVersion
)

# Export targets
export(EXPORT OrderBookEngineTargets
    FILE "${CMAKE_CURRENT_BINARY_DIR}/OrderBookEngineTargets.cmake"
    NAMESPACE OrderBookEngine::
)

# Create config file
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/OrderBookEngineConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/OrderBookEngineConfig.cmake"
    @ONLY
)

# Install config files
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/OrderBookEngineConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/OrderBookEngineConfigVersion.cmake"
    DESTINATION lib/cmake/OrderBookEngine
)

install(EXPORT OrderBookEngineTargets
    FILE OrderBookEngineTargets.cmake
    NAMESPACE OrderBookEngine::
    DESTINATION lib/cmake/OrderBookEngine
)
