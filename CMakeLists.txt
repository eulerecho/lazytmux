cmake_minimum_required(VERSION 3.24)

project(lazytmux
    VERSION 0.4.0
    DESCRIPTION "Modern-C++ TUI for tmux"
    LANGUAGES CXX
)

option(LAZYTMUX_BUILD_TESTS "Build tests" ON)
option(LAZYTMUX_BUILD_EXAMPLES "Build examples" OFF)
option(LAZYTMUX_ENABLE_ASAN "Enable AddressSanitizer" OFF)
option(LAZYTMUX_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)
option(LAZYTMUX_ENABLE_TSAN "Enable ThreadSanitizer" OFF)
option(LAZYTMUX_ENABLE_COVERAGE "Enable compiler coverage instrumentation" OFF)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_COLOR_DIAGNOSTICS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(LazytmuxWarnings)
include(LazytmuxSanitizers)
include(LazytmuxCoverage)
include(GNUInstallDirs)

find_package(nlohmann_json CONFIG REQUIRED)
find_package(ftxui CONFIG REQUIRED)
find_package(utf8proc CONFIG REQUIRED)

# Conan Center has not yet packaged toml++ 3.5.2.
include(FetchContent)
FetchContent_Declare(tomlplusplus
    URL https://github.com/marzer/tomlplusplus/archive/refs/tags/v3.5.2.tar.gz
    URL_HASH SHA256=d1fda591467cdf06f61ccf977cafca726c23a383445cbf3c41c1ba2457d6af17
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(tomlplusplus)

add_library(lazytmux_core STATIC)
add_library(lazytmux::core ALIAS lazytmux_core)

target_sources(lazytmux_core
    PRIVATE
        src/cmdmode/commands.cpp
        src/cmdmode/action.cpp
        src/cmdmode/parse.cpp
        src/action_guards.cpp
        src/action_handlers.cpp
        src/actions.cpp
        src/ansi.cpp
        src/app.cpp
        src/app_state.cpp
        src/cli.cpp
        src/cli_commands.cpp
        src/colors.cpp
        src/config.cpp
        src/error.cpp
        src/exec.cpp
        src/filter.cpp
        src/frecency.cpp
        src/frecency_rank.cpp
        src/frecency_store.cpp
        src/keybinds.cpp
        src/keybindings_config.cpp
        src/io/process.cpp
        src/nesting.cpp
        src/panels/panes.cpp
        src/panels/sessions.cpp
        src/panels/snapshots.cpp
        src/panels/status.cpp
        src/panels/windows.cpp
        src/proc.cpp
        src/snapshots/list.cpp
        src/snapshots/ops.cpp
        src/snapshots/restore.cpp
        src/snapshots/save.cpp
        src/snapshots/timestamp.cpp
        src/templates.cpp
        src/text.cpp
        src/tmux/commands.cpp
        src/tmux/discovery.cpp
        src/tmux/ids.cpp
        src/tmux/parse.cpp
        src/tmux/query_cache.cpp
        src/tmux/run.cpp
        src/tmux/socket.cpp
        src/tui.cpp
        src/ui/action.cpp
        src/ui/app.cpp
        src/ui/focus.cpp
        src/ui/ftxui_key.cpp
        src/ui/keybinds.cpp
        src/ui/notifications.cpp
        src/ui/panel.cpp
        src/ui/popup.cpp
        src/ui/popups/confirm.cpp
        src/ui/popups/help.cpp
        src/ui/popups/input.cpp
        src/views/main.cpp
        src/version.cpp
        src/zoxide.cpp
)

target_include_directories(lazytmux_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(lazytmux_core
    PUBLIC
        ftxui::component
    PRIVATE
        utf8proc::utf8proc
        nlohmann_json::nlohmann_json
        tomlplusplus::tomlplusplus
)

target_compile_features(lazytmux_core PUBLIC cxx_std_23)
lazytmux_apply_warnings(lazytmux_core)
lazytmux_apply_sanitizers(lazytmux_core)
lazytmux_apply_coverage(lazytmux_core)

add_executable(lazytmux src/main.cpp)
set_target_properties(lazytmux PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
target_link_libraries(lazytmux PRIVATE lazytmux::core)
target_compile_features(lazytmux PRIVATE cxx_std_23)
lazytmux_apply_warnings(lazytmux)
lazytmux_apply_sanitizers(lazytmux)
lazytmux_apply_coverage(lazytmux)

install(TARGETS lazytmux
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)
install(FILES LICENSE README.md DESTINATION "${CMAKE_INSTALL_DOCDIR}")
install(DIRECTORY docs/ DESTINATION "${CMAKE_INSTALL_DOCDIR}/docs")
string(TOUPPER "${CMAKE_BUILD_TYPE}" lazytmux_dependency_config)
install(FILES "${tomlplusplus_SOURCE_DIR}/LICENSE"
    DESTINATION "${CMAKE_INSTALL_DOCDIR}/licenses/tomlplusplus")
foreach(dependency IN ITEMS ftxui nlohmann_json utf8proc)
    set(license_dir "${${dependency}_PACKAGE_FOLDER_${lazytmux_dependency_config}}/licenses")
    if(NOT IS_DIRECTORY "${license_dir}")
        message(FATAL_ERROR "Missing Conan license directory for ${dependency}: ${license_dir}")
    endif()
    install(DIRECTORY "${license_dir}/"
        DESTINATION "${CMAKE_INSTALL_DOCDIR}/licenses/${dependency}")
endforeach()

if(LAZYTMUX_BUILD_TESTS)
    find_package(GTest CONFIG REQUIRED)
    enable_testing()
    include(GoogleTest)

    add_executable(test_scaffold
        tests/test_action_guards.cpp
        tests/test_action_handlers.cpp
        tests/test_actions.cpp
        tests/test_ansi.cpp
        tests/test_app_assembly.cpp
        tests/test_cmdmode.cpp
        tests/test_app_state.cpp
        tests/test_cli.cpp
        tests/test_cli_commands.cpp
        tests/test_colors.cpp
        tests/test_confirm_popup.cpp
        tests/test_config.cpp
        tests/test_error.cpp
        tests/test_exec.cpp
        tests/test_filter.cpp
        tests/test_frecency.cpp
        tests/test_frecency_rank.cpp
        tests/test_frecency_store.cpp
        tests/test_help_popup.cpp
        tests/test_ids.cpp
        tests/test_input_popup.cpp
        tests/test_keybinds.cpp
        tests/test_list_picker_popup.cpp
        tests/test_main_view.cpp
        tests/test_nesting.cpp
        tests/test_parse.cpp
        tests/test_panes_panel.cpp
        tests/test_panel_base.cpp
        tests/test_panel_composition.cpp
        tests/test_proc.cpp
        tests/test_process.cpp
        tests/test_query_cache.cpp
        tests/test_snapshot_list.cpp
        tests/test_snapshot_ops.cpp
        tests/test_snapshot_restore.cpp
        tests/test_snapshots_panel.cpp
        tests/test_smoke.cpp
        tests/test_sessions_panel.cpp
        tests/test_status_panel.cpp
        tests/test_socket_discovery.cpp
        tests/test_socket.cpp
        tests/test_templates.cpp
        tests/test_tmux_commands.cpp
        tests/test_tmux_run.cpp
        tests/test_timestamp.cpp
        tests/test_tui.cpp
        tests/test_windows_panel.cpp
        tests/test_types.cpp
        tests/test_ui_action.cpp
        tests/test_ui_app.cpp
        tests/test_ui_focus.cpp
        tests/test_ui_keybinds.cpp
        tests/test_ui_notifications.cpp
        tests/test_ui_popup.cpp
        tests/test_zoxide.cpp
    )
    target_link_libraries(test_scaffold
        PRIVATE
            lazytmux::core
            GTest::gtest
            GTest::gtest_main
    )
    target_compile_features(test_scaffold PRIVATE cxx_std_23)
    lazytmux_apply_warnings(test_scaffold)
    lazytmux_apply_sanitizers(test_scaffold)
    lazytmux_apply_coverage(test_scaffold)

    gtest_discover_tests(test_scaffold
        DISCOVERY_MODE PRE_TEST
    )

    add_executable(test_ftxui_smoke
        tests/test_ftxui_smoke.cpp
    )
    target_link_libraries(test_ftxui_smoke
        PRIVATE
            ftxui::dom
            ftxui::screen
            GTest::gtest
            GTest::gtest_main
    )
    target_compile_features(test_ftxui_smoke PRIVATE cxx_std_23)
    lazytmux_apply_warnings(test_ftxui_smoke)
    lazytmux_apply_sanitizers(test_ftxui_smoke)
    lazytmux_apply_coverage(test_ftxui_smoke)

    gtest_discover_tests(test_ftxui_smoke
        DISCOVERY_MODE PRE_TEST
    )

    add_executable(test_ui_vertical_slice
        tests/test_ui_vertical_slice.cpp
    )
    target_include_directories(test_ui_vertical_slice
        PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/examples"
    )
    target_link_libraries(test_ui_vertical_slice
        PRIVATE
            ftxui::component
            GTest::gtest
            GTest::gtest_main
    )
    target_compile_features(test_ui_vertical_slice PRIVATE cxx_std_23)
    lazytmux_apply_warnings(test_ui_vertical_slice)
    lazytmux_apply_sanitizers(test_ui_vertical_slice)
    lazytmux_apply_coverage(test_ui_vertical_slice)

    gtest_discover_tests(test_ui_vertical_slice
        DISCOVERY_MODE PRE_TEST
    )

    add_executable(test_live_tmux
        tests/test_live_tmux.cpp
    )
    target_link_libraries(test_live_tmux
        PRIVATE
            lazytmux::core
            GTest::gtest
            GTest::gtest_main
    )
    target_compile_features(test_live_tmux PRIVATE cxx_std_23)
    target_compile_definitions(test_live_tmux
        PRIVATE
            LAZYTMUX_BINARY_PATH="$<TARGET_FILE:lazytmux>"
            LAZYTMUX_EXPECTED_VERSION="${PROJECT_VERSION}"
    )
    add_dependencies(test_live_tmux lazytmux)
    lazytmux_apply_warnings(test_live_tmux)
    lazytmux_apply_sanitizers(test_live_tmux)
    lazytmux_apply_coverage(test_live_tmux)

    gtest_discover_tests(test_live_tmux
        DISCOVERY_MODE PRE_TEST
        PROPERTIES LABELS live TIMEOUT 45
    )
endif()

if(LAZYTMUX_BUILD_EXAMPLES)
    add_executable(lazytmux_ui_vertical_slice
        examples/ui_vertical_slice.cpp
    )
    target_link_libraries(lazytmux_ui_vertical_slice
        PRIVATE
            ftxui::component
    )
    target_compile_features(lazytmux_ui_vertical_slice PRIVATE cxx_std_23)
    lazytmux_apply_warnings(lazytmux_ui_vertical_slice)
    lazytmux_apply_sanitizers(lazytmux_ui_vertical_slice)
    lazytmux_apply_coverage(lazytmux_ui_vertical_slice)

    add_executable(lazytmux_framework_demo
        examples/framework_demo.cpp
    )
    target_link_libraries(lazytmux_framework_demo
        PRIVATE
            lazytmux::core
    )
    target_compile_features(lazytmux_framework_demo PRIVATE cxx_std_23)
    lazytmux_apply_warnings(lazytmux_framework_demo)
    lazytmux_apply_sanitizers(lazytmux_framework_demo)
    lazytmux_apply_coverage(lazytmux_framework_demo)

    add_executable(lazytmux_popups_demo
        examples/popups_demo.cpp
    )
    target_link_libraries(lazytmux_popups_demo
        PRIVATE
            lazytmux::core
    )
    target_compile_features(lazytmux_popups_demo PRIVATE cxx_std_23)
    lazytmux_apply_warnings(lazytmux_popups_demo)
    lazytmux_apply_sanitizers(lazytmux_popups_demo)
    lazytmux_apply_coverage(lazytmux_popups_demo)

    add_executable(lazytmux_panels_demo
        examples/panels_demo.cpp
    )
    target_link_libraries(lazytmux_panels_demo
        PRIVATE
            lazytmux::core
    )
    target_compile_features(lazytmux_panels_demo PRIVATE cxx_std_23)
    lazytmux_apply_warnings(lazytmux_panels_demo)
    lazytmux_apply_sanitizers(lazytmux_panels_demo)
    lazytmux_apply_coverage(lazytmux_panels_demo)

    add_custom_target(examples
        DEPENDS
            lazytmux_framework_demo
            lazytmux_panels_demo
            lazytmux_popups_demo
            lazytmux_ui_vertical_slice
    )
endif()
