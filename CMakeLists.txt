cmake_minimum_required(VERSION 3.27)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" HYPROVERVIEW_VERSION LIMIT_COUNT 1)

project(hyproverview
    DESCRIPTION "A combined workspace and window overview plugin for Hyprland"
    VERSION ${HYPROVERVIEW_VERSION}
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(HYPRO_SANITIZE "Enable ASan and UBSan for the plugin and tests" OFF)
if(HYPRO_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()

file(GLOB_RECURSE SRC CONFIGURE_DEPENDS "src/*.cpp")
list(FILTER SRC EXCLUDE REGEX "/src/core/")

find_package(PkgConfig REQUIRED)
pkg_check_modules(xkbcommon REQUIRED IMPORTED_TARGET xkbcommon)

file(GLOB CORE_SRC CONFIGURE_DEPENDS "src/core/*.cpp")
add_library(hyproverview_core STATIC ${CORE_SRC})
set_target_properties(hyproverview_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(hyproverview_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(hyproverview_core PRIVATE -Wall -Wextra)
target_link_libraries(hyproverview_core PUBLIC PkgConfig::xkbcommon)

add_library(hyproverview SHARED ${SRC})
target_compile_definitions(hyproverview PRIVATE HYPROVERVIEW_VERSION="${HYPROVERVIEW_VERSION}")
target_compile_options(hyproverview PRIVATE -Wall -Wextra -Wno-missing-field-initializers $<$<CXX_COMPILER_ID:GNU>:-fno-gnu-unique>)
target_link_libraries(hyproverview PRIVATE hyproverview_core)

find_package(Threads REQUIRED)
pkg_check_modules(glib REQUIRED IMPORTED_TARGET glib-2.0)
pkg_check_modules(deps REQUIRED IMPORTED_TARGET
    hyprland
    hyprtoolkit>=0.8.0
    cairo
    libdrm
    libinput
    libudev
    pangocairo
    pixman-1
    wayland-server
    xkbcommon
)

pkg_search_module(lua REQUIRED IMPORTED_TARGET lua55 lua5.5 lua-5.5 "lua>=5.5")

target_link_libraries(hyproverview PRIVATE rt Threads::Threads PkgConfig::deps PkgConfig::lua PkgConfig::glib)

include(CTest)
if(BUILD_TESTING)
    file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "tests/*_test.cpp")
    foreach(TEST_SOURCE IN LISTS TEST_SOURCES)
        get_filename_component(TEST_NAME "${TEST_SOURCE}" NAME_WE)
        add_executable(${TEST_NAME} "${TEST_SOURCE}")
        target_link_libraries(${TEST_NAME} PRIVATE hyproverview_core)
        target_compile_options(${TEST_NAME} PRIVATE -Wall -Wextra -Werror -UNDEBUG)
        add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
    endforeach()
    target_sources(lua_args_test PRIVATE src/lua_args.cpp)
    target_link_libraries(lua_args_test PRIVATE PkgConfig::lua PkgConfig::glib)
endif()

install(TARGETS hyproverview)
install(FILES LICENSE licenses/HYPRTASKING-BSD-3-CLAUSE.txt licenses/HYPRWINVIEW-BSD-3-CLAUSE.txt DESTINATION share/licenses/hyproverview)
