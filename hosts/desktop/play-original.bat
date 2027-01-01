@echo off
rem The original path: guest-clock vblanks and the exact VU1 mesh program (no fast-path switches).
setlocal
set HALOGEN_PLAY_ORIGINAL=1
call "%~dp0play.bat" %*
