# vetra-aa: Android Auto engine (USB and wireless) built on aasdk.
cmake_minimum_required(VERSION 3.16)
project(vetra-aa CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# aasdk (opencardev fork, GPL-3.0) is built in-tree against the system protobuf.
set(AASDK_TEST OFF CACHE BOOL "" FORCE)
set(SKIP_BUILD_PROTOBUF ON CACHE BOOL "" FORCE)
set(SKIP_BUILD_ABSL ON CACHE BOOL "" FORCE)
find_package(Protobuf REQUIRED)   # defines protobuf::protoc for aasdk/protobuf
add_subdirectory(aasdk EXCLUDE_FROM_ALL)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
pkg_check_modules(LIBUSB REQUIRED IMPORTED_TARGET libusb-1.0)
find_package(Boost REQUIRED COMPONENTS system json)
find_package(Threads REQUIRED)

add_executable(vetra-aa
    src/main.cpp
    src/ShellLink.cpp
    src/Session.cpp
    src/Wireless.cpp
)
target_include_directories(vetra-aa PRIVATE ../../protocol aasdk/include)
target_compile_options(vetra-aa PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations)
target_link_libraries(vetra-aa PRIVATE aasdk aap_protobuf PkgConfig::SYSTEMD PkgConfig::LIBUSB Boost::system Boost::json Threads::Threads)
# The two aasdk libraries sit next to the binary in /usr/lib/vetra.
set_target_properties(vetra-aa PROPERTIES INSTALL_RPATH "$ORIGIN" BUILD_WITH_INSTALL_RPATH OFF)

install(TARGETS vetra-aa RUNTIME DESTINATION lib/vetra)
install(TARGETS aasdk aap_protobuf LIBRARY DESTINATION lib/vetra)
