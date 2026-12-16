@echo off
rem Compila solo una prueba y la ejecuta (para depurar en la VM). Uso: una-prueba.cmd <prueba>
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set PATH=C:\Program Files\CMake\bin;C:\Qt\6.12.0\msvc2022_64\bin;%PATH%
powershell -NoProfile -ExecutionPolicy Bypass -File \\vboxsvr\proyecto\tools\windows\copiar-fuentes.ps1 || exit /b 1
cd /d C:\eu\src || exit /b 1
cmake --build build\release --target %1 || exit /b 1
set QT_QPA_PLATFORM=offscreen
build\release\bin\%1.exe %2 %3
echo codigo=%ERRORLEVEL%
