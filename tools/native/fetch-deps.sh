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

# fetch_file <path in the folder> <URL> <the content's git object id>
fetch_file() {
    local to="$dir/$1"
    [ -e "$to" ] && return 0
    mkdir -p "$(dirname "$to")"
    curl -fsSL --retry 3 -o "$to.part" "$2"
    [ "$(git hash-object "$to.part")" = "$3" ] || { echo "$2: not the file expected" >&2; return 1; }
    mv "$to.part" "$to"
}
fetch SDL3 https://github.com/libsdl-org/SDL.git release-3.4.18
# xemu's copy, whose commit it is
fetch root/subprojects/nv2a_vsh_cpu https://github.com/xemu-project/nv2a_vsh_cpu.git \
    561fe80da57a881f89000256b459440c0178a7ce
# the Linux program's in-game menu (native/app/ui)
[ "$what" = android ] || fetch stb https://github.com/nothings/stb.git 21866938dc8288aec83f31bb02e655a0d3847cd7
[ "$what" = tests ] && exit 0

fetch volk https://github.com/zeux/volk.git 1.4.304
fetch glslang https://github.com/KhronosGroup/glslang.git 16.1.0
fetch spirv_reflect https://github.com/KhronosGroup/SPIRV-Reflect.git vulkan-sdk-1.4.328.0
fetch vma https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git v3.3.0
fetch libslirp https://gitlab.freedesktop.org/slirp/libslirp.git 26be815b86e8d49add8c9a8b320239b9594ff03d
if [ "$what" = linux ]; then
    # the NDK has its own
    fetch vulkan-headers https://github.com/KhronosGroup/Vulkan-Headers.git v1.4.328
    # the screens' and the in-game menu's font
    roboto=https://raw.githubusercontent.com/google/fonts/1c627bfa375fc51cf86fabeca4f6e08a95f0aa5c/ofl/roboto
    fetch_file roboto/Roboto.ttf "$roboto/Roboto%5Bwdth,wght%5D.ttf" 5522a368d9072fd88c299916e61fcff369949061
    fetch_file roboto/OFL.txt "$roboto/OFL.txt" 9c48e05a24fa2267e207ecf17560291b5621c197
elif [ ! -e "$dir/adrenotools/.git" ]; then
    fetch adrenotools https://github.com/bylaws/libadrenotools.git 8fae8ce254dfc1344527e05301e43f37dea2df80
    git -C "$dir/adrenotools" submodule -q update --init --recursive
    git -C "$dir/adrenotools" apply "$repo/tools/native/adrenotools-kgsl-context-priority.patch"
fi

git -C "$repo" submodule -q update --init --depth 1 external/fex
git -C "$repo/external/fex" submodule -q update --init --depth 1 External/fmt External/range-v3 \
    External/rpmalloc External/unordered_dense External/xxhash Source/Common/cpp-optparse
