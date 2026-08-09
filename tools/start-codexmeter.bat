@echo off
REM Start codexmeter now, silently (no console window), detached from whatever
REM launched it.
REM
REM The `start ""` matters: a process started directly from a shell that is
REM itself inside a job object dies when that job is torn down. Going through
REM `start` breaks it out, so the daemon survives the launching shell.
REM
REM Interpreter: set CODEXMETER_PYTHONW to pick one explicitly, e.g. the venv
REM you installed clawdmeter-daemon's requirements into (codexmeter needs httpx,
REM and zeroconf for --push discovery):
REM   set CODEXMETER_PYTHONW=C:\path\to\.venv\Scripts\pythonw.exe
REM Otherwise the pythonw on PATH is used.
REM
REM Any arguments are passed through:
REM   start-codexmeter.bat --push
REM   start-codexmeter.bat --push-to 192.168.1.50 --interval 60

set "VPY=pythonw"
if defined CODEXMETER_PYTHONW set "VPY=%CODEXMETER_PYTHONW%"

start "" "%VPY%" "%~dp0codexmeter.py" %*
