add_library(ditto_platform STATIC
    src/platform_common.cpp
    src/network.cpp
    src/secret_store.cpp
    src/sync_service.cpp
    src/platform.cpp
    src/headless/headless_platform.cpp
)

target_include_directories(ditto_platform PUBLIC include)
target_link_libraries(ditto_platform PUBLIC ditto_core)

if(WIN32)
    target_sources(ditto_platform PRIVATE src/windows/windows_platform.cpp)
    target_link_libraries(ditto_platform PRIVATE ws2_32 user32 gdi32 shell32 advapi32 ole32 crypt32)
    target_compile_definitions(ditto_platform PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
elseif(APPLE)
    target_sources(ditto_platform PRIVATE src/macos/macos_platform.mm)
    find_library(COCOA_FRAMEWORK Cocoa REQUIRED)
    find_library(CARBON_FRAMEWORK Carbon REQUIRED)
    find_library(APP_SERVICES_FRAMEWORK ApplicationServices REQUIRED)
    target_link_libraries(ditto_platform PRIVATE
        ${COCOA_FRAMEWORK} ${CARBON_FRAMEWORK} ${APP_SERVICES_FRAMEWORK})
    set_source_files_properties(src/macos/macos_platform.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
else()
    find_package(X11 QUIET)
    find_library(XFIXES_LIBRARY Xfixes)
    find_library(XTST_LIBRARY Xtst)
    if(X11_FOUND AND XFIXES_LIBRARY AND XTST_LIBRARY)
        message(STATUS "Ditto: building X11 platform backend")
        target_sources(ditto_platform PRIVATE src/linux/linux_x11.cpp)
        target_include_directories(ditto_platform PRIVATE ${X11_INCLUDE_DIR})
        target_link_libraries(ditto_platform PRIVATE ${X11_LIBRARIES} ${XFIXES_LIBRARY} ${XTST_LIBRARY})
        target_compile_definitions(ditto_platform PRIVATE DITTO_HAVE_X11)
    else()
        message(STATUS "Ditto: X11 development libraries not found, Linux backend falls back to headless")
    endif()
endif()

if(TARGET ditto_platform)
    # Ensure platform sources that include "../network_internal.h" can find it.
    target_include_directories(ditto_platform PRIVATE src)
endif()
