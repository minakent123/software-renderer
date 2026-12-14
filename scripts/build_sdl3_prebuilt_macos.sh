#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
SDL_SOURCE_DIR="${REPO_ROOT}/third_party/SDL3"
BUILD_ROOT="${REPO_ROOT}/build"
OUTPUT_ROOT="${REPO_ROOT}/prebuilt/SDL3/macos/arm64"

build_sdl3() {
    local config="$1"
    local output_dir="$2"
    local build_dir="${BUILD_ROOT}/prebuilt-sdl3-${output_dir}"
    local install_dir="${BUILD_ROOT}/prebuilt-sdl3-${output_dir}-install"

    cmake -S "${SDL_SOURCE_DIR}" -B "${build_dir}" \
        -DSDL_SHARED=OFF \
        -DSDL_STATIC=ON \
        -DSDL_TEST_LIBRARY=OFF \
        -DSDL_TESTS=OFF \
        -DSDL_EXAMPLES=OFF \
        -DCMAKE_BUILD_TYPE="${config}"

    cmake --build "${build_dir}" -j8
    rm -rf "${install_dir}"
    cmake --install "${build_dir}" --prefix "${install_dir}"

    mkdir -p "${OUTPUT_ROOT}/${output_dir}/lib"
    cp "${install_dir}/lib/libSDL3.a" "${OUTPUT_ROOT}/${output_dir}/lib/"
}

build_sdl3 "Release" "release"
build_sdl3 "Debug" "debug"

rm -rf "${OUTPUT_ROOT}/include"
mkdir -p "${OUTPUT_ROOT}/include"
cp -R "${BUILD_ROOT}/prebuilt-sdl3-release-install/include/SDL3" "${OUTPUT_ROOT}/include/"
