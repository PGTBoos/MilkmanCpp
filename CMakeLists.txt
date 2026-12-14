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

add_executable(milkman
    src/main.cpp
    src/console.cpp
    src/httpclient.cpp
    src/logentry.cpp
    src/filters.cpp
    src/report.cpp)

target_link_libraries(milkman PRIVATE CURL::libcurl nlohmann_json::nlohmann_json ${PUGIXML_TARGET})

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
