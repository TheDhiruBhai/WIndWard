@echo off
rem Run a Python script inside headless Unreal. Usage: ue.bat Scripts\task.py
rem Run this from the folder that contains your .uproject file.
rem EDIT THIS LINE to your engine version:
set UE="C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"

set PROJ=
for %%f in (*.uproject) do set PROJ="%CD%\%%f"
if "%PROJ%"=="" (
  echo No .uproject found in %CD%
  exit /b 1
)
if "%~1"=="" (
  echo Usage: ue.bat Scripts\task.py
  exit /b 1
)
if not exist cc_logs mkdir cc_logs
%UE% %PROJ% -ExecutePythonScript="%~f1" -unattended -nosplash -nullrhi -stdout -FullStdOutLogOutput > cc_logs\last.log 2>&1
set CODE=%ERRORLEVEL%
findstr /i /c:"Error" /c:"LogPython" cc_logs\last.log
echo Exit code: %CODE%  (full log: cc_logs\last.log)
