set shell := ["bash", "-euo", "pipefail", "-c"]

default: check

build:
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j2

test:
    cmake -S . -B build -DBUILD_TESTING=ON
    cmake --build build -j2
    ctest --test-dir build --output-on-failure

format:
    find src tests -type f \( -name "*.cpp" -o -name "*.hpp" \) -print0 | xargs -0 clang-format -i

format-check:
    find src tests -type f \( -name "*.cpp" -o -name "*.hpp" \) -print0 | xargs -0 clang-format --dry-run --Werror

check: build test format-check
