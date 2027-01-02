cmake_minimum_required(VERSION 3.30)
project(app-launcher VERSION 0.1.3 LANGUAGES CXX RC)

set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT ProgramDatabase)

option(APP_LAUNCHER_DEV "Separate hotkey, window class and data directory, builds the tests" OFF)

set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)

include(FetchContent)
FetchContent_Declare(win32ui
    GIT_REPOSITORY https://github.com/nohuto/win32-ui.git
    GIT_TAG 49a997a116eb1c16070b552ddfca86aacbd6f599
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(win32ui)

win32ui_app_settings(launcher_settings
    _WIN32_WINNT=0x0A00
    WINVER=0x0A00
    NTDDI_VERSION=0x0A00000C
    $<$<BOOL:${APP_LAUNCHER_DEV}>:APP_LAUNCHER_DEV=1>
)

add_library(launcher_parts STATIC
    src/catalog/apps_folder.cpp
    src/catalog/catalog_file.cpp
    src/helper/helper_process.cpp
    src/helper/shell_launch.cpp
    src/helper/update_check.cpp
    src/match/fuzzy_score.cpp
    src/match/launch_history.cpp
    src/palette/context_menus.cpp
    src/palette/palette_window.cpp
    src/palette/result_row.cpp
    src/preferences/preferences.cpp
    src/preferences/settings_dialog.cpp
)
target_include_directories(launcher_parts PUBLIC src)
target_link_libraries(launcher_parts PUBLIC launcher_settings win32ui dwmapi)
target_compile_definitions(launcher_parts PRIVATE APP_LAUNCHER_VERSION_TEXT=L"${PROJECT_VERSION}")
if (APP_LAUNCHER_DEV AND CMAKE_GENERATOR MATCHES "Visual Studio")
    target_compile_options(launcher_parts PRIVATE /analyze /analyze:external-)
endif()

add_executable(app-launcher WIN32 src/main.cpp resources/app.rc)
target_link_libraries(app-launcher PRIVATE launcher_parts delayimp)
target_link_options(app-launcher PRIVATE /MANIFEST:NO /DELAYLOAD:shell32.dll /DELAYLOAD:ole32.dll /DELAYLOAD:userenv.dll
    /DELAYLOAD:comdlg32.dll /DELAYLOAD:oleacc.dll /DELAYLOAD:oleaut32.dll /DELAYLOAD:winhttp.dll /DELAYLOAD:bcrypt.dll)
if (NOT CMAKE_CXX_FLAGS MATCHES "/fsanitize=address")
    target_link_options(app-launcher PRIVATE /DEPENDENTLOADFLAG:0x800)
endif()
target_compile_definitions(app-launcher PRIVATE
    APP_LAUNCHER_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    APP_LAUNCHER_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    APP_LAUNCHER_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    APP_LAUNCHER_VERSION_STRING="${PROJECT_VERSION}"
)

if (APP_LAUNCHER_DEV)
    enable_testing()
    add_subdirectory(tests)
endif()
