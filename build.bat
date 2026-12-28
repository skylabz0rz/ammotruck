@echo off
setlocal
if "%~3"=="" (
    echo Usage: build.bat SDK_ROOT IMGUI_ROOT BUILD_ROOT
    exit /b 2
)
set "BLAST_SDK=%~f1"
set "BLAST_IMGUI=%~f2"
set "BLAST_BUILD=%~f3"
set "BLAST_PACKAGE=%BLAST_BUILD%\mods\dirt_town_blasting"
if not exist "%BLAST_SDK%\sdk\modloader.h" exit /b 2
if not exist "%BLAST_IMGUI%\imgui.cpp" exit /b 2
call "%BLAST_SDK%\tools\vsenv.bat"
if errorlevel 1 exit /b 1
if not exist "%BLAST_PACKAGE%" mkdir "%BLAST_PACKAGE%"
if errorlevel 1 exit /b 1
pushd "%BLAST_BUILD%"
cl /nologo /O2 /MT /EHsc /std:c++20 /DNDEBUG /DNOMINMAX /W3 /LD ^
   /I"%BLAST_SDK%\sdk" /I"%BLAST_IMGUI%" /DIMGUI_USER_CONFIG=\"imconfig_game.h\" ^
   "%~dp0plugin.cpp" "%BLAST_IMGUI%\imgui.cpp" "%BLAST_IMGUI%\imgui_draw.cpp" ^
   "%BLAST_IMGUI%\imgui_widgets.cpp" "%BLAST_IMGUI%\imgui_tables.cpp" ^
   /Fe:"%BLAST_PACKAGE%\dirt_town_blasting.dll" /link user32.lib
if errorlevel 1 (
    popd
    exit /b 1
)
copy /Y "%~dp0mod.toml" "%BLAST_PACKAGE%\mod.toml" >nul
if errorlevel 1 (
    popd
    exit /b 1
)
xcopy "%~dp0sites" "%BLAST_PACKAGE%\sites\" /e /i /y >nul
if errorlevel 1 (
    popd
    exit /b 1
)
xcopy "%~dp0official" "%BLAST_BUILD%\mods\blasting_field_assets\official\" /e /i /y >nul
if errorlevel 1 (
    popd
    exit /b 1
)
copy /Y "%~dp0field-assets.toml" "%BLAST_BUILD%\mods\blasting_field_assets\mod.toml" >nul
set "BLAST_RESULT=%errorlevel%"
popd
exit /b %BLAST_RESULT%
