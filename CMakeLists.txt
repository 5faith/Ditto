cmake_minimum_required(VERSION 3.24)
project(Ditto VERSION 4.0.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(APPLE)
    enable_language(OBJCXX)
endif()

option(DITTO_BUILD_UI "Build the Qt 6 desktop UI" ON)
option(DITTO_BUILD_TESTS "Build the unit tests" ON)

if(DITTO_BUILD_TESTS)
    include(CTest)
    enable_testing()
endif()

add_subdirectory(core)
add_subdirectory(platform)

if(DITTO_BUILD_UI)
    add_subdirectory(ui)
    add_subdirectory(app)
endif()

if(DITTO_BUILD_TESTS)
    add_subdirectory(tests)
endif()

install(DIRECTORY resources/Language DESTINATION share/ditto)
install(DIRECTORY resources/Themes DESTINATION share/ditto)
if(TARGET ditto)
    install(TARGETS ditto
        RUNTIME DESTINATION .
        BUNDLE DESTINATION .
    )
endif()
