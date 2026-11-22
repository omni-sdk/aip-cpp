@echo off
cd /d "%~dp0"
echo Compiling AIP C++ STRESS test...
g++ -std=c++17 -I./src ^
    ./test/test_stress.cpp ^
    ./src/engine/common.cpp ^
    ./src/engine/executor.cpp ^
    ./src/engine/global.cpp ^
    ./src/engine/marshal.cpp ^
    ./src/engine/params.cpp ^
    ./src/engine/register.cpp ^
    ./src/engine/result.cpp ^
    ./src/engine/truncate.cpp ^
    ./src/engine/workspace.cpp ^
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
    ./src/commands/pipe_command.cpp ^
    ./src/commands/regex_command.cpp ^
    ./src/commands/length_command.cpp ^
    ./src/commands/uname_command.cpp ^
    ./src/commands/config_command.cpp ^
    ./src/commands/workspace_command.cpp ^
    ./src/commands/chmod_command.cpp ^
    ./src/commands/chown_command.cpp ^
    ./src/commands/execute_command.cpp ^
    ./src/commands/terminal_command.cpp ^
    ./src/commands/daemon_command.cpp ^
    ./src/commands/when_command.cpp ^
    ./src/commands/run_command.cpp ^
    ./src/commands/fetch_command.cpp ^
    ./src/commands/ftp_command.cpp ^
    ./src/commands/ssh_command.cpp ^
    ./src/commands/task_command.cpp ^
    ./src/commands/knowledge_command.cpp ^
    ./src/commands/zip_command.cpp ^
    ./src/commands/unzip_command.cpp ^
    ./src/commands/sys_power_command.cpp ^
    ./src/configure/configure.cpp ^
    ./src/logger/logger.cpp ^
    -o ./test/test_stress.exe
if %ERRORLEVEL% EQU 0 (
    echo Build succeeded.
    echo Running stress tests...
    .\test\test_stress.exe
) else (
    echo Build failed with error code %ERRORLEVEL%.
)