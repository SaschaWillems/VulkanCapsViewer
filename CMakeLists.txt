# example usage:
# You must tell cmake where to find the Vulkan Headers and a loader library. For example on macOS:
#
# cmake .. -DVULKAN_LOADER_INSTALL_DIR=/Users/lunarg/VulkanSDK/1.3.230.0/macOS
# cmake --build . --config Release

cmake_minimum_required(VERSION 3.10.2)

if(WIN32)
    # Use the static runtime library? This allows Windows to link against static builds of Qt
    # Note, this has to come early in the CMakeLists.txt
    if(USE_STATIC_RT)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        message(STATUS "Vulkan Caps Viewer will link against static runtime on Windows")
    endif()
endif()

# VKCAPS_HARMONYOS asks for the HarmonyOS build: cmake/HarmonyOS.cmake supplies
# the SDK and the Qt kit, which project() reads while it loads the toolchain.
include("${CMAKE_CURRENT_LIST_DIR}/cmake/HarmonyOS.cmake")
vkcaps_harmonyos_toolchain()

project(VK_CAPS_VIEWER LANGUAGES CXX)

# Qt for HarmonyOS reports the target system as OHOS
if(CMAKE_SYSTEM_NAME STREQUAL "OHOS")
    set(OHOS TRUE)
    vkcaps_harmonyos_hvigor()
endif()


set(VKCAPS_HARMONYOS_BUNDLE_NAME "org.gpuinfo.vulkancapsviewer"
    CACHE STRING "HarmonyOS bundle name")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network QUIET)

option(USE_STATIC_RT "Use static C runtime (for when linking against static Qt libraries")


file(GLOB FILES_UI ./*.ui)

source_group("UI Files" FILES ${FILES_UI})

file(GLOB FILES_SOURCE ./*.cpp)
file(GLOB FILES_HEADER ./*.h)


if(NOT APPLE)
    set(FILES_ALL ${FILES_UI} ${FILES_SOURCE} ${FILES_HEADER} vulkancapsviewer.qrc)

    if(WIN32)
        add_executable(vulkanCapsViewer WIN32 ${FILES_ALL} ${FILES_UI})
        target_compile_definitions(vulkanCapsViewer PRIVATE _CRT_SECURE_NO_WARNINGS VK_USE_PLATFORM_WIN32_KHR NOMINMAX)
    elseif(OHOS)
        # qt_add_executable: only that target kind gets the HAP target
        qt_add_executable(vulkanCapsViewer ${FILES_ALL} ${FILES_UI})
        target_compile_definitions(vulkanCapsViewer PRIVATE VK_USE_PLATFORM_OHOS)

        # HAP metadata, read by harmonydeployqt
        set_target_properties(vulkanCapsViewer PROPERTIES
            QT_HARMONYOS_APP_BUNDLE_NAME  "${VKCAPS_HARMONYOS_BUNDLE_NAME}"
            QT_HARMONYOS_APP_NAME         "VulkanCapsViewer"
            QT_HARMONYOS_APP_LABEL        "Vulkan Caps Viewer"
            QT_HARMONYOS_APP_VENDOR       "VulkanCapsViewer"
            QT_HARMONYOS_APP_VERSION_NAME "4.14"
            QT_HARMONYOS_APP_VERSION_CODE 414
            QT_HARMONYOS_MODULE_DESCRIPTION "Vulkan hardware capability viewer"
            QT_HARMONYOS_MODULE_DEVICE_TYPES "default;tablet;2in1;phone"
            QT_HARMONYOS_ABILITY_ORIENTATION "auto_rotation"
            QT_HARMONYOS_COMPATIBLE_SDK_VERSION "6.1.0(23)"
            QT_HARMONYOS_TARGET_SDK_VERSION     "6.1.0(23)"
            QT_HARMONYOS_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ohos"
        )
    else()
        # Linux only
        add_executable(vulkanCapsViewer ${FILES_ALL} ${FILES_UI})
        if(X11)
            target_compile_definitions(vulkanCapsViewer PRIVATE  VK_USE_PLATFORM_XCB_KHR)
        endif()
        if(WAYLAND)
            find_package(Qt6 REQUIRED COMPONENTS WaylandClient)
            target_compile_definitions(vulkanCapsViewer PRIVATE  VK_USE_PLATFORM_WAYLAND_KHR)
        endif()
    endif()
else()
    # APPLE only
    set(FILES_ALL ${FILES_UI} ${FILES_SOURCE} ${FILES_HEADER} appleutils.mm vulkancapsviewer.qrc)

    add_executable(vulkanCapsViewer MACOSX_BUNDLE ${FILES_ALL} ${FILES_UI} ${CMAKE_CURRENT_SOURCE_DIR}/vulkanCapsViewer.icns)

    set_target_properties(vulkanCapsViewer PROPERTIES MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/macOS/Info.plist)
    set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/vulkanCapsViewer.icns PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
    target_compile_definitions(vulkanCapsViewer PRIVATE VK_USE_PLATFORM_MACOS_MVK)
endif()

target_compile_definitions(vulkanCapsViewer PRIVATE QT_NO_DEBUG_OUTPUT)
target_compile_definitions(vulkanCapsViewer PRIVATE QT_NO_WARNING_OUTPUT)
target_compile_definitions(vulkanCapsViewer PRIVATE VK_ENABLE_BETA_EXTENSIONS)
target_compile_definitions(vulkanCapsViewer PRIVATE QT_NETWORK_LIB)
target_compile_definitions(vulkanCapsViewer PRIVATE QT_WIDGETS_LIB)


# Define GNU standard installation directories.
include(GNUInstallDirs)
if(NOT OHOS)
    # OHOS is packaged into a HAP
    install(TARGETS vulkanCapsViewer DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

if (NOT VULKAN_HEADERS_INSTALL_DIR)
    # By default use the Vulkan-Headers submodule
    target_include_directories(vulkanCapsViewer PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Vulkan-Headers/include" "./")
else()
    target_include_directories(vulkanCapsViewer PRIVATE "${VULKAN_HEADERS_INSTALL_DIR}/include" "./")
endif()
target_compile_definitions(vulkanCapsViewer PRIVATE ${VULKANCAPSVIEWER_DEFINITIONS})

if(NOT APPLE)
    if(WIN32)
        target_link_libraries(vulkanCapsViewer Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network "${VULKAN_LOADER_INSTALL_DIR}/lib/vulkan-1.lib")
    elseif(OHOS)
        target_link_libraries(vulkanCapsViewer PRIVATE
            Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network vulkan deviceinfo_ndk.z native_image)
    else()
        # Linux...
        set(LINUX_LINK_LIBRARIES Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network "${VULKAN_LOADER_INSTALL_DIR}/lib/libvulkan.so")
        if(X11)
            find_package(X11 REQUIRED COMPONENTS xcb)
            LIST(APPEND LINUX_LINK_LIBRARIES X11::xcb)
        endif()
        if(WAYLAND)
            find_package(PkgConfig REQUIRED)
            pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
            LIST(APPEND LINUX_LINK_LIBRARIES Qt6::WaylandClient PkgConfig::WAYLAND_CLIENT)
        endif()
        target_link_libraries(vulkanCapsViewer ${LINUX_LINK_LIBRARIES})
    endif()
else()
    # APPLE
    target_link_libraries(vulkanCapsViewer "-framework Cocoa -framework QuartzCore")

    add_custom_command(TARGET vulkanCapsViewer POST_BUILD
        COMMAND cp
        "${CMAKE_CURRENT_SOURCE_DIR}/macOS/Info.plist"
        "${CMAKE_CURRENT_BINARY_DIR}/vulkanCapsViewer.app/Contents/"
        COMMENT "Copying Info.plist to vulkanCapsViewer.app...")


    set_target_properties(vulkanCapsViewer PROPERTIES SKIP_BUILD_RPATH FALSE)
    set_target_properties(vulkanCapsViewer PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE)
    set_target_properties(vulkanCapsViewer PROPERTIES INSTALL_RPATH "")
    set_target_properties(vulkanCapsViewer PROPERTIES INSTALL_RPATH_USE_LINK_PATH TRUE)
    target_link_libraries(vulkanCapsViewer Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network "${VULKAN_LOADER_INSTALL_DIR}/lib/libvulkan.1.dylib")
endif()


get_target_property(QMAKE_EXE Qt6::qmake IMPORTED_LOCATION)
get_filename_component(QT_BIN_DIR "${QMAKE_EXE}" DIRECTORY)

if(OHOS)
    # Deferred: Qt creates the HAP target from a finalizer.
    cmake_language(DEFER CALL _vkcaps_build_hap_by_default)
endif()

function(_vkcaps_build_hap_by_default)
    if(TARGET vulkanCapsViewer_make_hap)
        add_custom_target(vulkanCapsViewer_hap ALL DEPENDS vulkanCapsViewer_make_hap)
    endif()
endfunction()

