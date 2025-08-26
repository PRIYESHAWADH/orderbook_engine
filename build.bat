@echo off
echo Building Order Book Engine...
echo.
if not exist "build" mkdir build
cd build
echo Configuring with CMake...
cmake .. -DCMAKE_BUILD_TYPE=Release
if %errorlevel% neq 0 (
echo [ERROR] CMake configuration failed
pause
exit /b 1
)
echo Building the project...
cmake --build . --config Release
if %errorlevel% neq 0 (
echo [ERROR] Build failed
pause
exit /b 1
)
echo.
echo [SUCCESS] Build completed successfully!
echo.
pause