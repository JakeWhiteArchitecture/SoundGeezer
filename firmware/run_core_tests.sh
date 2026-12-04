#!/bin/sh
# Run the hardware-free firmware tests with plain g++ (no PlatformIO needed).
# Usage:  sh firmware/run_core_tests.sh
set -e
cd "$(dirname "$0")"
mkdir -p test/host_build
g++ -std=c++17 -Wall -Wextra -Werror -Itest/host_shim -Ilib/sg_core \
    test/test_core/test_core.cpp -o test/host_build/test_core
./test/host_build/test_core
