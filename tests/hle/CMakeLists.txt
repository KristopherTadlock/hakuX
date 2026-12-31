cmake_minimum_required(VERSION 3.20)
project(hle_host_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(NC_DEPS "D:/tools/native-deps" CACHE PATH "native core third-party sources")

add_compile_definitions(HLE_HOST_TEST=1)
include_directories(${REPO_ROOT} ${NC_DEPS}/root ${CMAKE_CURRENT_SOURCE_DIR})
if(NOT MSVC)
  add_compile_options(-Wall -Wextra -Werror -Wno-unused-parameter
                      -Wno-unused-function)
endif()

enable_testing()

# Pure modules under test. P1a appends to this list.
set(HLE_PURE_SOURCES
  ${REPO_ROOT}/hw/xbox/hle/core/xbe.c
  ${REPO_ROOT}/hw/xbox/hle/tex/xdk_res.c
  ${REPO_ROOT}/hw/xbox/hle/front/ring.c
  ${REPO_ROOT}/hw/xbox/hle/front/arena.c
  ${REPO_ROOT}/hw/xbox/hle/mem/pageuse.c
  ${REPO_ROOT}/hw/xbox/hle/tex/xg_swizzle.c
  ${REPO_ROOT}/hw/xbox/hle/shader/alpha.c
  ${REPO_ROOT}/hw/xbox/hle/shader/ff_gen.c
  ${REPO_ROOT}/hw/xbox/hle/shader/ffhw.c
  ${REPO_ROOT}/hw/xbox/hle/shader/vsh.c
  ${REPO_ROOT}/hw/xbox/hle/shader/psh.c
  ${REPO_ROOT}/hw/xbox/hle/pb/pusher.c
  ${REPO_ROOT}/native/core/cheats.c
  ${NC_DEPS}/root/subprojects/nv2a_vsh_cpu/src/nv2a_vsh_disassembler.c
)
add_library(hle_pure STATIC ${HLE_PURE_SOURCES})

function(hle_test name)
  add_executable(${name} ${name}.c)
  target_link_libraries(${name} hle_pure)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

hle_test(test_xbe)
hle_test(test_image)
hle_test(test_xdk_res)
hle_test(test_ring)
hle_test(test_arena)
hle_test(test_pageuse)
hle_test(test_vbl_flex)
hle_test(test_cuts)
hle_test(test_batch)
hle_test(test_pagescan)
hle_test(test_pusher)
hle_test(test_xg_swizzle)
hle_test(test_ffgen)
hle_test(test_vsh)
hle_test(test_ffhw)
hle_test(test_psh)
hle_test(test_alpha)
target_link_libraries(test_alpha m)
hle_test(test_apu_hrtf)
hle_test(test_cheats)
hle_test(test_linux_rules)
hle_test(test_vkcompat)
# The Linux program's in-game menu, and pictures of all of it to look at:
#   ui_shots <font.ttf> <folder>
hle_test(test_linux_ui)
target_sources(test_linux_ui PRIVATE ${REPO_ROOT}/native/app/pad_map.c ${REPO_ROOT}/native/app/ui/menu.c
  ${REPO_ROOT}/native/app/ui/runfile.c)
target_link_libraries(test_linux_ui m)
# The on-screen controller Android and Linux share
hle_test(test_touch_pad)
target_sources(test_touch_pad PRIVATE ${REPO_ROOT}/native/app/touch_pad.c)
target_link_libraries(test_touch_pad m)
add_executable(ui_shots ui_shots.c ${REPO_ROOT}/native/app/pad_map.c ${REPO_ROOT}/native/app/ui/canvas.c
  ${REPO_ROOT}/native/app/ui/draw.c ${REPO_ROOT}/native/app/ui/menu.c ${REPO_ROOT}/native/app/ui/runfile.c
  ${REPO_ROOT}/native/app/ui/stb.c)
target_include_directories(ui_shots PRIVATE ${NC_DEPS}/stb)
target_link_libraries(ui_shots m)
set_source_files_properties(${REPO_ROOT}/native/app/ui/stb.c PROPERTIES COMPILE_OPTIONS -w)
# vk/compat_map.h: the Khronos headers alone (SDL3's copy)
target_include_directories(test_vkcompat PRIVATE ${NC_DEPS}/SDL3/src/video/khronos)
target_compile_definitions(test_vkcompat PRIVATE VK_NO_PROTOTYPES)

# The shader generators live in the local tools/ (not versioned).
if(EXISTS ${REPO_ROOT}/tools/hle/scan/hle_vshgen.c)
  add_executable(hle_vshgen ${REPO_ROOT}/tools/hle/scan/hle_vshgen.c)
  target_link_libraries(hle_vshgen hle_pure)
  add_executable(hle_pshgen ${REPO_ROOT}/tools/hle/scan/hle_pshgen.c)
  target_link_libraries(hle_pshgen hle_pure)
endif()
