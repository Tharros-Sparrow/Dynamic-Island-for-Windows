cmake_minimum_required(VERSION 3.20)
project(Dynamic-Island-for-Windows VERSION 0.4.0 LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "Dynamic-Island-for-Windows requires Windows.")
endif()

enable_language(RC)

configure_file(src/app.rc.in app.rc @ONLY)
configure_file(src/app.manifest.in app.manifest @ONLY)
configure_file(src/app.ico app.ico COPYONLY)
set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/app.rc" APPEND PROPERTY OBJECT_DEPENDS
    "${CMAKE_CURRENT_BINARY_DIR}/app.ico"
    "${CMAKE_CURRENT_BINARY_DIR}/app.manifest"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app_resources.h"
)

add_executable(${PROJECT_NAME} WIN32
    src/main.cpp
    src/audio_mixer.cpp
    src/bloody_osd.cpp
    src/bloody_receiver.cpp
    src/island_panel.cpp
    src/island_view.cpp
    src/media_favorites.cpp
    src/media_player.cpp
    src/notification_inbox.cpp
    src/notification_reply.cpp
    src/settings.cpp
    src/telegram_reply.cpp
    src/vendor_batteries.cpp
    src/whatsapp_reply.cpp
    src/windows_banners.cpp
    src/windows_toast.cpp
    src/window_manager.cpp
    src/wireless_batteries.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/app.rc"
)
target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_20)
target_compile_definitions(${PROJECT_NAME} PRIVATE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN WINVER=0x0A00 _WIN32_WINNT=0x0A00
)
target_link_libraries(${PROJECT_NAME} PRIVATE user32 gdi32 gdiplus dwmapi shell32 ole32 uuid comctl32 runtimeobject shcore
    cfgmgr32 bluetoothapis bthprops hid oleaut32 advapi32)

add_executable(island-whatsapp-host WIN32 src/whatsapp_reply_host.cpp)
target_compile_features(island-whatsapp-host PRIVATE cxx_std_20)
target_compile_definitions(island-whatsapp-host PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN WINVER=0x0A00 _WIN32_WINNT=0x0A00)
add_custom_target(zen_whatsapp_extension ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/integrations/zen-whatsapp"
        "$<TARGET_FILE_DIR:island-whatsapp-host>/zen-whatsapp"
    DEPENDS island-whatsapp-host
    VERBATIM
)
add_dependencies(${PROJECT_NAME} zen_whatsapp_extension)

if(MSVC)
    set_property(TARGET ${PROJECT_NAME} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    set_property(TARGET island-whatsapp-host PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_options(${PROJECT_NAME} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4;/utf-8>)
    target_compile_options(island-whatsapp-host PRIVATE /W4 /utf-8)
    target_link_options(${PROJECT_NAME} PRIVATE /MANIFEST:NO)
else()
    target_compile_options(${PROJECT_NAME} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>)
    target_compile_options(island-whatsapp-host PRIVATE -Wall -Wextra -Wpedantic)
    if(MINGW)
        target_link_options(${PROJECT_NAME} PRIVATE -municode -static-libgcc -static-libstdc++)
        target_link_options(island-whatsapp-host PRIVATE -municode -static-libgcc -static-libstdc++)
        get_filename_component(mingw_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        if(EXISTS "${mingw_bin}/libwinpthread-1.dll")
            add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${mingw_bin}/libwinpthread-1.dll" "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
                VERBATIM
            )
            install(FILES "${mingw_bin}/libwinpthread-1.dll" DESTINATION .)
        endif()
    endif()
endif()

install(TARGETS ${PROJECT_NAME} island-whatsapp-host RUNTIME DESTINATION .)
install(DIRECTORY integrations/zen-whatsapp DESTINATION .)

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
include(CPack)
