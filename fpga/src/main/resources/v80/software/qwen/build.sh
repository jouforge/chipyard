#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=$(mkdir -p "${1:?supply an output directory}" && cd "$1" && pwd)
tests=${GEMMINI_TESTS:-$(realpath "$here/../../../../../../../generators/gemmini/software/gemmini-rocc-tests")}
rev=dd4623a74f0c85e6b1dd9ee99a92b9c67cac3708
mkdir -p "$out/src"
cp "$here"/{CMakeLists.txt,pack-weights.cpp,run.cpp,v80-profile.h,v80-qwen-proj.h,v80-tile.h,v80-tile.c} "$out/src"
llama="$out/src/llama.cpp"
if [[ ! -e "$llama/.git" ]]; then
    git clone --no-checkout "${LLAMA_REPO:-https://github.com/ggml-org/llama.cpp}" "$llama"
fi
git -C "$llama" checkout --detach "$rev"
for patch in llama.patch profile.patch packed-mmap.patch; do
    if git -C "$llama" apply --check "$here/$patch"; then
        git -C "$llama" apply "$here/$patch"
    else
        git -C "$llama" apply -R --check "$here/$patch"
    fi
done
cc=$(command -v "${RISCV_CC:-riscv64-unknown-linux-gnu-gcc}")
cxx=$(command -v "${RISCV_CXX:-riscv64-unknown-linux-gnu-g++}")
cat >"$out/rv64.cmake" <<CMAKE
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR riscv64)
set(CMAKE_C_COMPILER "$cc")
set(CMAKE_CXX_COMPILER "$cxx")
set(CMAKE_C_FLAGS_INIT "-march=rv64gc -mabi=lp64d")
set(CMAKE_CXX_FLAGS_INIT "-march=rv64gc -mabi=lp64d")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
CMAKE
common=(-G Ninja -S "$out/src" -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF
        -DGGML_OPENMP=OFF -DGGML_NATIVE=OFF -DGGML_LLAMAFILE=OFF -DGGML_CPU_REPACK=OFF
        -DGGML_BACKEND_DL=OFF -DGGML_CCACHE=OFF -DLLAMA_BUILD_COMMON=OFF -DLLAMA_BUILD_UI=OFF
        -DLLAMA_OPENSSL=OFF)
cmake "${common[@]}" -B "$out/host"
cmake "${common[@]}" -B "$out/rv" -DCMAKE_TOOLCHAIN_FILE="$out/rv64.cmake" \
    -DV80_GEMMINI=ON -DGEMMINI_TESTS="$tests" -DGGML_RVV=OFF -DGGML_RV_ZFH=OFF \
    -DGGML_RV_ZVFH=OFF -DGGML_RV_ZICBOP=OFF -DGGML_RV_ZIHINTPAUSE=OFF -DGGML_RV_ZBA=OFF
for target in rv host; do
    cmake --build "$out/$target" --parallel "${JOBS:-6}" --target v80-qwen
done

cmake --build "$out/host" --target v80-pack-weights
