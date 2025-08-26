#!/bin/bash

# Order Book Engine Build Script
# This script builds the high-performance order book matching engine with optimizations

set -e  # Exit on any error

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# Build configuration
BUILD_TYPE=${1:-release}
BUILD_DIR="build_${BUILD_TYPE}"
INSTALL_DIR=${2:-/usr/local}
PARALLEL_JOBS=${3:-$(nproc)}

# Function to print colored output
print_status() {
    echo -e "${BLUE}[INFO]${NC} $1"
}

print_success() {
    echo -e "${GREEN}[SUCCESS]${NC} $1"
}

print_warning() {
    echo -e "${YELLOW}[WARNING]${NC} $1"
}

print_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

# Function to check dependencies
check_dependencies() {
    print_status "Checking build dependencies..."
    
    # Check for CMake
    if ! command -v cmake &> /dev/null; then
        print_error "CMake is required but not installed. Please install CMake 3.16 or later."
        exit 1
    fi
    
    # Check CMake version
    CMAKE_VERSION=$(cmake --version | head -n1 | cut -d' ' -f3)
    CMAKE_MAJOR=$(echo $CMAKE_VERSION | cut -d'.' -f1)
    CMAKE_MINOR=$(echo $CMAKE_VERSION | cut -d'.' -f2)
    
    if [ "$CMAKE_MAJOR" -lt 3 ] || ([ "$CMAKE_MAJOR" -eq 3 ] && [ "$CMAKE_MINOR" -lt 16 ]); then
        print_error "CMake 3.16 or later is required. Current version: $CMAKE_VERSION"
        exit 1
    fi
    
    # Check for C++ compiler
    if ! command -v g++ &> /dev/null && ! command -v clang++ &> /dev/null; then
        print_error "C++ compiler (g++ or clang++) is required but not installed."
        exit 1
    fi
    
    # Check for make
    if ! command -v make &> /dev/null; then
        print_error "Make is required but not installed."
        exit 1
    fi
    
    print_success "All dependencies satisfied"
}

# Function to detect system information
detect_system() {
    print_status "Detecting system information..."
    
    # Detect OS
    if [[ "$OSTYPE" == "linux-gnu"* ]]; then
        OS="Linux"
    elif [[ "$OSTYPE" == "darwin"* ]]; then
        OS="macOS"
    elif [[ "$OSTYPE" == "msys" ]] || [[ "$OSTYPE" == "cygwin" ]]; then
        OS="Windows"
    else
        OS="Unknown"
    fi
    
    # Detect CPU architecture
    ARCH=$(uname -m)
    
    # Detect CPU cores
    CPU_CORES=$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)
    
    # Detect available memory
    if [[ "$OS" == "Linux" ]]; then
        MEM_GB=$(($(grep MemTotal /proc/meminfo | awk '{print $2}') / 1024 / 1024))
    elif [[ "$OS" == "macOS" ]]; then
        MEM_GB=$(($(sysctl -n hw.memsize) / 1024 / 1024 / 1024))
    else
        MEM_GB=8  # Default assumption
    fi
    
    print_status "OS: $OS, Architecture: $ARCH, CPU Cores: $CPU_CORES, Memory: ${MEM_GB}GB"
}

# Function to configure build
configure_build() {
    print_status "Configuring build for $BUILD_TYPE mode..."
    
    # Create build directory
    mkdir -p "$BUILD_DIR"
    cd "$BUILD_DIR"
    
    # Configure CMake with appropriate flags
    CMAKE_FLAGS=(
        "-DCMAKE_BUILD_TYPE=$BUILD_TYPE"
        "-DCMAKE_INSTALL_PREFIX=$INSTALL_DIR"
        "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"
    )
    
    # Add platform-specific flags
    if [[ "$OS" == "Linux" ]]; then
        CMAKE_FLAGS+=(
            "-DCMAKE_CXX_FLAGS_RELEASE=-O3 -march=native -DNDEBUG -flto"
            "-DCMAKE_CXX_FLAGS_DEBUG=-O0 -g -fsanitize=address -fsanitize=undefined"
            "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=-flto"
        )
    elif [[ "$OS" == "macOS" ]]; then
        CMAKE_FLAGS+=(
            "-DCMAKE_CXX_FLAGS_RELEASE=-O3 -march=native -DNDEBUG"
            "-DCMAKE_CXX_FLAGS_DEBUG=-O0 -g -fsanitize=address -fsanitize=undefined"
        )
    fi
    
    # Add performance optimization flags
    if [[ "$BUILD_TYPE" == "release" ]]; then
        CMAKE_FLAGS+=(
            "-DENABLE_LTO=ON"
            "-DENABLE_PGO=OFF"  # Profile-guided optimization (can be enabled later)
            "-DENABLE_SIMD=ON"
            "-DENABLE_HUGE_PAGES=ON"
        )
    fi
    
    # Add testing flags
    CMAKE_FLAGS+=(
        "-DENABLE_TESTING=ON"
        "-DENABLE_BENCHMARKS=ON"
        "-DENABLE_STRESS_TESTS=ON"
    )
    
    # Configure
    cmake "${CMAKE_FLAGS[@]}" ..
    
    if [ $? -eq 0 ]; then
        print_success "Build configuration completed"
    else
        print_error "Build configuration failed"
        exit 1
    fi
}

# Function to build the project
build_project() {
    print_status "Building project with $PARALLEL_JOBS parallel jobs..."
    
    # Build
    make -j"$PARALLEL_JOBS"
    
    if [ $? -eq 0 ]; then
        print_success "Build completed successfully"
    else
        print_error "Build failed"
        exit 1
    fi
}

# Function to run tests
run_tests() {
    print_status "Running tests..."
    
    # Run unit tests
    if [ -f "unit_tests" ]; then
        print_status "Running unit tests..."
        ./unit_tests
    fi
    
    # Run benchmarks
    if [ -f "benchmarks" ]; then
        print_status "Running benchmarks..."
        ./benchmarks
    fi
    
    print_success "Tests completed"
}

# Function to install
install_project() {
    print_status "Installing to $INSTALL_DIR..."
    
    make install
    
    if [ $? -eq 0 ]; then
        print_success "Installation completed"
    else
        print_error "Installation failed"
        exit 1
    fi
}

# Function to create package
create_package() {
    if [[ "$BUILD_TYPE" == "release" ]]; then
        print_status "Creating package..."
        
        # Create tarball
        PACKAGE_NAME="orderbook_engine_$(date +%Y%m%d_%H%M%S)_${OS}_${ARCH}.tar.gz"
        tar -czf "../$PACKAGE_NAME" -C "$BUILD_DIR" .
        
        if [ $? -eq 0 ]; then
            print_success "Package created: $PACKAGE_NAME"
        else
            print_warning "Package creation failed"
        fi
    fi
}

# Function to show build summary
show_summary() {
    print_status "Build Summary:"
    echo "  Build Type: $BUILD_TYPE"
    echo "  Build Directory: $BUILD_DIR"
    echo "  Install Directory: $INSTALL_DIR"
    echo "  Parallel Jobs: $PARALLEL_JOBS"
    echo "  OS: $OS"
    echo "  Architecture: $ARCH"
    echo "  CPU Cores: $CPU_CORES"
    echo "  Memory: ${MEM_GB}GB"
    
    if [ -f "$BUILD_DIR/orderbook_engine" ]; then
        BINARY_SIZE=$(du -h "$BUILD_DIR/orderbook_engine" | cut -f1)
        echo "  Binary Size: $BINARY_SIZE"
    fi
}

# Function to clean build
clean_build() {
    print_status "Cleaning build directory..."
    rm -rf "$BUILD_DIR"
    print_success "Build directory cleaned"
}

# Function to show help
show_help() {
    echo "Order Book Engine Build Script"
    echo ""
    echo "Usage: $0 [BUILD_TYPE] [INSTALL_DIR] [PARALLEL_JOBS]"
    echo ""
    echo "Arguments:"
    echo "  BUILD_TYPE      Build type: debug, release, relwithdebinfo (default: release)"
    echo "  INSTALL_DIR    Installation directory (default: /usr/local)"
    echo "  PARALLEL_JOBS  Number of parallel build jobs (default: auto-detected)"
    echo ""
    echo "Examples:"
    echo "  $0                    # Build release version"
    echo "  $0 debug             # Build debug version"
    echo "  $0 release /opt      # Build release and install to /opt"
    echo "  $0 release /opt 8    # Build with 8 parallel jobs"
    echo ""
    echo "Environment Variables:"
    echo "  CC              C compiler"
    echo "  CXX             C++ compiler"
    echo "  CMAKE_FLAGS     Additional CMake flags"
}

# Main execution
main() {
    # Parse command line arguments
    case "${1:-}" in
        -h|--help|help)
            show_help
            exit 0
            ;;
        clean)
            clean_build
            exit 0
            ;;
    esac
    
    # Validate build type
    case "$BUILD_TYPE" in
        debug|release|relwithdebinfo)
            ;;
        *)
            print_error "Invalid build type: $BUILD_TYPE"
            print_error "Valid types: debug, release, relwithdebinfo"
            exit 1
            ;;
    esac
    
    print_status "Starting build process..."
    print_status "Build Type: $BUILD_TYPE"
    print_status "Build Directory: $BUILD_DIR"
    print_status "Install Directory: $INSTALL_DIR"
    print_status "Parallel Jobs: $PARALLEL_JOBS"
    
    # Check if we're in the right directory
    if [ ! -f "CMakeLists.txt" ]; then
        print_error "CMakeLists.txt not found. Please run this script from the project root directory."
        exit 1
    fi
    
    # Execute build steps
    check_dependencies
    detect_system
    configure_build
    build_project
    
    # Run tests if requested
    if [[ "${RUN_TESTS:-true}" == "true" ]]; then
        run_tests
    fi
    
    # Install if requested
    if [[ "${INSTALL:-false}" == "true" ]]; then
        install_project
    fi
    
    # Create package for release builds
    create_package
    
    # Show summary
    show_summary
    
    print_success "Build process completed successfully!"
    print_status "Binary location: $BUILD_DIR/orderbook_engine"
    
    if [[ "$BUILD_TYPE" == "release" ]]; then
        print_status "To run performance test: $BUILD_DIR/orderbook_engine performance"
        print_status "To run interactive mode: $BUILD_DIR/orderbook_engine interactive"
    fi
}

# Execute main function
main "$@"
