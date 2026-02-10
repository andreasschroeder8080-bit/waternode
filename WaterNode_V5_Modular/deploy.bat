@echo off
REM WaterNode V5.0 PWA - Deployment Script for Windows
REM This script automates the upload process

setlocal enabledelayedexpansion

echo.
echo ====================================
echo   WaterNode V5.0 PWA - Deployment
echo ====================================
echo.

REM Check if PlatformIO is installed
where pio >nul 2>nul
if %errorlevel% neq 0 (
    echo [ERROR] PlatformIO not found!
    echo Please install PlatformIO first:
    echo https://platformio.org/install
    echo.
    pause
    exit /b 1
)

echo [OK] PlatformIO found
echo.

REM Step 1: Install dependencies
echo Step 1: Installing dependencies...
pio pkg install
if %errorlevel% neq 0 (
    echo [ERROR] Failed to install dependencies
    pause
    exit /b 1
)
echo [OK] Dependencies installed
echo.

REM Step 2: Upload filesystem
echo Step 2: Upload filesystem (PWA files)
set /p UPLOAD_FS="Upload filesystem to ESP32? (y/n): "
if /i "%UPLOAD_FS%"=="y" (
    echo Uploading filesystem...
    echo [WARNING] If upload fails, hold BOOT button on ESP32
    pio run --target uploadfs
    if %errorlevel% neq 0 (
        echo [ERROR] Filesystem upload failed
        pause
        exit /b 1
    )
    echo [OK] Filesystem uploaded
) else (
    echo [SKIPPED] Filesystem upload
)
echo.

REM Step 3: Upload firmware
echo Step 3: Upload firmware
set /p UPLOAD_FW="Upload firmware to ESP32? (y/n): "
if /i "%UPLOAD_FW%"=="y" (
    echo Uploading firmware...
    echo [WARNING] If upload fails, hold BOOT button on ESP32
    pio run --target upload
    if %errorlevel% neq 0 (
        echo [ERROR] Firmware upload failed
        pause
        exit /b 1
    )
    echo [OK] Firmware uploaded
) else (
    echo [SKIPPED] Firmware upload
)
echo.

REM Step 4: Monitor serial output
echo Step 4: Monitor serial output
set /p MONITOR="Open serial monitor? (y/n): "
if /i "%MONITOR%"=="y" (
    echo.
    echo ==================================
    echo  Starting Serial Monitor...
    echo  Look for IP address and status
    echo  Press Ctrl+C to exit
    echo ==================================
    echo.
    timeout /t 2 >nul
    pio device monitor
) else (
    echo.
    echo ==================================
    echo   Deployment Complete!
    echo ==================================
    echo.
    echo To view serial output:
    echo   pio device monitor
    echo.
    echo To access dashboard:
    echo   http://^<ESP32_IP^>
    echo   http://waternode.local
    echo.
    echo Check serial monitor for IP address!
    echo.
    pause
)

exit /b 0
