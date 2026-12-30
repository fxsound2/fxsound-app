@echo off
rem Runs build.ps1 without changing the PowerShell execution policy.
rem Arguments are passed on, e.g. build.cmd -Mcpb
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %*
exit /b %ERRORLEVEL%
