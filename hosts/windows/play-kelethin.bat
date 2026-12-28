@echo off
rem Kelethin (card s10, slot 0), fast path. HALOGEN_FPS_MODE: auto (the game decides), 60 or 30.
rem 30 locks the engine at a steady 30 fps (slow machines); 60 never drops to the 30 fps mode.
setlocal
if not defined HALOGEN_FPS_MODE set HALOGEN_FPS_MODE=auto
call "%~dp0play.bat" --load-save C:\halogen\saves\s10:0 %*
