@echo off
rem The orc cave (card s04, slot 1) on the fast path; HALOGEN_FPS_MODE as in play-kelethin.bat.
setlocal
if not defined HALOGEN_FPS_MODE set HALOGEN_FPS_MODE=auto
call "%~dp0play.bat" --load-save C:\halogen\saves\s04:1 %*
