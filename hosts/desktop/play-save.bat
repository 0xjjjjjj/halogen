@echo off
rem Load any downloaded card: play-save.bat CARD SLOT, e.g. play-save.bat s09 0 (desert).
rem Cards are in C:\halogen\saves; the card itself is never written (saves go to CARD-saved).
setlocal
if "%~2"=="" (echo usage: play-save.bat CARD SLOT   e.g. play-save.bat s09 0& exit /b 1)
if not defined HALOGEN_FPS_MODE set HALOGEN_FPS_MODE=60
call "%~dp0play.bat" --load-save C:\halogen\saves\%~1:%~2 %3 %4 %5 %6
