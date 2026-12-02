cmake_minimum_required(VERSION 3.19)

project(foc_tools
    VERSION 0.1.0
    DESCRIPTION "FOC 无刷电机上位机控制与可视化工具"
    LANGUAGES C CXX)

# ----------------------------------------------------------------------------
# 基本设置
# ----------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# ----------------------------------------------------------------------------
# 共享协议库 (纯 C, PC 与固件共用的编解码)
# ----------------------------------------------------------------------------
add_library(foc_link STATIC firmware_reference/foc_link.c)
target_include_directories(foc_link PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/firmware_reference)
set_target_properties(foc_link PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ----------------------------------------------------------------------------
# Qt6
# ----------------------------------------------------------------------------
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets SerialPort Network Charts Test)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# ----------------------------------------------------------------------------
# foc_core: 非 GUI 逻辑静态库 (core/transport/link/sim) — 供主程序与测试复用
# ----------------------------------------------------------------------------
file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/transport/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/link/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/sim/*.cpp)

if(CORE_SOURCES)
    add_library(foc_core STATIC ${CORE_SOURCES})
    target_include_directories(foc_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(foc_core PUBLIC
        foc_link Qt6::Core Qt6::Network Qt6::SerialPort)
    set_target_properties(foc_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

# ----------------------------------------------------------------------------
# 主程序 (源文件齐备后自动构建)
# ----------------------------------------------------------------------------
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)
    file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/widgets/*.cpp)

    qt_add_executable(foc-tools src/main.cpp ${APP_SOURCES})

    # 资源文件(主题/图标)存在时纳入
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/resources/resources.qrc)
        target_sources(foc-tools PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/resources/resources.qrc)
    endif()

    target_include_directories(foc-tools PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src)

    target_link_libraries(foc-tools PRIVATE
        foc_core
        Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Charts)

    set_target_properties(foc-tools PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE OFF)

    # ------------------------------------------------------------------------
    # 安装规则 (供 CPack 打 deb)
    # ------------------------------------------------------------------------
    include(GNUInstallDirs)
    install(TARGETS foc-tools RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/packaging/foc-tools.desktop)
        install(FILES packaging/foc-tools.desktop
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)
    endif()
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/packaging/foc-tools.png)
        install(FILES packaging/foc-tools.png
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/256x256/apps)
    endif()
    install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/docs/protocol.md
                  ${CMAKE_CURRENT_SOURCE_DIR}/README.md
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/foc-tools OPTIONAL)

    # 版权文件 (Debian 要求)
    install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/foc-tools RENAME copyright)

    # 压缩的 changelog (Debian 要求)
    find_program(GZIP_TOOL gzip)
    if(GZIP_TOOL AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/packaging/changelog)
        add_custom_command(
            OUTPUT ${CMAKE_BINARY_DIR}/changelog.gz
            COMMAND ${GZIP_TOOL} -9 -n -c
                    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/changelog
                    > ${CMAKE_BINARY_DIR}/changelog.gz
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/packaging/changelog
            VERBATIM)
        add_custom_target(gen_changelog ALL DEPENDS ${CMAKE_BINARY_DIR}/changelog.gz)
        install(FILES ${CMAKE_BINARY_DIR}/changelog.gz
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/foc-tools)
    endif()

    # man 手册页 (gzip 后安装)
    if(GZIP_TOOL AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/packaging/foc-tools.1)
        add_custom_command(
            OUTPUT ${CMAKE_BINARY_DIR}/foc-tools.1.gz
            COMMAND ${GZIP_TOOL} -9 -n -c
                    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/foc-tools.1
                    > ${CMAKE_BINARY_DIR}/foc-tools.1.gz
            DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/packaging/foc-tools.1
            VERBATIM)
        add_custom_target(gen_manpage ALL DEPENDS ${CMAKE_BINARY_DIR}/foc-tools.1.gz)
        install(FILES ${CMAKE_BINARY_DIR}/foc-tools.1.gz
                DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
    endif()
endif()

# ----------------------------------------------------------------------------
# 测试
# ----------------------------------------------------------------------------
enable_testing()
add_subdirectory(tests)

# ----------------------------------------------------------------------------
# CPack (.deb)
# ----------------------------------------------------------------------------
set(CPACK_PACKAGE_NAME "foc-tools")
set(CPACK_PACKAGE_VENDOR "foc_tools")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "FOC brushless motor host control & visualization tool")
set(CPACK_PACKAGE_CONTACT "foc-tools maintainer <maintainer@example.com>")
set(CPACK_STRIP_FILES ON)

set(CPACK_GENERATOR "DEB")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "foc-tools maintainer <maintainer@example.com>")
set(CPACK_DEBIAN_PACKAGE_SECTION "electronics")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
# 规范的 Debian 文件名: foc-tools_0.1.0_amd64.deb
set(CPACK_DEBIAN_FILE_NAME "DEB-DEFAULT")
# 自动根据链接的 .so 推导 Qt 运行时依赖
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# 安装后刷新桌面/图标缓存
set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/postinst;${CMAKE_CURRENT_SOURCE_DIR}/packaging/postrm")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
"FOC brushless motor host-side tool.\n Control (forward/reverse/stop/position/velocity/torque), real-time\n telemetry charts, a 2D FOC dashboard and a PID tuner with step-response\n analysis. Talks to ESP32/STM32 over serial or WiFi (TCP).")

include(CPack)
