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
    if not exist "lexer.exe" (
        echo gcc not found in PATH and lexer.exe is missing. Install GCC ^(see README.txt^) or build lexer.exe first.
        popd
        exit /b 2
    )
    if not exist "parser.exe" (
        echo gcc not found in PATH and parser.exe is missing. Install GCC ^(see README.txt^) or build parser.exe first.
        popd
        exit /b 2
    )
    echo Warning: gcc not found in PATH; using existing lexer.exe and parser.exe.
) else (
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
)

lexer.exe "%SOURCE%"
if errorlevel 1 (
    popd
    exit /b 1
)

parser.exe ".\Symbol Table" --syntax-only --no-prompt
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
