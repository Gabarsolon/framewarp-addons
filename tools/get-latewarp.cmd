@echo off
rem get-latewarp.cmd [game folder]
rem Downloads only NVIDIA's Reflex 2 files from THE FINALS (Steam app 2073850, about 107 MB instead of
rem the 90 GB game) into deps\finals-reflex2, and copies nvngx_latewarp.dll into the game folder if
rem one is given. THE FINALS must be in your Steam library (free); it does not need to be installed.
rem Sign-in is a QR code you scan with the Steam mobile app: no password is typed anywhere.
rem The files are NVIDIA's: they are not redistributed by this repository.
setlocal
set "DEPS=%~dp0..\deps"
set "DD="
for /f "delims=" %%i in ('where DepotDownloader 2^>nul') do if not defined DD set "DD=%%i"
if not defined DD if exist "%DEPS%\DepotDownloader\DepotDownloader.exe" set "DD=%DEPS%\DepotDownloader\DepotDownloader.exe"
if not defined DD (
    echo Fetching DepotDownloader from its GitHub release ...
    where gh >nul 2>nul || (echo Install DepotDownloader ^(winget install SteamRE.DepotDownloader^) or the GitHub CLI, then run again. & pause & exit /b 1)
    if not exist "%DEPS%\DepotDownloader" mkdir "%DEPS%\DepotDownloader"
    gh release download --repo SteamRE/DepotDownloader -p DepotDownloader-windows-x64.zip --dir "%DEPS%\DepotDownloader" --clobber || (pause & exit /b 1)
    powershell -NoProfile -Command "Expand-Archive -Force '%DEPS%\DepotDownloader\DepotDownloader-windows-x64.zip' '%DEPS%\DepotDownloader'" || (pause & exit /b 1)
    set "DD=%DEPS%\DepotDownloader\DepotDownloader.exe"
)
rem Black-on-white console: the QR code only scans with normal polarity.
color F0
mode con: cols=110 lines=60
title Steam sign-in - scan with the Steam mobile app
echo Downloading only the NVIDIA / Reflex 2 files from THE FINALS.
echo Scan the QR code below with the Steam mobile app and approve the sign-in.
echo.
"%DD%" -app 2073850 -qr -filelist "%~dp0reflex2-files.txt" -dir "%DEPS%\finals-reflex2" || (echo Download failed. & pause & exit /b 1)
if "%~1"=="" (echo Files are in %DEPS%\finals-reflex2. Copy nvngx_latewarp.dll next to the game. & pause & exit /b 0)
for /r "%DEPS%\finals-reflex2" %%f in (nvngx_latewarp.dll) do if exist "%%f" (copy /y "%%f" "%~1\" && echo Copied nvngx_latewarp.dll to %~1 & pause & exit /b 0)
echo nvngx_latewarp.dll was not found in the download. & pause & exit /b 1
