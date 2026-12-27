message("MCP build!")

project(YALC C CXX)

set (CMAKE_CXX_STANDARD 23)

include("${PROJECT_SOURCE_DIR}/pythonAnimations/animations.cmake")
add_subdirectory(pythonAnimations/py_implementation/embed_micropython/)

set(JSON_BuildTests OFF CACHE INTERNAL "")
add_subdirectory("system/mcp/json")

include_directories("system/common")
include_directories("system/mcp")

list(APPEND "MCP_SRC" "system/common/converts.cpp")
list(APPEND "MCP_SRC" "system/mcp/Time.cpp")
list(APPEND "MCP_SRC" "system/mcp/MemoryDisplay.cpp")
list(APPEND "MCP_SRC" "system/mcp/UnixSocketServer.cpp")
list(APPEND "MCP_SRC" "system/mcp/commands/CommandDispatcher.cpp")
list(APPEND "MCP_SRC" "system/mcp/commands/RunCommand.cpp")
list(APPEND "MCP_SRC" "system/mcp/commands/SkipCommand.cpp")
list(APPEND "MCP_SRC" "system/mcp/commands/GetParametersCommand.cpp")
list(APPEND "MCP_SRC" "system/mcp/commands/SetParameterCommand.cpp")
list(APPEND "MCP_SRC" "system/mcp/commands/GetInputsCommand.cpp")
list(APPEND "MCP_SRC" "system/mcp/commands/SetInputCommand.cpp")
list(APPEND "MCP_SRC" "system/mcp/commands/ReloadScriptCommand.cpp")
list(APPEND "MCP_SRC" "system/mcp/commands/QuitCommand.cpp")
list(APPEND "MCP_SRC" "pythonAnimations/AnimationEngine.cpp")

add_executable(animationServer "system/mcp/animationServer.cpp" ${MCP_SRC})
add_dependencies(animationServer generate_animation_headers)

target_include_directories(animationServer PUBLIC
                          "${PROJECT_BINARY_DIR}"
                          "${PROJECT_SOURCE_DIR}/pythonAnimations/py_implementation/embed_micropython/micropython_embed"
                          )
target_link_libraries(animationServer PUBLIC micropython_embed stdc++exp nlohmann_json::nlohmann_json)