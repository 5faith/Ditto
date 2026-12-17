add_executable(ditto main.cpp)
target_link_libraries(ditto PRIVATE ditto_ui ditto_platform ditto_core)
target_compile_definitions(ditto PRIVATE
    DITTO_SOURCE_RESOURCES_DIR="${CMAKE_SOURCE_DIR}/resources"
)
target_include_directories(ditto PRIVATE ../platform/include)

if(WIN32)
    set_target_properties(ditto PROPERTIES WIN32_EXECUTABLE TRUE OUTPUT_NAME "RDitto")
elseif(APPLE)
    set_target_properties(ditto PROPERTIES
        OUTPUT_NAME "RDitto"
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "RDitto"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.rditto.app"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    )
endif()
