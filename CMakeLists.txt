cmake_minimum_required(VERSION 3.14)
project(libprom VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(PROM_ENABLE_HTTP    "Build HTTP /metrics server (requires libmicrohttpd)" ON)
option(PROM_BUILD_EXAMPLES "Build examples" ON)
option(PROM_BUILD_TESTS    "Build tests" ON)
option(BUILD_SHARED_LIBS   "Build shared library instead of static" OFF)

# ---------------------------------------------------------------------------
# Core library: prom
# ---------------------------------------------------------------------------
add_library(prom prom.c)

target_compile_definitions(prom PUBLIC _POSIX_C_SOURCE=200809L)

target_include_directories(prom
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
        $<INSTALL_INTERFACE:include>
)

set_target_properties(prom PROPERTIES
    VERSION   ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    PUBLIC_HEADER prom.h
)

# ---------------------------------------------------------------------------
# HTTP extension: prom_http (optional, requires libmicrohttpd)
# ---------------------------------------------------------------------------
if(PROM_ENABLE_HTTP)
    find_library(MHD_LIB NAMES microhttpd)
    find_path(MHD_INCLUDE microhttpd.h)

    if(MHD_LIB AND MHD_INCLUDE)
        add_library(prom_http prom_http.c)

        target_compile_definitions(prom_http PUBLIC PROM_ENABLE_HTTP)

        target_include_directories(prom_http
            PUBLIC
                $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
                $<INSTALL_INTERFACE:include>
            PRIVATE
                ${MHD_INCLUDE}
        )

        target_link_libraries(prom_http PUBLIC prom PRIVATE ${MHD_LIB})

        set_target_properties(prom_http PROPERTIES
            VERSION   ${PROJECT_VERSION}
            SOVERSION ${PROJECT_VERSION_MAJOR}
        )

        set(PROM_HAS_HTTP TRUE)
        message(STATUS "libprom: HTTP support enabled (${MHD_LIB})")
    else()
        message(WARNING "libprom: libmicrohttpd not found — HTTP support disabled")
        set(PROM_HAS_HTTP FALSE)
    endif()
else()
    set(PROM_HAS_HTTP FALSE)
    message(STATUS "libprom: HTTP support disabled by PROM_ENABLE_HTTP=OFF")
endif()

# ---------------------------------------------------------------------------
# Examples
# ---------------------------------------------------------------------------
if(PROM_BUILD_EXAMPLES)
    add_executable(example_basic examples/basic.c)
    target_link_libraries(example_basic PRIVATE prom)
    if(PROM_HAS_HTTP)
        target_link_libraries(example_basic PRIVATE prom_http)
        target_compile_definitions(example_basic PRIVATE PROM_ENABLE_HTTP)
    endif()
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(PROM_BUILD_TESTS)
    enable_testing()

    add_executable(test_render tests/test_render.c)
    target_link_libraries(test_render PRIVATE prom)

    add_test(NAME test_render COMMAND test_render)
endif()

# ---------------------------------------------------------------------------
# Install
# ---------------------------------------------------------------------------
include(GNUInstallDirs)

install(TARGETS prom
    EXPORT   libpromTargets
    ARCHIVE  DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY  DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME  DESTINATION ${CMAKE_INSTALL_BINDIR}
    PUBLIC_HEADER DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

if(PROM_HAS_HTTP)
    install(TARGETS prom_http
        EXPORT  libpromTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()

install(EXPORT libpromTargets
    FILE      libpromTargets.cmake
    NAMESPACE libprom::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libprom
)

include(CMakePackageConfigHelpers)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/libpromConfigVersion.cmake"
    VERSION       ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/libpromConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/libpromConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libprom
)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/libpromConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/libpromConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libprom
)
