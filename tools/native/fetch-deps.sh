#!/usr/bin/env bash
# Fetches the core's third-party sources (android/README.md's table) into a
# folder for CMake's NC_DEPS, and the FEX fork's submodules.
#
#   tools/native/fetch-deps.sh <folder> [linux|android|tests]
#
# tests: only what the host tests need. A source already there is left alone.
set -euo pipefail
dir=${1:?usage: fetch-deps.sh <folder> [linux|android|tests]}
what=${2:-linux}
repo=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$dir"
dir=$(cd "$dir" && pwd)

# fetch <path in the folder> <git URL> <tag or full commit>
fetch() {
    local to="$dir/$1"
    [ -e "$to/.git" ] && return 0
    mkdir -p "$to"
    git -C "$to" init -q
    git -C "$to" fetch -q --depth 1 "$2" "$3"
    git -C "$to" checkout -q FETCH_HEAD
}
# as fetch, for a commit known by its first characters: the whole history
fetch_short() {
    local to="$dir/$1"
    [ -e "$to/.git" ] && return 0
    git clone -q "$2" "$to"
    git -C "$to" checkout -q "$3"
}

fetch SDL3 https://github.com/libsdl-org/SDL.git release-3.4.18
fetch_short root/subprojects/nv2a_vsh_cpu https://github.com/abaire/nv2a_vsh_cpu.git 561fe80
[ "$what" = tests ] && exit 0

fetch volk https://github.com/zeux/volk.git 1.4.304
fetch glslang https://github.com/KhronosGroup/glslang.git 16.1.0
fetch spirv_reflect https://github.com/KhronosGroup/SPIRV-Reflect.git vulkan-sdk-1.4.328.0
fetch vma https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git v3.3.0
fetch_short libslirp https://gitlab.freedesktop.org/slirp/libslirp.git 26be815b
if [ "$what" = linux ]; then
    # the NDK has its own
    fetch vulkan-headers https://github.com/KhronosGroup/Vulkan-Headers.git v1.4.328
elif [ ! -e "$dir/adrenotools/.git" ]; then
    fetch_short adrenotools https://github.com/bylaws/libadrenotools.git 8fae8ce
    git -C "$dir/adrenotools" submodule -q update --init --recursive
    git -C "$dir/adrenotools" apply "$repo/tools/native/adrenotools-kgsl-context-priority.patch"
fi

git -C "$repo" submodule -q update --init --depth 1 external/fex
git -C "$repo/external/fex" submodule -q update --init --depth 1 External/fmt External/range-v3 \
    External/rpmalloc External/unordered_dense External/xxhash Source/Common/cpp-optparse
