cmake_minimum_required(VERSION 3.16)
project(aip VERSION 1.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

include_directories(${CMAKE_SOURCE_DIR}/src)

set(ENGINE_SOURCES
    src/engine/common.cpp
    src/engine/encoding.cpp
    src/engine/inspect.cpp
    src/engine/result.cpp
    src/engine/params.cpp
    src/engine/register.cpp
    src/engine/executor.cpp
    src/engine/truncate.cpp
    src/engine/marshal.cpp
    src/engine/workspace.cpp
    src/engine/global.cpp
    src/engine/monitor.cpp
    src/engine/filter.cpp
    src/engine/extract.cpp
)

# config / workspace 指令按需求不实现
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
    src/commands/replace_match.cpp
    src/commands/insert_command.cpp
    src/commands/zip_command.cpp
    src/commands/unzip_command.cpp
    src/commands/archive_zip.cpp
    src/commands/archive_tar.cpp
    src/commands/execute_command.cpp
    src/commands/execute_platform_win.cpp
    src/commands/execute_platform_unix.cpp
    src/commands/execute_log.cpp
    src/commands/terminal_command.cpp
    src/commands/terminal_platform_win.cpp
    src/commands/terminal_platform_unix.cpp
    src/commands/terminal_log.cpp
    src/commands/fetch_command.cpp
    src/commands/fetch_http.cpp
    src/commands/fetch_html_parser.cpp
    src/commands/fetch_extract.cpp
    src/commands/daemon_command.cpp
    src/commands/when_command.cpp
    src/commands/run_command.cpp
    src/commands/regex_command.cpp
    src/commands/length_command.cpp
    src/commands/knowledge_command.cpp
    src/commands/task_command.cpp
    src/commands/pipe_command.cpp
    src/commands/chmod_command.cpp
    src/commands/chown_command.cpp
    src/commands/uname_command.cpp
    src/commands/sys_power_command.cpp
    src/commands/ftp_command.cpp
    src/commands/ssh_command.cpp
    src/commands/say_command.cpp
    src/commands/version_command.cpp
    src/commands/help_command.cpp
)

set(CONFIGURE_SOURCES src/configure/configure.cpp)
set(LOGGER_SOURCES src/logger/logger.cpp)

add_executable(aip src/cmd/aip.cpp ${ENGINE_SOURCES} ${COMMANDS_SOURCES}
                     ${CONFIGURE_SOURCES} ${LOGGER_SOURCES})

add_executable(aip_ws
    src/server/aip_ws.cpp
    src/server/ws_json.cpp
    src/server/ws_proto.cpp
    src/server/ws_pool.cpp
    src/server/ws_handler.cpp
    src/server/ws_api.cpp
    src/server/sha1.cpp
    src/server/base64.cpp
    ${ENGINE_SOURCES}
    ${COMMANDS_SOURCES}
    ${CONFIGURE_SOURCES}
    ${LOGGER_SOURCES}
)

if(WIN32)
    target_link_libraries(aip Threads::Threads winhttp)
    target_link_libraries(aip_ws Threads::Threads ws2_32 winhttp)
else()
    target_link_libraries(aip Threads::Threads)
    target_link_libraries(aip_ws Threads::Threads)
endif()

install(TARGETS aip aip_ws DESTINATION bin)