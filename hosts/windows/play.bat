@echo off
rem Live window + controller. Unload the local LLM first so paraLLEl-GS gets the VRAM.
curl -s -X POST http://127.0.0.1:18080/api/models/unload/qwen4-35B-a3b >nul 2>&1
cd /d %~dp0
halogen-windows-host.exe C:\halogen\bin\disc\SLUS_205.65 --cd-root C:\halogen\bin\disc --fps 60 %*
