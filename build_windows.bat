@echo off
rem Requiere: Visual Studio con "Desarrollo para el escritorio con C++", CMake y Git
cd /d "%~dp0"
cmake -B build -A x64 || goto :error
cmake --build build --config Release --parallel || goto :error
ctest --test-dir build -C Release --output-on-failure || goto :error
echo.
echo LISTO: build\DrowzyVCAComp_artefacts\Release\VST3
pause
exit /b 0
:error
echo.
echo FALLO LA COMPILACION. Copia los mensajes de error de arriba.
pause
exit /b 1
