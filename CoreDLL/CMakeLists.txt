cmake_minimum_required(VERSION 3.15)
project(SirBranteCore VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(SirBranteCore SHARED
    src/dllmain.cpp
    src/GameHooks.cpp
    src/MonoResolver.cpp
    src/IPCHandler.cpp
)

# MinHook (pre-built x64 lib in vendor/)
target_include_directories(SirBranteCore PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/vendor/minhook/include
)
target_link_libraries(SirBranteCore PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/vendor/minhook/lib/minhook.x64.lib
)

# Static MSVC runtime
if(MSVC)
    set_property(TARGET SirBranteCore PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set_target_properties(SirBranteCore PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../bin"
)
