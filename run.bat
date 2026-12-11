@echo off
setlocal

if "%~1"=="" (
    echo Usage: run.bat ^<source.rice^>
    exit /b 2
)

set "SOURCE=%~f1"
pushd "%~dp0"

if not exist "%SOURCE%" (
    echo Cannot find source file "%SOURCE%".
    popd
    exit /b 2
)

where gcc >nul 2>nul
if errorlevel 1 (
    echo gcc not found in PATH. Install GCC ^(see README.txt^); refusing to use possibly stale executables.
    popd
    exit /b 2
)

gcc -std=c11 -Wall -Wextra -pedantic lexer.c -o lexer.exe
if errorlevel 1 (
    popd
    exit /b 1
)

gcc -std=c11 -Wall -Wextra -pedantic parser.c semantic.c -o parser.exe
if errorlevel 1 (
    popd
    exit /b 1
)

lexer.exe "%SOURCE%"
if errorlevel 1 (
    popd
    exit /b 1
)

parser.exe ".\Symbol Table" --parse-tree --semantic-tree %2 %3 %4 %5
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
