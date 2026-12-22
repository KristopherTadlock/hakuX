# hakuX for Linux, the app's native parts: bin/hakux (the supervisor),
# libhakuxshell.so (the window and input, on the system's SDL2) and the
# stand-ins for libraries Skia's asks for. Built by Gradle (:linuxApp:buildNative).
cmake_minimum_required(VERSION 3.20)
project(hakuxshell C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -Wno-unused-parameter -Werror=implicit-function-declaration)

add_executable(hakux hakux.c)
set_target_properties(hakux PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out")

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2>=2.24)
find_package(JNI REQUIRED COMPONENTS JVM)
add_library(hakuxshell SHARED shell_jni.c)
target_include_directories(hakuxshell PRIVATE ${JNI_INCLUDE_DIRS})
target_link_libraries(hakuxshell PRIVATE PkgConfig::SDL2 ${CMAKE_DL_LIBS})
set_target_properties(hakuxshell PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out")

# The names must be the real libraries' (shell_jni.c loadStubs).
foreach(stub gl:libGL.so.1 x11:libX11.so.6 fontconfig:libfontconfig.so.1)
  string(REPLACE ":" ";" stub "${stub}")
  list(GET stub 0 src)
  list(GET stub 1 soname)
  add_library(stub_${src} MODULE stubs/stub_${src}.c)
  target_compile_options(stub_${src} PRIVATE -Wno-builtin-declaration-mismatch)
  target_link_libraries(stub_${src} PRIVATE ${CMAKE_DL_LIBS})
  target_link_options(stub_${src} PRIVATE "-Wl,-soname,${soname}")
  set_target_properties(stub_${src} PROPERTIES PREFIX "" SUFFIX "" OUTPUT_NAME "${soname}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out/stubs")
endforeach()
