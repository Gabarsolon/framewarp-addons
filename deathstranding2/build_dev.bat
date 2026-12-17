@echo off
rem build_dev.bat        loader and core
rem build_dev.bat core   core only; safe while the game runs
rem SDK must hold reshade\include, imgui and ngx (see README.md). Unset: .\external.
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not defined SDK set SDK=%~dp0external
if not exist build\dev mkdir build\dev
if /i "%~1"=="core" goto core
cl /nologo /LD /EHsc /O2 /MT /W3 /std:c++20 /D_CRT_SECURE_NO_WARNINGS /I"%SDK%\reshade\include" /I"%SDK%\imgui" /Fobuild\dev\loader.obj src\loader.cpp /link /OUT:build\dev\ds2fw.addon64 user32.lib || exit /b 1
:core
cl /nologo /LD /EHsc /O2 /MD /W3 /std:c++20 /D_CRT_SECURE_NO_WARNINGS /I"%SDK%\reshade\include" /I"%SDK%\imgui" /I"%SDK%\ngx" /I"%~dp0..\deps\streamline\include" /I"%SDK%\minhook\include" /Fobuild\dev\ src\core.cpp src\latewarp.cpp src\slhook.cpp src\warp.cpp "%SDK%\minhook\src\hook.c" "%SDK%\minhook\src\buffer.c" "%SDK%\minhook\src\trampoline.c" "%SDK%\minhook\src\hde\hde64.c" /link /OUT:build\dev\ds2fw_core.dll "%SDK%\ngx\libs\nvsdk_ngx_d.lib" user32.lib advapi32.lib d3d12.lib dxgi.lib dxguid.lib || exit /b 1
