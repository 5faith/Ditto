find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

add_library(ditto_ui STATIC
    include/ditto/ui/app_service.h
    src/app_service.cpp
    include/ditto/ui/main_window.h
    src/main_window.cpp
    include/ditto/ui/quick_paste_dialog.h
    src/quick_paste_dialog.cpp
    include/ditto/ui/settings_dialog.h
    src/settings_dialog.cpp
    include/ditto/ui/application.h
    src/application.cpp
)

target_include_directories(ditto_ui PUBLIC include)
target_link_libraries(ditto_ui PUBLIC Qt6::Widgets ditto_core ditto_platform)
