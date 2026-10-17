@echo off
rem Copies the VS Code configuration for the 64-bit build into .vscode\ (existing files are kept).
setlocal
set "SRC=%~dp0vscode"
set "DST=%~dp0..\..\.vscode"
if not exist "%DST%" mkdir "%DST%"
for %%F in (settings.json extensions.json launch.json tasks.json) do (
    if exist "%DST%\%%F" (
        echo keeping existing .vscode\%%F
    ) else (
        copy /y "%SRC%\%%F" "%DST%\%%F" >nul && echo installed .vscode\%%F
    )
)
endlocal
