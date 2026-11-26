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

if not exist "lexer.exe" (
    echo lexer.exe not found. Build the lexer first.
    popd
    exit /b 2
)

if not exist "parser.exe" (
    echo parser.exe not found. Build the parser first.
    popd
    exit /b 2
)

lexer.exe "%SOURCE%"
if errorlevel 1 (
    popd
    exit /b 1
)

parser.exe
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
