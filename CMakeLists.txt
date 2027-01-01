# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 DFD (dfdx047)
# Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

cmake_minimum_required(VERSION 3.24)
project(dfdx047-ai VERSION 1.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Quick
    QuickControls2
    Network
    Multimedia
    Svg
    Test
)
find_package(SQLite3 REQUIRED)
find_package(KF6WindowSystem QUIET)

qt_standard_project_setup(REQUIRES 6.5)

set(DFDX_CORE_SOURCES
    src/core/AppSettings.h
    src/core/AppSettings.cpp
    src/core/ChatTitleGenerator.h
    src/core/ChatTitleGenerator.cpp
    src/core/Database.h
    src/core/Database.cpp
    src/core/MarkdownExporter.h
    src/core/MarkdownExporter.cpp
    src/core/MemoryManager.h
    src/core/MemoryManager.cpp
    src/core/MessageModel.h
    src/core/MessageModel.cpp
    src/core/SvgIconProvider.h
    src/core/SvgIconProvider.cpp
    src/core/DiffUtil.h
    src/core/DiffUtil.cpp
    src/core/ActivityTracker.h
    src/core/ActivityTracker.cpp
    src/core/ArtifactPreviewServer.h
    src/core/ArtifactPreviewServer.cpp
    src/core/FileExporter.h
    src/core/FileExporter.cpp
    src/core/ArtifactManager.h
    src/core/ArtifactManager.cpp
    src/core/QmlSandboxBridge.h
    src/core/QmlSandboxBridge.cpp
    src/core/AppController.h
    src/core/AppController.cpp
    src/platform/PlatformBridge.h
    src/platform/PlatformBridge.cpp
    src/platform/NativeFileDialog.h
    src/platform/NativeFileDialog.cpp
    src/platform/LinuxPlatform.h
    src/platform/LinuxPlatform.cpp
    src/platform/MacPlatform.h
    src/platform/MacPlatform.cpp
    src/network/HubClient.h
    src/network/HubClient.cpp
    src/studio/StudioController.h
    src/studio/StudioController.cpp
    src/network/SseParser.h
    src/network/SseParser.cpp
    src/network/LlmClient.h
    src/network/LlmClient.cpp
    src/network/HtmlToMarkdown.h
    src/network/HtmlToMarkdown.cpp
    src/network/WebTools.h
    src/network/WebTools.cpp
    src/stt/AudioRecorder.h
    src/stt/AudioRecorder.cpp
    src/stt/WhisperWorker.h
    src/stt/WhisperWorker.cpp
    src/stt/SpeechController.h
    src/stt/SpeechController.cpp
    src/agent/ToolRegistry.h
    src/agent/ToolRegistry.cpp
    src/agent/AgentRunner.h
    src/agent/AgentRunner.cpp
    src/server/ModelScanner.h
    src/server/ModelScanner.cpp
    src/server/ServerManager.h
    src/server/ServerManager.cpp
    src/server/UpdateManager.h
    src/server/UpdateManager.cpp
    src/server/BenchParser.h
    src/server/BenchParser.cpp
    src/server/BenchRunner.h
    src/server/BenchRunner.cpp
    src/server/BackupManager.h
    src/server/BackupManager.cpp
)

add_library(dfdx047_core STATIC ${DFDX_CORE_SOURCES})
target_include_directories(dfdx047_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dfdx047_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Quick
    Qt6::Network
    Qt6::Multimedia
    Qt6::Svg
    SQLite3::SQLite3
)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "" FORCE)
    qt_add_executable(dfdx047-ai MACOSX_BUNDLE
        src/main.cpp
        resources/resources.qrc
    )
    set_target_properties(dfdx047-ai PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "DFDX047"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.dfdx047.ai"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    )
else()
    qt_add_executable(dfdx047-ai
        src/main.cpp
        resources/resources.qrc
    )
endif()

set_source_files_properties(src/qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(dfdx047-ai
    URI DFDX047
    VERSION 1.0
    QML_FILES
        src/qml/Theme.qml
        src/qml/GlassSurface.qml
        src/qml/AppIcon.qml
        src/qml/OutlineIcon.qml
        src/qml/SmoothWheelHandler.qml
        src/qml/FastScroll.qml
        src/qml/StyledScrollBar.qml
        src/qml/UiButton.qml
        src/qml/UiTextField.qml
        src/qml/UiCheckBox.qml
        src/qml/UiSwitch.qml
        src/qml/DarkComboBox.qml
        src/qml/DarkSpinBox.qml
        src/qml/Main.qml
        src/qml/Sidebar.qml
        src/qml/EngineSwitcherPopover.qml
        src/qml/MoveChatPopover.qml
        src/qml/StudioView.qml
        src/qml/ChatView.qml
        src/qml/MarkdownBlocksView.qml
        src/qml/MessageBubble.qml
        src/qml/ToolCallCard.qml
        src/qml/DiffViewer.qml
        src/qml/QmlSandboxPreview.qml
        src/qml/ActivityTabView.qml
        src/qml/ArtifactsTabView.qml
        src/qml/RightInspectorPanel.qml
        src/qml/ComposerBar.qml
        src/qml/AttachFileDialog.qml
        src/qml/SaveArtifactDialog.qml
        src/qml/ProjectsMemoriesView.qml
        src/qml/ServerView.qml
        src/qml/BenchChart.qml
        src/qml/BenchmarksView.qml
        src/qml/UpdatesView.qml
        src/qml/BackupIdeasView.qml
        src/qml/SettingsView.qml
)

target_compile_definitions(dfdx047-ai PRIVATE DFDX047_VERSION="${PROJECT_VERSION}")
target_link_libraries(dfdx047-ai PRIVATE
    dfdx047_core
    Qt6::QuickControls2
    Qt6::Svg
)
if(KF6WindowSystem_FOUND)
    target_compile_definitions(dfdx047-ai PRIVATE DFDX047_HAS_KWINDOWSYSTEM=1)
    target_link_libraries(dfdx047-ai PRIVATE KF6::WindowSystem)
endif()

if(UNIX AND NOT APPLE)
    install(TARGETS dfdx047-ai RUNTIME DESTINATION bin)
    install(FILES packaging/arch/dfdx047-ai.desktop DESTINATION share/applications)
    install(FILES resources/icons/dfdx047.svg DESTINATION share/icons/hicolor/scalable/apps RENAME dfdx047-ai.svg)
    install(PROGRAMS
        scripts/backup-dfdx047.sh
        scripts/restore-dfdx047.sh
        scripts/setup-whisper-cpu.sh
        scripts/export_worker.py
        DESTINATION share/dfdx047-ai/scripts
    )
endif()

enable_testing()

macro(dfdx_add_test target_name source_file)
    add_executable(${target_name} ${source_file})
    target_link_libraries(${target_name} PRIVATE dfdx047_core Qt6::Test)
    target_compile_definitions(${target_name} PRIVATE
        TEST_WORK_DIR="${CMAKE_BINARY_DIR}/test-tmp"
        REPO_ROOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        CMAKE_BINARY_DIR_PATH="${CMAKE_BINARY_DIR}"
    )
    add_test(NAME ${target_name} COMMAND ${target_name})
endmacro()

dfdx_add_test(test_memory_isolation tests/test_memory_isolation.cpp)
dfdx_add_test(test_sse_parser tests/test_sse_parser.cpp)
dfdx_add_test(test_web_tools tests/test_web_tools.cpp)
dfdx_add_test(test_stt_lifecycle tests/test_stt_lifecycle.cpp)
dfdx_add_test(test_bench_parser tests/test_bench_parser.cpp)
dfdx_add_test(test_backup_restore tests/test_backup_restore.cpp)
dfdx_add_test(test_artifacts tests/test_artifacts.cpp)
dfdx_add_test(test_preview_server tests/test_preview_server.cpp)
dfdx_add_test(test_export_files tests/test_export_files.cpp)
dfdx_add_test(test_activity_tracker tests/test_activity_tracker.cpp)
dfdx_add_test(test_ui_e2e tests/test_ui_e2e.cpp)
target_sources(test_ui_e2e PRIVATE resources/resources.qrc)
dfdx_add_test(test_responsiveness_and_recovery tests/test_responsiveness_and_recovery.cpp)
dfdx_add_test(test_context_autocompact tests/test_context_autocompact.cpp)
dfdx_add_test(test_multimodal_hub_studio tests/test_multimodal_hub_studio.cpp)
dfdx_add_test(test_move_chat_and_smart_titles tests/test_move_chat_and_smart_titles.cpp)
dfdx_add_test(test_message_actions_v140 tests/test_message_actions_v140.cpp)
dfdx_add_test(test_glimmer_parity_v141 tests/test_glimmer_parity_v141.cpp)

add_executable(dfdx047_live_eval EXCLUDE_FROM_ALL tests/live_eval_tool.cpp)
target_link_libraries(dfdx047_live_eval PRIVATE dfdx047_core)
