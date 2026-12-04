cmake_minimum_required(VERSION 3.16)

project(MikroBase
    VERSION 0.1.0
    DESCRIPTION "High-performance multi-owner RADIUS server for MikroTik routers"
    LANGUAGES C CXX
)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "MikroBase supports Linux only (netRector uses epoll)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# help
#   git submodule update --init --depth 1
#   scripts/BuildBoringSsl.sh                            (once: static BoringSSL into libs/boringssl)
#   scripts/BuildPostgresClient.sh                       (once: static libpq into libs/postgres)
#   scripts/BuildSqlite.sh                               (optional: own static SQLite into libs/sqlite)
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build -j"$(nproc)"
#   ctest --test-dir build --output-on-failure
option(MIKROBASE_STATIC "Link the MikroBase executable fully static (portable binary)" ON)
option(MIKROBASE_BUILD_TESTS "Build the tests" ON)
option(MIKROBASE_ENABLE_TLS "HTTPS panel and RADIUS crypto (MS-CHAP, MPPE, EAP) through BoringSSL" ON)
set(MIKROBASE_BORINGSSL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libs/boringssl" CACHE PATH
    "Prefix of the static BoringSSL (include/ and lib/), built by scripts/BuildBoringSsl.sh")
set(MIKROBASE_SQLITE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libs/sqlite" CACHE PATH
    "Prefix of a static SQLite (include/ and lib/), built by scripts/BuildSqlite.sh; the system libsqlite3.a is the fallback")
set(MIKROBASE_POSTGRES_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libs/postgres" CACHE PATH
    "Prefix of the static libpq (include/ and lib/), built by scripts/BuildPostgresClient.sh")

# ---------------------------------------------------------------------------
# Third party libraries (git submodules, all linked statically)
# ---------------------------------------------------------------------------
foreach(_dep netRector RizWEB libEZRadius)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/${_dep}/CMakeLists.txt")
        message(FATAL_ERROR "third_party/${_dep} is empty: run  git submodule update --init --depth 1")
    endif()
endforeach()

if(NOT MIKROBASE_ENABLE_TLS)
    message(FATAL_ERROR "MikroBase needs BoringSSL: owner passwords are hashed with it, and the panel and MS-CHAP use it too")
endif()
if(MIKROBASE_ENABLE_TLS)
    if(NOT EXISTS "${MIKROBASE_BORINGSSL_DIR}/lib/libssl.a")
        message(FATAL_ERROR "static BoringSSL not found in ${MIKROBASE_BORINGSSL_DIR}: run scripts/BuildBoringSsl.sh (or -DMIKROBASE_ENABLE_TLS=OFF)")
    endif()
    set(BORINGSSL_DIR "${MIKROBASE_BORINGSSL_DIR}" CACHE PATH "" FORCE)
    set(RIZWEB_BORINGSSL_DIR "${MIKROBASE_BORINGSSL_DIR}" CACHE PATH "" FORCE)
endif()

set(NETRECTOR_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(NETRECTOR_ENABLE_TLS ${MIKROBASE_ENABLE_TLS} CACHE BOOL "" FORCE)
add_subdirectory(third_party/netRector EXCLUDE_FROM_ALL)

set(EZRADIUS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(EZRADIUS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(EZRADIUS_ENABLE_CRYPTO ${MIKROBASE_ENABLE_TLS} CACHE BOOL "" FORCE)
add_subdirectory(third_party/libEZRadius EXCLUDE_FROM_ALL)

set(RIZWEB_BUILD_APP OFF CACHE BOOL "" FORCE)
set(RIZWEB_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(RIZWEB_ENABLE_TLS ${MIKROBASE_ENABLE_TLS} CACHE BOOL "" FORCE)
add_subdirectory(third_party/RizWEB EXCLUDE_FROM_ALL)

# ---------------------------------------------------------------------------
# Database drivers, static only: SQLite (libsqlite3.a) and PostgreSQL (libpq.a)
# ---------------------------------------------------------------------------
set(_saved_suffixes ${CMAKE_FIND_LIBRARY_SUFFIXES})
set(CMAKE_FIND_LIBRARY_SUFFIXES .a)

# SQLite: the copy built by scripts/BuildSqlite.sh (libs/sqlite) wins over the system libsqlite3.a
find_library(MIKROBASE_SQLITE_LIB NAMES sqlite3 PATHS "${MIKROBASE_SQLITE_DIR}/lib" NO_DEFAULT_PATH)
if(MIKROBASE_SQLITE_LIB AND EXISTS "${MIKROBASE_SQLITE_DIR}/include/sqlite3.h")
    set(MIKROBASE_SQLITE_INCLUDE "${MIKROBASE_SQLITE_DIR}/include")
    message(STATUS "MikroBase: SQLite from ${MIKROBASE_SQLITE_DIR}")
else()
    unset(MIKROBASE_SQLITE_LIB CACHE)
    find_library(MIKROBASE_SQLITE_LIB NAMES sqlite3)
    find_path(MIKROBASE_SQLITE_INCLUDE NAMES sqlite3.h)
    if(NOT MIKROBASE_SQLITE_LIB OR NOT MIKROBASE_SQLITE_INCLUDE)
        message(FATAL_ERROR "static SQLite not found: run scripts/BuildSqlite.sh (or install libsqlite3-dev)")
    endif()
    message(STATUS "MikroBase: SQLite from the system (${MIKROBASE_SQLITE_LIB})")
endif()

find_library(MIKROBASE_PQ_LIB NAMES pq PATHS "${MIKROBASE_POSTGRES_DIR}/lib" NO_DEFAULT_PATH)
find_library(MIKROBASE_PGCOMMON_LIB NAMES pgcommon_shlib PATHS "${MIKROBASE_POSTGRES_DIR}/lib" NO_DEFAULT_PATH)
find_library(MIKROBASE_PGPORT_LIB NAMES pgport_shlib PATHS "${MIKROBASE_POSTGRES_DIR}/lib" NO_DEFAULT_PATH)
if(NOT MIKROBASE_PQ_LIB OR NOT MIKROBASE_PGCOMMON_LIB OR NOT MIKROBASE_PGPORT_LIB
        OR NOT EXISTS "${MIKROBASE_POSTGRES_DIR}/include/libpq-fe.h")
    message(FATAL_ERROR "static libpq not found in ${MIKROBASE_POSTGRES_DIR}: run scripts/BuildPostgresClient.sh")
endif()

set(CMAKE_FIND_LIBRARY_SUFFIXES ${_saved_suffixes})

add_library(MikroBaseDrivers INTERFACE)
target_include_directories(MikroBaseDrivers SYSTEM INTERFACE
    "${MIKROBASE_SQLITE_INCLUDE}"
    "${MIKROBASE_POSTGRES_DIR}/include")
# libpq needs the _shlib variants of libpgcommon and libpgport after it on the link line
target_link_libraries(MikroBaseDrivers INTERFACE
    "${MIKROBASE_PQ_LIB}" "${MIKROBASE_PGCOMMON_LIB}" "${MIKROBASE_PGPORT_LIB}"
    "${MIKROBASE_SQLITE_LIB}" ${CMAKE_DL_LIBS} m)

# ---------------------------------------------------------------------------
# MikroBase core library and executable
# ---------------------------------------------------------------------------
file(GLOB_RECURSE MIKROBASE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
list(FILTER MIKROBASE_SOURCES EXCLUDE REGEX "/src/main\\.cpp$")

# The web UI (ui/) is compiled into the executable
find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB_RECURSE MIKROBASE_UI_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ui/*")
set(MIKROBASE_UI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ui")
set(MIKROBASE_PANEL_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/PanelAssets.cpp")
set(MIKROBASE_PORTAL_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/PortalAssets.cpp")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_command(OUTPUT "${MIKROBASE_PANEL_CPP}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/EmbedAssets.py" "${MIKROBASE_PANEL_CPP}"
            RegisterPanelAssets "/res=${MIKROBASE_UI_DIR}/shared/res" "/=${MIKROBASE_UI_DIR}/panel"
    DEPENDS ${MIKROBASE_UI_FILES} "${CMAKE_CURRENT_SOURCE_DIR}/scripts/EmbedAssets.py" VERBATIM)
add_custom_command(OUTPUT "${MIKROBASE_PORTAL_CPP}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/EmbedAssets.py" "${MIKROBASE_PORTAL_CPP}"
            RegisterPortalAssets "/res=${MIKROBASE_UI_DIR}/shared/res" "/=${MIKROBASE_UI_DIR}/portal"
    DEPENDS ${MIKROBASE_UI_FILES} "${CMAKE_CURRENT_SOURCE_DIR}/scripts/EmbedAssets.py" VERBATIM)

add_library(MikroBaseCore STATIC ${MIKROBASE_SOURCES} "${MIKROBASE_PANEL_CPP}" "${MIKROBASE_PORTAL_CPP}")
target_include_directories(MikroBaseCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_include_directories(MikroBaseCore SYSTEM PUBLIC "${MIKROBASE_BORINGSSL_DIR}/include")
target_link_libraries(MikroBaseCore PUBLIC MikroBaseDrivers EZRadius RizWEB netRector
    "${MIKROBASE_BORINGSSL_DIR}/lib/libcrypto.a")
# GCC 13 reports false 'maybe-uninitialized' warnings for std::variant<..., std::string> at -O2
target_compile_options(MikroBaseCore PRIVATE -Wall -Wextra -Wno-maybe-uninitialized)

add_executable(MikroBase src/main.cpp)
target_link_libraries(MikroBase PRIVATE MikroBaseCore)
set_target_properties(MikroBase PROPERTIES OUTPUT_NAME mikrobase)
if(MIKROBASE_STATIC)
    target_link_options(MikroBase PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(MIKROBASE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

install(TARGETS MikroBase RUNTIME DESTINATION bin)
