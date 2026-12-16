add_executable(ditto_tests
    test_main.cpp
    test_clip_format.cpp
    test_config_search.cpp
    test_repository.cpp
    test_crypto_resources.cpp
    test_platform.cpp
)
target_link_libraries(ditto_tests PRIVATE ditto_core ditto_platform)
target_include_directories(ditto_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(ditto_tests PRIVATE
    DITTO_TEST_RESOURCES="${CMAKE_SOURCE_DIR}/resources"
)
if(WIN32)
    target_compile_definitions(ditto_tests PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
endif()

add_test(NAME ditto_tests COMMAND ditto_tests)
set_tests_properties(ditto_tests PROPERTIES ENVIRONMENT "DITTO_PLATFORM=headless")

if(TARGET ditto_ui)
    add_executable(ditto_ui_tests
        ui_test_main.cpp
        test_ui.cpp
    )
    target_link_libraries(ditto_ui_tests PRIVATE ditto_ui ditto_core ditto_platform)
    target_include_directories(ditto_ui_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(ditto_ui_tests PRIVATE
        DITTO_TEST_RESOURCES="${CMAKE_SOURCE_DIR}/resources"
    )
    if(WIN32)
        target_compile_definitions(ditto_ui_tests PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
    endif()
    add_test(NAME ditto_ui_tests COMMAND ditto_ui_tests)
    set_tests_properties(ditto_ui_tests PROPERTIES ENVIRONMENT "DITTO_PLATFORM=headless;QT_QPA_PLATFORM=offscreen")
endif()
