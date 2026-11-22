@echo off
cd /d "%~dp0"
echo ============================================
echo  AIP-CPP 全量构建
echo ============================================

echo.
echo [1/3] 编译 aip.exe ...
call build_aip.bat
if %ERRORLEVEL% NEQ 0 (
    echo build_aip failed.
    exit /b 1
)

echo.
echo [2/3] 编译 aip_ws.exe ...
call build_ws.bat
if %ERRORLEVEL% NEQ 0 (
    echo build_ws failed.
    exit /b 1
)

echo.
echo [3/3] 编译并运行测试套件 ...
call test\build_test.bat
if %ERRORLEVEL% NEQ 0 (
    echo test build failed.
    exit /b 1
)

echo.
echo ============================================
echo  全部构建完成
echo ============================================