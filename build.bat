@echo off
echo Building Mini Compiler...
g++ -std=c++17 -Wall -Wextra -O2 -pthread -Isrc src/main.cpp src/buffer.cpp src/lexer.cpp src/parser.cpp -o mini_compiler.exe
if %ERRORLEVEL% NEQ 0 (
    echo Build FAILED!
    exit /b %ERRORLEVEL%
)
echo Build SUCCESSFUL: mini_compiler.exe
