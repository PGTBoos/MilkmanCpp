# MilkManCpp - console API tester
# Copyright (C) 2026 Peter Boos
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.16)
project(MilkManCpp CXX)

# the program is called milkman (milkman.exe on Windows), short to type

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# libcurl: system package on Linux/macOS, vcpkg on Windows
find_package(CURL REQUIRED)

# nlohmann_json and pugixml: use an installed copy if there is one, otherwise download it
include(FetchContent)

find_package(nlohmann_json 3.2 QUIET)
if(NOT nlohmann_json_FOUND)
    FetchContent_Declare(json
        URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
    FetchContent_MakeAvailable(json)
endif()

find_package(pugixml QUIET)
if(NOT pugixml_FOUND)
    FetchContent_Declare(pugixml
        GIT_REPOSITORY https://github.com/zeux/pugixml.git
        GIT_TAG v1.14)
    FetchContent_MakeAvailable(pugixml)
endif()
if(TARGET pugixml::pugixml)
    set(PUGIXML_TARGET pugixml::pugixml)
else()
    set(PUGIXML_TARGET pugixml)
endif()

# PCRE2 (regular expressions, 10.38 or newer):
# 1. its own cmake package (vcpkg), 2. pkg-config (apt, brew), 3. download and build it
find_package(PCRE2 CONFIG QUIET COMPONENTS 8BIT)
if(TARGET PCRE2::8BIT)
    set(PCRE2_TARGET PCRE2::8BIT)
else()
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(PCRE2 QUIET IMPORTED_TARGET libpcre2-8>=10.38)
    endif()
    if(TARGET PkgConfig::PCRE2)
        set(PCRE2_TARGET PkgConfig::PCRE2)
    else()
        set(PCRE2_BUILD_PCRE2GREP OFF CACHE BOOL "" FORCE)
        set(PCRE2_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(PCRE2_SUPPORT_JIT ON CACHE BOOL "" FORCE)
        set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(pcre2
            URL https://github.com/PCRE2Project/pcre2/releases/download/pcre2-10.44/pcre2-10.44.tar.gz)
        FetchContent_MakeAvailable(pcre2)
        set(PCRE2_TARGET pcre2-8-static)
    endif()
endif()

add_executable(milkman
    src/main.cpp
    src/console.cpp
    src/httpclient.cpp
    src/logentry.cpp
    src/filters.cpp
    src/regexmatch.cpp
    src/report.cpp)

target_link_libraries(milkman PRIVATE CURL::libcurl nlohmann_json::nlohmann_json ${PUGIXML_TARGET} ${PCRE2_TARGET})

if(MSVC)
    target_compile_options(milkman PRIVATE /W4 /utf-8)
else()
    target_compile_options(milkman PRIVATE -Wall -Wextra)
endif()

# copy queries.json next to the executable when it sits in the source folder
if(EXISTS ${CMAKE_SOURCE_DIR}/queries.json)
    add_custom_command(TARGET milkman POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_SOURCE_DIR}/queries.json $<TARGET_FILE_DIR:milkman>/queries.json)
endif()
