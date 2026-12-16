add_library(ditto_sqlite3mc STATIC
    third_party/sqlite3mc/sqlite3mc_amalgamation.c
)
target_include_directories(ditto_sqlite3mc PUBLIC third_party/sqlite3mc)

add_library(ditto_qrencode STATIC
    third_party/qrencode/bitstream.c
    third_party/qrencode/mask.c
    third_party/qrencode/mmask.c
    third_party/qrencode/mqrspec.c
    third_party/qrencode/qrencode.c
    third_party/qrencode/qrinput.c
    third_party/qrencode/qrspec.c
    third_party/qrencode/rscode.c
    third_party/qrencode/rsecc.c
    third_party/qrencode/split.c
)
set_target_properties(ditto_qrencode PROPERTIES C_STANDARD 11)
target_include_directories(ditto_qrencode PUBLIC third_party/qrencode)
target_compile_definitions(ditto_qrencode PRIVATE HAVE_CONFIG_H)
if(NOT WIN32)
    target_compile_definitions(ditto_qrencode PRIVATE _strdup=strdup)
endif()

add_library(ditto_core STATIC
    src/clip_format.cpp
    src/database.cpp
    src/clip_repository.cpp
    src/search.cpp
    src/capture_filter.cpp
    src/config.cpp
    src/crypto.cpp
    src/theme.cpp
    src/language.cpp
    src/script.cpp
    src/qr.cpp
    third_party/encryptdecrypt/rijndael.cpp
    third_party/encryptdecrypt/sha2.cpp
)
target_include_directories(ditto_core
    PUBLIC include
    PRIVATE third_party third_party/encryptdecrypt
)
target_link_libraries(ditto_core PUBLIC ditto_sqlite3mc ditto_qrencode)
target_compile_definitions(ditto_core PRIVATE DITTO_VERSION="${PROJECT_VERSION}")

if(WIN32)
    target_compile_definitions(ditto_core PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
endif()
