@echo off
rem The release: the loader and the core, two files, both swappable by the user.
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not defined SDK set SDK=%~dp0external
if not exist build\release mkdir build\release
rc /nologo /fo build\release\version.res src\version.rc || exit /b 1
cl /nologo /LD /EHsc /O2 /MT /W3 /std:c++20 /D_CRT_SECURE_NO_WARNINGS /I"%SDK%\reshade\include" /I"%SDK%\imgui" /Fobuild\release\loader.obj src\loader.cpp build\release\version.res /link /OUT:build\release\ds2fw.addon64 user32.lib || exit /b 1
cl /nologo /LD /EHsc /O2 /MD /W3 /std:c++20 /D_CRT_SECURE_NO_WARNINGS /I"%SDK%\reshade\include" /I"%SDK%\imgui" /I"%SDK%\ngx" /I"%~dp0..\deps\streamline\include" /I"%SDK%\minhook\include" /Fobuild\release\ src\core.cpp src\latewarp.cpp src\slhook.cpp src\warp.cpp "%SDK%\minhook\src\hook.c" "%SDK%\minhook\src\buffer.c" "%SDK%\minhook\src\trampoline.c" "%SDK%\minhook\src\hde\hde64.c" build\release\version.res /link /OUT:build\release\ds2fw_core.dll "%SDK%\ngx\libs\nvsdk_ngx_d.lib" user32.lib advapi32.lib d3d12.lib dxgi.lib dxguid.lib || exit /b 1
