@echo off
rem Live window + controller. Unload the local LLM first so paraLLEl-GS gets the VRAM.
rem Fast path by default: host clock vblanks and native engine meshes (VU1 mesh program skipped).
rem Picture: the Vulkan renderer (HALOGEN_GPU_DRAW=1); F9 switches to paraLLEl-GS (the original).
rem play-original.bat runs the original path (guest clock, exact VU1); set either var to override.
rem VU1 thread on (HALOGEN_VU1_THREAD=0: off): s14 fight on the laptop 44 -> 60 efps.
rem Pacing: the loop follows the display (vsync), engine frames held evenly; HALOGEN_PACE=0: off.
setlocal
if not defined HALOGEN_PLAY_ORIGINAL (
  if not defined HALOGEN_HOSTCLOCK set HALOGEN_HOSTCLOCK=1
  if not defined HALOGEN_ENGINE_DRAW set HALOGEN_ENGINE_DRAW=replace
  if not defined HALOGEN_GPU_DRAW set HALOGEN_GPU_DRAW=1
  if not defined HALOGEN_VU1_THREAD set HALOGEN_VU1_THREAD=1
)
curl -s -X POST http://127.0.0.1:18080/api/models/unload >nul 2>&1
cd /d %~dp0
rem Every run keeps its FPLOG timing log: logs\last.log (the run before: logs\prev.log).
if not defined HALOGEN_FPLOG set HALOGEN_FPLOG=1,ppos
if not exist logs mkdir logs
if exist logs\last.log move /y logs\last.log logs\prev.log >nul
halogen-windows-host.exe C:\halogen\bin\disc\SLUS_205.65 --cd-root C:\halogen\bin\disc %* > logs\last.log 2>&1
