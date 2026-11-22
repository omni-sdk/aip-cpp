@echo off
cd /d "%~dp0"
echo Compiling AIP WebSocket Server...
g++ -std=c++17 -I./src ^
    ./src/server/aip_ws.cpp ^
    ./src/server/ws_json.cpp ^
    ./src/server/ws_proto.cpp ^
    ./src/server/ws_pool.cpp ^
    ./src/server/ws_handler.cpp ^
    ./src/server/ws_api.cpp ^
    ./src/server/sha1.cpp ^
    ./src/server/base64.cpp ^
    ./src/engine/common.cpp ^
    ./src/engine/encoding.cpp ^
    ./src/engine/inspect.cpp ^
    ./src/engine/executor.cpp ^
    ./src/engine/global.cpp ^
    ./src/engine/marshal.cpp ^
    ./src/engine/params.cpp ^
    ./src/engine/register.cpp ^
    ./src/engine/result.cpp ^
    ./src/engine/truncate.cpp ^
    ./src/engine/workspace.cpp ^
    ./src/engine/monitor.cpp ^
    ./src/engine/filter.cpp ^
    ./src/engine/extract.cpp ^
    ./src/commands/make_command.cpp ^
    ./src/commands/read_command.cpp ^
    ./src/commands/write_command.cpp ^
    ./src/commands/delete_command.cpp ^
    ./src/commands/list_command.cpp ^
    ./src/commands/append_command.cpp ^
    ./src/commands/copy_command.cpp ^
    ./src/commands/move_command.cpp ^
    ./src/commands/rename_command.cpp ^
    ./src/commands/stat_command.cpp ^
    ./src/commands/tree_command.cpp ^
    ./src/commands/insert_command.cpp ^
    ./src/commands/find_command.cpp ^
    ./src/commands/replace_command.cpp ^
    ./src/commands/replace_match.cpp ^
    ./src/commands/pipe_command.cpp ^
    ./src/commands/regex_command.cpp ^
    ./src/commands/length_command.cpp ^
    ./src/commands/uname_command.cpp ^
    ./src/commands/chmod_command.cpp ^
    ./src/commands/chown_command.cpp ^
    ./src/commands/execute_command.cpp ^
    ./src/commands/execute_platform_win.cpp ^
    ./src/commands/execute_platform_unix.cpp ^
    ./src/commands/execute_log.cpp ^
    ./src/commands/terminal_command.cpp ^
    ./src/commands/terminal_platform_win.cpp ^
    ./src/commands/terminal_platform_unix.cpp ^
    ./src/commands/terminal_log.cpp ^
    ./src/commands/daemon_command.cpp ^
    ./src/commands/when_command.cpp ^
    ./src/commands/run_command.cpp ^
    ./src/commands/fetch_command.cpp ^
    ./src/commands/fetch_http.cpp ^
    ./src/commands/fetch_html_parser.cpp ^
    ./src/commands/fetch_extract.cpp ^
    ./src/commands/ftp_command.cpp ^
    ./src/commands/ftp_client.cpp ^
    ./src/commands/ssh_command.cpp ^
    ./src/commands/task_command.cpp ^
    ./src/commands/knowledge_command.cpp ^
    ./src/commands/zip_command.cpp ^
    ./src/commands/unzip_command.cpp ^
    ./src/commands/archive_zip.cpp ^
    ./src/commands/archive_tar.cpp ^
    ./src/commands/sys_power_command.cpp ^
    ./src/commands/say_command.cpp ^
    ./src/commands/version_command.cpp ^
    ./src/commands/help_command.cpp ^
    ./src/configure/configure.cpp ^
    ./src/logger/logger.cpp ^
    -lws2_32 -lwinhttp -o ./aip_ws.exe
if %ERRORLEVEL% EQU 0 (
    echo Build succeeded: aip_ws.exe
) else (
    echo Build failed with error code %ERRORLEVEL%.
)