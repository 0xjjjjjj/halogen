#!/usr/bin/env bash
set -u
usage() {
  cat >&2 <<'U'
tools/blade_window.sh NAME EXE SECS [ARGS...]: one WINDOWED run on the laptop (sleeperblade).
ssh sessions have no desktop (session 0), so the run goes through a scheduled task in the owner's
interactive session (schtasks /it); the log is polled over ssh (docs/native-render.md, "Windowed
runs on the laptop").
  EXE   exe file name in C:\halogen-winhost (use your own copy; never touch the owner's launchers)
  ARGS  extra host args, after --load-save (private card copy in runs\lw_card) and --max-seconds
env: LW_ENV  "K=V K=V ..." extra environment (after the play.bat defaults, HALOGEN_FPLOG=1,gpulive)
     LW_PAD  pad script file (engine-frame keyed)   LW_SAVE CARD:SLOT under runs\lw_card (s14:3)
     LW_OUT  local log dir (/tmp/livewin/blade)     LW_KILL=1 closes a running owner game first
     LW_WAIT seconds to wait for a running game to exit (1800)
     F9 switches: HALOGEN_FPLOG token f9everyN in LW_ENV (every N core presents, window too)
     LW_GPU=1 logs nvidia-smi GPU utilization/clocks each second to runs\lw\NAME.gpu.csv
     LW_WAKE=0 skips the mouse nudge that wakes a sleeping display first (asleep: no vblanks, no pictures)
     LW_MAX=1 maximizes the window 10 s after start (tools/blade_maxwin.ps1, as the owner's button)
U
  exit 2
}
[ $# -ge 3 ] || usage
name=$1; exe=$2; secs=$3; shift 3
out=${LW_OUT:-/tmp/livewin/blade}; mkdir -p "$out"
win='C:\halogen-winhost'; rdir="$win\\runs\\lw"
exec 9>/tmp/halogen-blade.lock
flock -w 7200 9 || { echo "laptop lock: timeout"; exit 4; }
t0=$(date +%s)
while ssh sleeperblade 'tasklist /fo csv /nh' | grep -qi '"halogen-windows-host'; do
  if [ "${LW_KILL:-0}" = 1 ]; then ssh sleeperblade 'taskkill /im halogen-windows-host.exe /f' >/dev/null 2>&1; sleep 5
  elif [ $(( $(date +%s) - t0 )) -ge "${LW_WAIT:-1800}" ]; then echo "laptop busy: timeout"; exit 3
  else sleep 30; fi
done
save=${LW_SAVE:-s14:3}
args="--load-save $win\\runs\\lw_card\\$save --max-seconds $secs"
[ $# -gt 0 ] && args="$args $*"
[ -n "${LW_PAD:-}" ] && args="$args --pad-script-engine --pad-script $(cat "$LW_PAD")"
bat=$(mktemp)
{
  printf '@echo off\r\ncd /d %s\r\n' "$win"
  printf 'set HALOGEN_HOSTCLOCK=1\r\nset HALOGEN_ENGINE_DRAW=replace\r\nset HALOGEN_GPU_DRAW=1\r\n'
  printf 'set HALOGEN_VU1_THREAD=1\r\nset HALOGEN_FPS_MODE=60\r\nset HALOGEN_FPLOG=1,gpulive\r\n'
  for kv in ${LW_ENV:-}; do printf 'set %s\r\n' "$kv"; done
  printf 'del %s\\%s.done 2>nul\r\n' "$rdir" "$name"
  [ "${LW_WAKE:-1}" = 1 ] && printf 'powershell -NoProfile -ExecutionPolicy Bypass -File %s\\wake.ps1\r\n' "$rdir"
  [ "${LW_MAX:-0}" = 1 ] && printf 'start "" /b powershell -NoProfile -ExecutionPolicy Bypass -File %s\\maxwin.ps1 -Name %s > %s\\%s.max.txt\r\n' \
    "$rdir" "${exe%.exe}" "$rdir" "$name"
  [ "${LW_GPU:-0}" = 1 ] && printf 'start "" /b nvidia-smi --query-gpu=timestamp,utilization.gpu,clocks.sm,power.draw,memory.used --format=csv,noheader -l 1 > %s\\%s.gpu.csv\r\n' "$rdir" "$name"
  printf '%s C:\\halogen\\bin\\disc\\SLUS_205.65 --cd-root C:\\halogen\\bin\\disc %s > %s\\%s.log 2>&1\r\n' \
    "$exe" "$args" "$rdir" "$name"
  printf 'set rc=%%errorlevel%%\r\n'
  [ "${LW_GPU:-0}" = 1 ] && printf 'taskkill /im nvidia-smi.exe /f >nul 2>&1\r\n'
  printf 'echo %%rc%% > %s\\%s.done\r\n' "$rdir" "$name"
} > "$bat"
scp -q "$(dirname "$0")/blade_maxwin.ps1" sleeperblade:C:/halogen-winhost/runs/lw/maxwin.ps1
scp -q "$(dirname "$0")/blade_wake.ps1" sleeperblade:C:/halogen-winhost/runs/lw/wake.ps1
scp -q "$bat" "sleeperblade:C:/halogen-winhost/runs/lw/$name.bat"; rm -f "$bat"
ssh sleeperblade "schtasks /create /tn halogen-agent /tr $rdir\\$name.bat /sc once /st 23:59 /it /f >nul && schtasks /run /tn halogen-agent >nul" ||
  { echo "schtasks failed"; exit 5; }
deadline=$(( $(date +%s) + secs + 240 ))
until ssh sleeperblade "if exist $rdir\\$name.done (exit 0) else (exit 1)" 2>/dev/null; do
  if [ "$(date +%s)" -ge "$deadline" ]; then
    echo "run did not finish: closing $exe"; ssh sleeperblade "taskkill /im $exe /f" >/dev/null 2>&1; break
  fi
  sleep 15
done
ssh sleeperblade "type $rdir\\$name.log" > "$out/$name.log" 2>&1
[ "${LW_GPU:-0}" = 1 ] && ssh sleeperblade "type $rdir\\$name.gpu.csv" > "$out/$name.gpu.csv" 2>&1
echo "$out/$name.log"
