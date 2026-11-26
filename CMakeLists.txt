cmake_minimum_required(VERSION 3.16)

project(CRLF VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network Svg)

# windres mangles quoted paths containing spaces (this project lives under
# "OneDrive - Quantalytix"), so hand it a space-free path relative to the
# build directory instead of the absolute <SOURCE>. The project's only .rc
# is the icon script, which needs no includes or defines.
if(MINGW)
    file(RELATIVE_PATH APP_ICON_RC_RELATIVE
         "${CMAKE_BINARY_DIR}" "${CMAKE_SOURCE_DIR}/resources/app_icon.rc")
    set(CMAKE_RC_COMPILE_OBJECT
        "<CMAKE_RC_COMPILER> --use-temp-file -O coff ${APP_ICON_RC_RELATIVE} <OBJECT>")
endif()

# libvterm 0.3.3 (MIT). The screen for the interactive shell.
add_library(vterm STATIC
    third_party/libvterm/src/encoding.c
    third_party/libvterm/src/keyboard.c
    third_party/libvterm/src/mouse.c
    third_party/libvterm/src/parser.c
    third_party/libvterm/src/pen.c
    third_party/libvterm/src/screen.c
    third_party/libvterm/src/state.c
    third_party/libvterm/src/unicode.c
    third_party/libvterm/src/vterm.c
)
target_include_directories(vterm
    PUBLIC third_party/libvterm/include
    PRIVATE third_party/libvterm/src
)
set_target_properties(vterm PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC OFF
)
if(NOT MSVC)
    target_compile_options(vterm PRIVATE -w)
endif()

# Each folder is a module, and each module below the window is a static
# library. A source file names another module's header by folder
# ("process/ProcessOrchestrator.h"), and a module links the modules it may
# include, so a source that reaches upward fails to link. docs/architecture.md
# has the allowed directions.
function(crlf_module name)
    cmake_parse_arguments(ARG "" "" "SOURCES;LINK" ${ARGN})
    add_library(${name} STATIC ${ARG_SOURCES})
    target_include_directories(${name} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(${name} PUBLIC ${ARG_LINK})
endfunction()

# Files, paths, and text on disk.
crlf_module(crlf_io
    SOURCES
        io/DocumentFile.h
        io/DocumentFile.cpp
        io/FileOperations.h
        io/FileOperations.cpp
        io/LineDiff.h
        io/LineDiff.cpp
        io/NamePattern.h
        io/NamePattern.cpp
        io/PathCompare.h
        io/PathCompare.cpp
        io/ProgramPaths.h
        io/ProgramPaths.cpp
        io/SessionStore.h
        io/SessionStore.cpp
        io/WslPath.h
        io/WslPath.cpp
    LINK Qt6::Core
)

# Where work runs and how a child process starts. No widgets.
crlf_module(crlf_process
    SOURCES
        process/CommandVariables.h
        process/CommandVariables.cpp
        process/JsonLineProcess.h
        process/JsonLineProcess.cpp
        process/ProcessLaunch.h
        process/ProcessLaunch.cpp
        process/ProcessOrchestrator.h
        process/ProcessOrchestrator.cpp
        process/ProcessRouter.h
        process/ProcessRouter.cpp
        process/UiPost.h
    LINK crlf_io
)

crlf_module(crlf_syntax
    SOURCES
        syntax/BlockData.h
        syntax/SyntaxTypes.h
        syntax/LanguageDefinition.h
        syntax/LanguageDefinition.cpp
        syntax/LanguageRegistry.h
        syntax/LanguageRegistry.cpp
        syntax/Theme.h
        syntax/Theme.cpp
        syntax/Highlighter.h
        syntax/Highlighter.cpp
        syntax/SymbolScanner.h
        syntax/SymbolScanner.cpp
    LINK crlf_io Qt6::Gui
)

# The Agent Client Protocol, the access policy, and the session. No widgets.
crlf_module(crlf_agent
    SOURCES
        agent/JsonRpc.h
        agent/JsonRpc.cpp
        agent/AcpTypes.h
        agent/AcpTypes.cpp
        agent/AgentPermissions.h
        agent/AgentPolicy.h
        agent/AgentPolicy.cpp
        agent/AgentRoster.h
        agent/AgentRoster.cpp
        agent/AgentSession.h
        agent/AgentSession.cpp
        agent/AgentTerminals.h
        agent/AgentTerminals.cpp
    LINK crlf_process
)

# Reading git's output and running git. No widgets.
crlf_module(crlf_git
    SOURCES
        git/GitTypes.h
        git/GitTypes.cpp
        git/GitParse.h
        git/GitParse.cpp
        git/GitDiscovery.h
        git/GitDiscovery.cpp
        git/GitClient.h
        git/GitClient.cpp
    LINK crlf_process
)

# The .crlf files and workspace trust. No widgets; Gui is for QKeySequence.
# An `agents` entry carries permissions, whose types are a header in agent/.
crlf_module(crlf_project
    SOURCES
        project/ProjectCommands.h
        project/ProjectCommands.cpp
        project/ProjectMerge.h
        project/ProjectMerge.cpp
        project/ProjectTrust.h
        project/ProjectTrust.cpp
        project/ProjectTrustGate.h
        project/ProjectTrustGate.cpp
        project/WorkspaceSeed.h
        project/WorkspaceSeed.cpp
    LINK crlf_process Qt6::Gui
)

crlf_module(crlf_editor
    SOURCES
        editor/ChangeMark.h
        editor/CodeEditor.h
        editor/CodeEditor.cpp
        editor/CompletionItem.h
        editor/CompletionPopup.h
        editor/CompletionPopup.cpp
        editor/Diagnostic.h
        editor/Diagnostic.cpp
        editor/FoldingLayout.h
        editor/Gutter.h
        editor/Gutter.cpp
        editor/FoldController.h
        editor/FoldController.cpp
        editor/SymbolIndex.h
        editor/SymbolIndex.cpp
        editor/ImportAliases.h
        editor/ImportAliases.cpp
        editor/ExternalLookup.h
        editor/ExternalLookup.cpp
        editor/SymbolLocation.h
        editor/TailwindNames.h
        editor/TailwindNames.cpp
    LINK crlf_syntax crlf_process Qt6::Widgets
)

crlf_module(crlf_hex
    SOURCES
        hex/HexView.h
        hex/HexView.cpp
    LINK crlf_syntax Qt6::Widgets
)

crlf_module(crlf_terminal
    SOURCES
        terminal/ConPtySession.h
        terminal/ConPtySession.cpp
        terminal/TerminalView.h
        terminal/TerminalView.cpp
        terminal/TerminalSessions.h
        terminal/TerminalSessions.cpp
        terminal/TerminalPanel.h
        terminal/TerminalPanel.cpp
    LINK crlf_io vterm Qt6::Widgets
)

# The folder tree and file icons.
crlf_module(crlf_explorer
    SOURCES
        explorer/ExplorerPanel.h
        explorer/ExplorerPanel.cpp
        explorer/ExplorerModel.h
        explorer/ExplorerModel.cpp
        explorer/FolderWatch.h
        explorer/FolderWatch.cpp
        explorer/FileIconTheme.h
        explorer/FileIconTheme.cpp
        explorer/IconThemes.h
        explorer/IconThemes.cpp
        explorer/TemplateDialog.h
        explorer/TemplateDialog.cpp
    LINK crlf_project crlf_git Qt6::Widgets Qt6::Svg
)

# The open documents and the panes around them.
crlf_module(crlf_workspace
    SOURCES
        workspace/TabWorkspace.h
        workspace/TabWorkspace.cpp
        workspace/DocumentTabBar.h
        workspace/DocumentTabBar.cpp
        workspace/DiffView.h
        workspace/DiffView.cpp
        workspace/FindBar.h
        workspace/FindBar.cpp
        workspace/ProcessesPanel.h
        workspace/ProcessesPanel.cpp
        workspace/BottomPanel.h
        workspace/BottomPanel.cpp
        workspace/OutputPanel.h
        workspace/OutputPanel.cpp
        workspace/ProblemsPanel.h
        workspace/ProblemsPanel.cpp
    LINK crlf_editor crlf_hex crlf_terminal crlf_project
)

# The window, and the part of each feature that acts on the open documents:
# its controller and its panel.
qt_add_executable(${PROJECT_NAME}
    MANUAL_FINALIZATION
    app/main.cpp
    app/MainWindow.h
    app/MainWindow.cpp
    app/ChromeStyle.h
    app/ChromeStyle.cpp
    app/WindowManager.h
    app/WindowManager.cpp
    app/SingleInstance.h
    app/SingleInstance.cpp
    app/TitleBar.h
    app/TitleBar.cpp
    app/Actions.h
    app/Actions.cpp
    app/OpenWith.h
    app/OpenWith.cpp
    services/CommandRunner.h
    services/CommandRunner.cpp
    services/CommandController.h
    services/CommandController.cpp
    services/SyntaxRunner.h
    services/SyntaxRunner.cpp
    services/SyntaxController.h
    services/SyntaxController.cpp
    services/CompletionSession.h
    services/CompletionSession.cpp
    services/CompletionController.h
    services/CompletionController.cpp
    agent/AgentHost.h
    agent/AgentHost.cpp
    agent/AgentPanel.h
    agent/AgentPanel.cpp
    agent/AgentController.h
    agent/AgentController.cpp
    agent/AgentHub.h
    agent/AgentHub.cpp
    agent/AgentDock.h
    agent/AgentDock.cpp
    agent/AgentGraphView.h
    agent/AgentGraphView.cpp
    git/SourceControl.h
    git/SourceControl.cpp
    git/SourceControlPanel.h
    git/SourceControlPanel.cpp
    git/GitController.h
    git/GitController.cpp
    project/TrustBar.h
    project/TrustBar.cpp
    project/ProjectController.h
    project/ProjectController.cpp
    resources/resources.qrc
    resources/app_icon.rc
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    crlf_workspace crlf_explorer crlf_agent crlf_git crlf_project Qt6::Widgets Qt6::Network Qt6::Svg)

# Run with: ctest --test-dir build
option(CRLF_BUILD_TESTS "Build the unit tests in tests/" ON)
if(CRLF_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()

    # One suite is tests/<name>.cpp linked against the modules it exercises.
    function(crlf_test name)
        add_executable(${name} tests/${name}.cpp)
        target_link_libraries(${name} PRIVATE ${ARGN} Qt6::Test)
        add_test(NAME ${name} COMMAND ${name})
    endfunction()

    # How paths are compared, and that a save reports whether it was written.
    crlf_test(IoTests crlf_io)

    # git output parsing, repository discovery, and the line diff.
    crlf_test(GitTests crlf_git)

    # Runs a real git against a temporary repository.
    crlf_test(GitClientTests crlf_git)

    # The access policy and the protocol messages, without a process.
    crlf_test(AgentTests crlf_agent)

    # Drives tests/fake_acp_agent.py, so it needs python on PATH.
    crlf_test(AgentSessionTests crlf_agent)
    target_compile_definitions(AgentSessionTests PRIVATE FAKE_AGENT="${CMAKE_CURRENT_SOURCE_DIR}/tests/fake_acp_agent.py")

    # The .crlf files: merging, discovery, saving, the command variables,
    # the copy into a workspace, and workspace trust.
    crlf_test(ProjectTests crlf_project)
    target_compile_definitions(ProjectTests PRIVATE
        SHIPPED_APPLICATION_FILE="${CMAKE_CURRENT_SOURCE_DIR}/resources/default.crlf")

    # The explorer's tree against a real folder: what a re-read keeps, and
    # that a change made on disk reaches the tree.
    crlf_test(ExplorerModelTests crlf_explorer)

    # Open, save, Save As, and close on the real tab strip. It reads the
    # languages and a theme from beside the program, which building the
    # application copies there, and runs without a screen.
    crlf_test(TabWorkspaceTests crlf_workspace)
    add_dependencies(TabWorkspaceTests ${PROJECT_NAME})
    set_tests_properties(TabWorkspaceTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # A definition request through a real child process,
    # tests/fake_completion_script.py, so it needs python on PATH.
    crlf_test(CompletionSessionTests crlf_process)
    target_sources(CompletionSessionTests PRIVATE services/CompletionSession.h services/CompletionSession.cpp)
    target_compile_definitions(CompletionSessionTests PRIVATE
        FAKE_COMPLETION_SCRIPT="${CMAKE_CURRENT_SOURCE_DIR}/tests/fake_completion_script.py")

    # The completion script's definition request against
    # tests/fake_language_server.py. Needs python on PATH.
    add_test(NAME AutocompleteScriptTests
        COMMAND python "${CMAKE_CURRENT_SOURCE_DIR}/tests/autocomplete_tests.py")

    # The reference agent against scripted providers. Needs python on PATH.
    add_test(NAME ReferenceAgentTests
        COMMAND python "${CMAKE_CURRENT_SOURCE_DIR}/tests/reference_agent_tests.py")
endif()
target_compile_definitions(${PROJECT_NAME} PRIVATE
    APP_NAME="${PROJECT_NAME}"
    APP_VERSION="${PROJECT_VERSION}"
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    WIN32_EXECUTABLE TRUE
)

# `cmake --install` stages a self-contained copy of the app (Qt and MinGW
# runtime DLLs included) inside the build tree; the installer packages it.
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "${CMAKE_BINARY_DIR}/dist/${PROJECT_NAME}" CACHE PATH
        "Staging directory packaged by the installer" FORCE)
endif()

include(GNUInstallDirs)
# Languages, themes, file icons, and fonts are files beside the program, not
# data inside the executable. A dev build reads them next to the exe; an
# installed copy reads them from the install folder, one level above bin.
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/resources/languages"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/styles"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/resources/themes"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/themes"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/resources/fonts"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/resources/icons"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/icons"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/resources/default.crlf"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/application.crlf"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/resources/blank.crlf"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/blank.crlf"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/resources/prices.json"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/prices.json"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/scripts"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/scripts/syntax.sh"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/scripts/syntax.sh"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/scripts/autocomplete.sh"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/scripts/autocomplete.sh"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/scripts/autocomplete.py"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/scripts/autocomplete.py"
    COMMAND ${CMAKE_COMMAND}
        "-DSRC=${CMAKE_SOURCE_DIR}/scripts/agent"
        "-DDST=$<TARGET_FILE_DIR:${PROJECT_NAME}>/scripts/agent"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/copy_python_tree.cmake"
)

install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(DIRECTORY "${CMAKE_SOURCE_DIR}/resources/languages/"
    DESTINATION styles
    FILES_MATCHING PATTERN "*.json")
install(DIRECTORY "${CMAKE_SOURCE_DIR}/resources/themes/"
    DESTINATION themes
    FILES_MATCHING PATTERN "*.json")
install(DIRECTORY "${CMAKE_SOURCE_DIR}/resources/fonts/"
    DESTINATION fonts
    FILES_MATCHING PATTERN "*.ttf" PATTERN "*.txt")
install(DIRECTORY "${CMAKE_SOURCE_DIR}/resources/icons/"
    DESTINATION icons
    FILES_MATCHING PATTERN "*.json" PATTERN "*.ttf" PATTERN "*.txt" PATTERN "*.svg" PATTERN "*.png")
# Beside styles and themes, one level above bin. These copies are only the
# seed: a run copies each one the application folder lacks into it, and that
# folder is the one the user edits, so each install may replace them.
# application.crlf sets up the shipped scripts and agents; blank.crlf sets
# nothing.
install(FILES "${CMAKE_SOURCE_DIR}/resources/default.crlf"
    DESTINATION .
    RENAME application.crlf)
install(FILES "${CMAKE_SOURCE_DIR}/resources/blank.crlf"
    "${CMAKE_SOURCE_DIR}/resources/prices.json"
    DESTINATION .)
install(FILES "${CMAKE_SOURCE_DIR}/scripts/syntax.sh"
    "${CMAKE_SOURCE_DIR}/scripts/autocomplete.sh"
    "${CMAKE_SOURCE_DIR}/scripts/autocomplete.py"
    DESTINATION scripts)
# The reference agent: its modules, the tools package, and models.json.
install(DIRECTORY "${CMAKE_SOURCE_DIR}/scripts/agent/"
    DESTINATION scripts/agent
    FILES_MATCHING PATTERN "*.py" PATTERN "*.json"
    PATTERN "__pycache__" EXCLUDE)

qt_generate_deploy_app_script(
    TARGET ${PROJECT_NAME}
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})

file(TO_NATIVE_PATH "${CMAKE_INSTALL_PREFIX}" INSTALLER_STAGING_DIR)
file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}/resources/images/CRLF_v2.ico" INSTALLER_ICON)
file(TO_NATIVE_PATH "${CMAKE_BINARY_DIR}/installer" INSTALLER_OUTPUT_DIR)
configure_file(packaging/${PROJECT_NAME}.iss.in ${CMAKE_BINARY_DIR}/${PROJECT_NAME}.iss @ONLY)

qt_finalize_executable(${PROJECT_NAME})
