# Linux: the hakux-game program (native/app/linux_main.c), one game a run.
if(NOT ANDROID)
  add_executable(hakux-game
    "${CMAKE_CURRENT_SOURCE_DIR}/app/linux_main.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/linux_keys.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/linux_pad_ui.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/linux_pads.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/linux_ui.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/pad_map.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/pad_sdl.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/session.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/touch_pad.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/present.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/ui/canvas.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/ui/draw.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/ui/menu.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/ui/runfile.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/ui/stb.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/vsync_linux.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/vklayer.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/vkdriver.c"
  )
  target_link_libraries(hakux-game PRIVATE hakux_native hakux_hle SDL3::SDL3)
  target_include_directories(hakux-game PRIVATE "${NC_DEPS}/stb")
  set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/app/ui/stb.c" PROPERTIES COMPILE_OPTIONS -w)
  target_link_options(hakux-game PRIVATE -Wl,--gc-sections)
  # The release brings its libSDL3 beside the program, and no C++ library: the
  # image's may be older.
  target_link_options(hakux-game PRIVATE -static-libstdc++ -static-libgcc)
  set_target_properties(hakux-game PROPERTIES INSTALL_RPATH "$ORIGIN")
  target_compile_options(hakux-game PRIVATE -Wall -Wno-unused-parameter)
  install(TARGETS hakux-game RUNTIME DESTINATION lib)
  return()
endif()

# The hakuX app's native core: libhakuxcore.so, loaded by NativeCoreActivity
# next to libSDL3.so. The front end (native/app) is the only thing it exports
# (SDL_main and its JNI); everything linked in statically stays hidden.

# adrenotools (NC_DEPS/adrenotools, bylaws/libadrenotools): a custom Vulkan
# driver (Turnip) for the HLE GPU, chosen in the app's settings, and
# xboxrun's "vkdriver=". Its hook libraries (libmain_hook.so and co.) ship
# next to libhakuxcore.so.
set(NC_ADRENOTOOLS "${NC_DEPS}/adrenotools")
if(EXISTS "${NC_ADRENOTOOLS}/CMakeLists.txt")
  add_subdirectory("${NC_ADRENOTOOLS}" adrenotools EXCLUDE_FROM_ALL)
endif()
if(TARGET adrenotools)
  target_link_libraries(xboxrun PRIVATE adrenotools)
  target_compile_definitions(xboxrun PRIVATE NC_ADRENOTOOLS=1)
endif()

# SDL3 comes from NC_DEPS/SDL3 (release-3.4.18, unmodified); its Java glue
# is in android/app/src/main/java/org/libsdl/app.
set(NC_SDL3 "${NC_DEPS}/SDL3")
if(NOT EXISTS "${NC_SDL3}/CMakeLists.txt")
  message(STATUS "hakuxcore: no SDL3 at ${NC_SDL3}; the app library is not built")
  return()
endif()

set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory("${NC_SDL3}" sdl3 EXCLUDE_FROM_ALL)

add_library(hakuxcore SHARED
  "${CMAKE_CURRENT_SOURCE_DIR}/app/app_main.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/app/pad_sdl.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/app/session.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/app/touch_pad.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/app/present.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/app/vsync_android.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/app/vklayer.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/app/vkdriver.c"
)
target_link_libraries(hakuxcore PRIVATE hakux_native hakux_hle SDL3::SDL3-shared android ${NC_LOG_LIB})
if(TARGET adrenotools)
  target_link_libraries(hakuxcore PRIVATE adrenotools)
  target_compile_definitions(hakuxcore PRIVATE NC_ADRENOTOOLS=1)
  add_dependencies(hakuxcore main_hook file_redirect_hook gsl_alloc_hook kgsl_context_hook hook_impl)
endif()
target_link_options(hakuxcore PRIVATE -Wl,--exclude-libs,ALL -Wl,--gc-sections)
set_target_properties(hakuxcore PROPERTIES C_VISIBILITY_PRESET hidden)
target_compile_options(hakuxcore PRIVATE -Wall -Wno-unused-parameter)
