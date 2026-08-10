cmake_minimum_required(VERSION 3.16)
project(aip VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 查找依赖
find_package(yaml-cpp REQUIRED)
find_package(Threads REQUIRED)

# 头文件路径
include_directories(${CMAKE_SOURCE_DIR}/include)
include_directories(${YAML_CPP_INCLUDE_DIRS})

# 核心引擎库
set(ENGINE_SOURCES
    src/engine/result.cpp
    src/engine/params.cpp
    src/engine/register.cpp
    src/engine/executor.cpp
    src/engine/inspect.cpp
    src/engine/truncate.cpp
    src/engine/marshal.cpp
    src/engine/workspace.cpp
    src/engine/global.cpp
)

# 指令库
set(COMMANDS_SOURCES
    src/commands/make_command.cpp
    src/commands/read_command.cpp
    src/commands/write_command.cpp
    src/commands/delete_command.cpp
    src/commands/append_command.cpp
    src/commands/list_command.cpp
    src/commands/copy_command.cpp
    src/commands/move_command.cpp
    src/commands/rename_command.cpp
    src/commands/tree_command.cpp
    src/commands/stat_command.cpp
    src/commands/find_command.cpp
    src/commands/replace_command.cpp
    src/commands/insert_command.cpp
    src/commands/zip_command.cpp
    src/commands/unzip_command.cpp
    src/commands/execute_command.cpp
    src/commands/fetch_command.cpp
    src/commands/daemon_command.cpp
    src/commands/when_command.cpp
    src/commands/run_command.cpp
    src/commands/regex_command.cpp
    src/commands/length_command.cpp
    src/commands/knowledge_command.cpp
    src/commands/task_command.cpp
    src/commands/pipe_command.cpp
    src/commands/chat_command.cpp
    src/commands/chmod_command.cpp
    src/commands/chown_command.cpp
    src/commands/uname_command.cpp
    src/commands/terminal_command.cpp
)

# 配置库
set(CONFIGURE_SOURCES
    src/configure/configure.cpp
)

# 日志库
set(LOGGER_SOURCES
    src/logger/logger.cpp
)

# CLI工具
add_executable(aip
    server/aip.cpp
    ${ENGINE_SOURCES}
    ${COMMANDS_SOURCES}
    ${CONFIGURE_SOURCES}
    ${LOGGER_SOURCES}
)

# WebSocket服务
add_executable(aip_ws
    server/aip_ws.cpp
    ${ENGINE_SOURCES}
    ${COMMANDS_SOURCES}
    ${CONFIGURE_SOURCES}
    ${LOGGER_SOURCES}
)

target_link_libraries(aip
    ${YAML_CPP_LIBRARIES}
    Threads::Threads
)

target_link_libraries(aip_ws
    ${YAML_CPP_LIBRARIES}
    Threads::Threads
)

# 安装
install(TARGETS aip aip_ws DESTINATION bin)