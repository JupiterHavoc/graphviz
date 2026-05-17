@echo off
set "PATH=C:\msys64\mingw64\bin;%~dp0;%PATH%"
start "" "%~dp0gvedit.exe" %*
