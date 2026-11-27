@echo off
setlocal EnableExtensions
chcp 65001 >nul
cd /d "%~dp0"
title ink-board 固件构建与烧录

powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\build_flash.ps1" %*
set "FLASH_RESULT=%ERRORLEVEL%"
echo.
if "%FLASH_RESULT%"=="0" (
    echo [完成] 固件检查与烧录流程结束。
) else (
    echo [失败] 流程已停止，错误码：%FLASH_RESULT%
)
echo.
pause
exit /b %FLASH_RESULT%
