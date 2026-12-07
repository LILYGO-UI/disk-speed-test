cmake_minimum_required(VERSION 3.21)

include(cmake/LpmMetadata.cmake)
project(${LILYGO_UI_CMAKE_PROJECT_NAME} LANGUAGES C CXX)

include(GNUInstallDirs)
include(CTest)
# Match the 50 Hz panel in LVGL, the statically linked SDK, and this application.
if(NOT LILYGO_UI_PLATFORM STREQUAL "k230")
    add_compile_definitions(LV_DEF_REFR_PERIOD=20)
endif()
find_package(LilyGoUI CONFIG REQUIRED)
find_package(Threads REQUIRED)

configure_file(
    cmake/app_identity.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/app_identity.h
    @ONLY)

add_library(lilygo_ui_disk_speed_test_core STATIC
    src/pages/disk_test/disk_test_model.cpp
    src/pages/disk_test/benchmark_io.cpp
    src/pages/disk_test/storage_targets.cpp
    src/pages/disk_test/usb_mount.cpp)
target_include_directories(lilygo_ui_disk_speed_test_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_compile_options(lilygo_ui_disk_speed_test_core PRIVATE
    -Wall -Wextra -Wpedantic)
target_compile_features(lilygo_ui_disk_speed_test_core PUBLIC cxx_std_17)
target_link_libraries(lilygo_ui_disk_speed_test_core PUBLIC Threads::Threads)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_library(DISK_TEST_UDEV NAMES udev libudev.so.1)
    find_library(DISK_TEST_MOUNT NAMES mount)
    if(DISK_TEST_UDEV AND DISK_TEST_MOUNT)
        target_compile_definitions(lilygo_ui_disk_speed_test_core PRIVATE DISK_TEST_UDEV)
        target_link_libraries(lilygo_ui_disk_speed_test_core PRIVATE "${DISK_TEST_UDEV}" "${DISK_TEST_MOUNT}")
    elseif(NOT LILYGO_UI_TARGET_OS STREQUAL "buildroot")
        message(FATAL_ERROR "Linux USB volume discovery requires libudev and libmount")
    endif()
endif()

add_library(lilygo_ui_disk_speed_test_ui STATIC
    src/app.cpp
    src/components/components.cpp
    src/pages/disk_test/speed_dial.cpp
    src/pages/disk_test/mount_prompt.cpp
    src/pages/disk_test/disk_test_view.cpp
    src/pages/disk_test/disk_test_view_model.cpp)
target_include_directories(lilygo_ui_disk_speed_test_ui PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_compile_options(lilygo_ui_disk_speed_test_ui PRIVATE
    -Wall -Wextra -Wpedantic)
target_link_libraries(lilygo_ui_disk_speed_test_ui PUBLIC
    lilygo_ui_disk_speed_test_core
    LilyGoUI::Runtime)

add_executable(lilygo_ui_disk_speed_test src/main.cpp src/self_test.cpp)
target_compile_options(lilygo_ui_disk_speed_test PRIVATE
    -Wall -Wextra -Wpedantic)
target_link_libraries(lilygo_ui_disk_speed_test PRIVATE lilygo_ui_disk_speed_test_ui)
set_target_properties(lilygo_ui_disk_speed_test PROPERTIES
    OUTPUT_NAME "${LILYGO_UI_EXECUTABLE_NAME}")

configure_file(data/launcher.json.in
    ${CMAKE_CURRENT_BINARY_DIR}/${LILYGO_UI_APP_ID}.json @ONLY)
configure_file(data/application.desktop.in
    ${CMAKE_CURRENT_BINARY_DIR}/${LILYGO_UI_APP_ID}.desktop @ONLY)
configure_file(data/application.metainfo.xml.in
    ${CMAKE_CURRENT_BINARY_DIR}/${LILYGO_UI_APP_ID}.metainfo.xml @ONLY)

install(TARGETS lilygo_ui_disk_speed_test
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    COMPONENT app)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${LILYGO_UI_APP_ID}.json
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/launcher/apps
    COMPONENT app)
lilygo_ui_install_launcher_icon(
    "${LILYGO_UI_APP_ID}"
    "${CMAKE_CURRENT_SOURCE_DIR}/${LILYGO_UI_APP_ICON}")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${LILYGO_UI_APP_ID}.desktop
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications
    COMPONENT app)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${LILYGO_UI_APP_ID}.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/metainfo
    COMPONENT app)
lilygo_ui_install_font_licenses(
    "${CMAKE_INSTALL_DATAROOTDIR}/doc/${LILYGO_UI_PACKAGE_NAME}"
    app)

if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_executable(disk-speed-test-mount-fixture tests/mount_client_fixture.cpp)
    target_compile_features(disk-speed-test-mount-fixture PRIVATE cxx_std_17)
    target_compile_options(disk-speed-test-mount-fixture PRIVATE -UNDEBUG)
    add_executable(disk-speed-test-mount-tests tests/test_usb_mount.cpp src/pages/disk_test/usb_mount.cpp)
    target_include_directories(disk-speed-test-mount-tests PRIVATE src)
    target_compile_features(disk-speed-test-mount-tests PRIVATE cxx_std_17)
    target_compile_options(disk-speed-test-mount-tests PRIVATE -Wall -Wextra -Wpedantic -UNDEBUG)
    target_compile_definitions(disk-speed-test-mount-tests PRIVATE DISK_TEST_UDISKSCTL="$<TARGET_FILE:disk-speed-test-mount-fixture>")
    add_dependencies(disk-speed-test-mount-tests disk-speed-test-mount-fixture)
    add_test(NAME disk-speed-test-mount-authorization COMMAND disk-speed-test-mount-tests)

    add_executable(disk-speed-test-core-tests tests/test_core.cpp)
    target_compile_options(disk-speed-test-core-tests PRIVATE
        -Wall -Wextra -Wpedantic -UNDEBUG)
    target_link_libraries(disk-speed-test-core-tests PRIVATE
        lilygo_ui_disk_speed_test_core)
    add_test(NAME disk-speed-test-core COMMAND disk-speed-test-core-tests)

    add_executable(disk-speed-test-storage-tests tests/test_storage_targets.cpp)
    target_compile_options(disk-speed-test-storage-tests PRIVATE -Wall -Wextra -Wpedantic -UNDEBUG)
    target_link_libraries(disk-speed-test-storage-tests PRIVATE lilygo_ui_disk_speed_test_core)
    add_test(NAME disk-speed-test-storage COMMAND disk-speed-test-storage-tests)

    add_executable(disk-speed-test-view-model-tests tests/test_view_model.cpp)
    target_compile_options(disk-speed-test-view-model-tests PRIVATE
        -Wall -Wextra -Wpedantic -UNDEBUG)
    target_link_libraries(disk-speed-test-view-model-tests PRIVATE
        lilygo_ui_disk_speed_test_ui)
    add_test(NAME disk-speed-test-view-model COMMAND disk-speed-test-view-model-tests)

    add_executable(disk-speed-test-render-ui tests/render_ui.cpp)
    target_compile_options(disk-speed-test-render-ui PRIVATE
        -Wall -Wextra -Wpedantic -UNDEBUG)
    target_link_libraries(disk-speed-test-render-ui PRIVATE
        lilygo_ui_disk_speed_test_ui)
    foreach(viewport IN ITEMS portrait landscape compact)
        if(viewport STREQUAL "portrait")
            set(_width 568)
            set(_height 1232)
        elseif(viewport STREQUAL "compact")
            set(_width 480)
            set(_height 320)
        else()
            set(_width 1232)
            set(_height 568)
        endif()
        add_test(NAME disk-speed-test-render-${viewport} COMMAND disk-speed-test-render-ui
            ${_width} ${_height}
            ${CMAKE_CURRENT_BINARY_DIR}/disk-speed-test-${viewport}.ppm)
    endforeach()
endif()

if(LILYGO_UI_TARGET_OS STREQUAL "buildroot")
    set(CPACK_GENERATOR TGZ)
    set(CPACK_PACKAGE_FILE_NAME "${LILYGO_UI_PACKAGE_NAME}-${LILYGO_UI_VERSION}-${LILYGO_UI_PLATFORM}-${CMAKE_SYSTEM_PROCESSOR}")
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
else()
    set(CPACK_GENERATOR DEB)
endif()
set(CPACK_PACKAGE_NAME "${LILYGO_UI_PACKAGE_NAME}")
set(CPACK_PACKAGE_VERSION "${LILYGO_UI_VERSION}")
if(LILYGO_UI_VERSION MATCHES
   "^([0-9]+:)?([0-9]+)\\.([0-9]+)\\.([0-9]+)")
    set(CPACK_PACKAGE_VERSION_MAJOR "${CMAKE_MATCH_2}")
    set(CPACK_PACKAGE_VERSION_MINOR "${CMAKE_MATCH_3}")
    set(CPACK_PACKAGE_VERSION_PATCH "${CMAKE_MATCH_4}")
else()
    set(CPACK_PACKAGE_VERSION_MAJOR 0)
    set(CPACK_PACKAGE_VERSION_MINOR 0)
    set(CPACK_PACKAGE_VERSION_PATCH 0)
endif()
set(CPACK_PACKAGE_CONTACT "${LILYGO_UI_PACKAGE_CONTACT}")
set(CPACK_PACKAGE_VENDOR "${LILYGO_UI_PACKAGE_CONTACT}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${LILYGO_UI_APP_SUMMARY}")
set(CPACK_PACKAGE_HOMEPAGE_URL "${LILYGO_UI_APP_HOMEPAGE}")
set(CPACK_DEB_COMPONENT_INSTALL ON)
set(CPACK_SET_DESTDIR ON)
set(CPACK_COMPONENTS_ALL app)
set(CPACK_DEBIAN_APP_PACKAGE_NAME "${LILYGO_UI_PACKAGE_NAME}")
# Replace the previously installed package and its misspelled Launcher entry.
set(CPACK_DEBIAN_APP_PACKAGE_CONFLICTS "lilygo-ui-disk-sepped-test")
set(CPACK_DEBIAN_APP_PACKAGE_REPLACES "lilygo-ui-disk-sepped-test")
set(CPACK_DEBIAN_APP_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_APP_PACKAGE_DEPENDS
    "libc6, libstdc++6, libdrm2, libfreetype6, lilygo-ui-appkit-dev (>= ${LILYGO_UI_MIN_APPKIT_VERSION})")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT LILYGO_UI_TARGET_OS STREQUAL "buildroot")
    string(APPEND CPACK_DEBIAN_APP_PACKAGE_DEPENDS ", udisks2")
endif()
if(LILYGO_UI_GRAPHICS_DEBIAN_DEPENDS)
    string(APPEND CPACK_DEBIAN_APP_PACKAGE_DEPENDS
        ", ${LILYGO_UI_GRAPHICS_DEBIAN_DEPENDS}")
endif()
set(CPACK_DEBIAN_APP_PACKAGE_SECTION "utils")
if(LILYGO_UI_DEBIAN_ARCHITECTURE)
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE
        "${LILYGO_UI_DEBIAN_ARCHITECTURE}")
elseif(CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE arm64)
endif()
if("DEB" IN_LIST CPACK_GENERATOR AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    if(NOT COMMAND lilygo_ui_enable_debian_dependencies)
        message(FATAL_ERROR
            "Debian packaging requires an AppKit SDK with automatic runtime dependency analysis. "
            "Update the pinned AppKit or select a compatible SDK with "
            "-DLilyGoUI_DIR=/path/to/cm0-appkit.")
    endif()
    lilygo_ui_enable_debian_dependencies()
    if(CMAKE_CROSSCOMPILING AND CM0_BSP_VERSION STREQUAL "0.1.0" AND
       CPACK_LILYGO_ARCHITECTURE STREQUAL "arm64")
        set(CPACK_DISK_TEST_CM0_DEB_CACHE "${CMAKE_CURRENT_BINARY_DIR}/cm0-deb-cache")
        list(PREPEND CPACK_PRE_BUILD_SCRIPTS
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Cm0PackageSysroot.cmake")
    endif()
endif()
include(CPack)
