cmake_minimum_required(VERSION 3.22)

project(cutefish-EVA
    VERSION 0.1.0
    DESCRIPTION "Cutefish OS Native AI Agent"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(GNUInstallDirs)
option(BUILD_GUI "Build Cutefish EVA GUI (requires Cutefish::Toolkit)" OFF)
option(BUILD_TESTING "Build unit tests" ON)

find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)

find_package(CutefishToolkit QUIET)
if(NOT TARGET Cutefish::ToolkitBase)
    set(CUTEFISH_TOOLKIT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../cutefish-toolkit"
        CACHE PATH "Path to cutefish-toolkit source tree")
    if(NOT EXISTS "${CUTEFISH_TOOLKIT_DIR}/src/base/CMakeLists.txt")
        message(FATAL_ERROR
            "Cutefish::ToolkitBase not found. Install CutefishToolkit or set CUTEFISH_TOOLKIT_DIR.")
    endif()
    pkg_check_modules(Systemd REQUIRED IMPORTED_TARGET libsystemd)
    pkg_check_modules(Icu REQUIRED IMPORTED_TARGET icu-uc icu-i18n)
    add_subdirectory("${CUTEFISH_TOOLKIT_DIR}/src/base" "${CMAKE_CURRENT_BINARY_DIR}/toolkit-base")
    target_include_directories(cutefish-toolkit-base PUBLIC "${CUTEFISH_TOOLKIT_DIR}/src")
    target_link_libraries(cutefish-toolkit-base PUBLIC PkgConfig::Systemd PkgConfig::Icu Threads::Threads)
endif()

set(FRAMEWORK_CLIENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../cutefish-framework/clients/aistudio")
if(EXISTS "${FRAMEWORK_CLIENT_DIR}/aistudio.cpp")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/framework-include/cutefish")
    file(CREATE_LINK "${FRAMEWORK_CLIENT_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/framework-include/cutefish/aistudio" SYMBOLIC)
endif()

add_library(cutefish-eva-core STATIC
    src/core/tool_registry.cpp
    src/core/os_tools.cpp
    src/core/rag_index.cpp
    src/core/voice_io.cpp
    src/core/llm_client.cpp
    src/core/agent_session.cpp
)

target_include_directories(cutefish-eva-core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(cutefish-eva-core
    PUBLIC
        Cutefish::ToolkitBase
        Threads::Threads
)

add_executable(cutefish-eva-cli
    src/cli/main.cpp
)
target_link_libraries(cutefish-eva-cli PRIVATE cutefish-eva-core)

install(TARGETS cutefish-eva-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(BUILD_GUI OR TARGET Cutefish::Toolkit)
    if(NOT TARGET Cutefish::Toolkit)
        message(FATAL_ERROR "BUILD_GUI=ON requires Cutefish::Toolkit (build/install cutefish-toolkit first)")
    endif()
    add_executable(cutefish-eva-gui
        src/gui/main.cpp
        "${FRAMEWORK_CLIENT_DIR}/aistudio.cpp"
    )
    target_include_directories(cutefish-eva-gui PRIVATE
        "${CMAKE_CURRENT_BINARY_DIR}/framework-include"
    )
    target_link_libraries(cutefish-eva-gui PRIVATE cutefish-eva-core Cutefish::Toolkit)
    install(TARGETS cutefish-eva-gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

if(BUILD_TESTING)
    enable_testing()
    add_executable(cutefish-eva-tests
        tests/test_eva.cpp
    )
    target_link_libraries(cutefish-eva-tests PRIVATE cutefish-eva-core)
    add_test(NAME eva_tests COMMAND cutefish-eva-tests)

    # Also verify settings/src/pages/ai/aisettings.cpp compiles against Cutefish::ToolkitBase.
    set(SETTINGS_AI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../settings/src/pages/ai")
    if(EXISTS "${SETTINGS_AI_DIR}/aisettings.cpp")
        add_library(cutefish-settings-ai-check STATIC
            "${SETTINGS_AI_DIR}/aisettings.cpp"
        )
        target_include_directories(cutefish-settings-ai-check PUBLIC
            "${CMAKE_CURRENT_SOURCE_DIR}/../settings/src"
        )
        target_link_libraries(cutefish-settings-ai-check PUBLIC Cutefish::ToolkitBase)
    endif()
endif()
