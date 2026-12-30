#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
usage='pgo_train.sh [TAG]: item 43 training walks (Kelethin s10:0, cave s04:1); gcda to pgo-data/runs/TAG
env: PGO_HOST=desktop (WSL interop, C:\halogen-pgo) or an ssh host (sleeperblade, C:\halogen-winhost\pgo),
     PGO_GEN_BUILD (build-winhost-pgogen), PGO_SECONDS (600)'
[ "${1:-}" = -h ] && { echo "$usage"; exit 0; }
build=${PGO_GEN_BUILD:-build-winhost-pgogen}
host=${PGO_HOST:-desktop}
secs=${PGO_SECONDS:-600}
tag=${1:-$(date +%Y%m%d-%H%M%S)}
exe=halogen-windows-host.pgo-gen.exe
[ -f "$build/halogen-windows-host.exe" ] || { echo "no $build/halogen-windows-host.exe: make winhost-pgo-gen"; exit 2; }
# engine-frame keyed: the instrumented EE runs ~18 efps, so present keys would cut the route short
pad='1000:LY=0/600,1700:LX=255/400,2200:LY=255/600,2900:LX=0/400,3400:LY=0/600'
env='set HALOGEN_HOSTCLOCK=1&& set HALOGEN_ENGINE_DRAW=replace&& set HALOGEN_GPU_DRAW=1&& set HALOGEN_FPLOG=1,gpulive&& set HALOGEN_FPS_MODE=60&& set HALOGEN_DRAW_DISTANCE=ps2'
disc='C:\halogen\bin\disc'
if [ "$host" = desktop ]; then
  root='C:\halogen-pgo'; saves="$root\\saves"; lock=/tmp/halogen-win.lock
  mkdir -p /mnt/c/halogen-pgo/saves "/mnt/c/halogen-pgo/train/$tag"
  cp -r oracle/saves/s10 oracle/saves/s04 /mnt/c/halogen-pgo/saves/
  cp /mnt/c/halogen-winhost/SDL2.dll "$build/halogen-windows-host.exe" /mnt/c/halogen-pgo/
  mv /mnt/c/halogen-pgo/halogen-windows-host.exe "/mnt/c/halogen-pgo/$exe"
  run() { (cd "/mnt/c/halogen-pgo/train/$tag" && /mnt/c/Windows/System32/cmd.exe /c "$1"); }
  logof() { cat "/mnt/c/halogen-pgo/train/$tag/$1"; }
else
  root='C:\halogen-winhost'; saves='C:\halogen\saves'; lock=/tmp/halogen-blade.lock
  if ssh "$host" "tasklist /fi \"imagename eq halogen-windows-host.exe\"" | grep -q halogen-windows-host.exe; then
    echo "owner game running on $host: skip"; exit 3; fi
  scp -q "$build/halogen-windows-host.exe" "$host:C:/halogen-winhost/$exe"
  ssh "$host" "mkdir $root\\pgo\\train\\$tag" > /dev/null 2>&1 || true
  run() { ssh "$host" "cd /d $root\\pgo\\train\\$tag && $1"; }
  logof() { ssh "$host" "type $root\\pgo\\train\\$tag\\$1"; }
fi
exec 9> "$lock"
flock 9
# both walks share one dir: libgcov adds the second run's counts into the first run's gcda files
for walk in kel:s10:0 cave:s04:1; do
  name=${walk%%:*}; save=${walk#*:}
  echo "train $tag $name ($save) on $host"
  run "$env&& $root\\$exe $disc\\SLUS_205.65 --cd-root $disc --load-save $saves\\$save --png-dir png_$name --png-frames 2900-2901 --max-seconds $secs --pad-script-engine --pad-script $pad > $name.log 2>&1" || true
  logof "$name.log" 2>/dev/null | grep -a "presents=" || echo "$name: no end line (crash or hang: profile incomplete)"
done
mkdir -p "pgo-data/runs/$tag"
if [ "$host" = desktop ]; then
  cp -r "/mnt/c/halogen-pgo/train/$tag/." "pgo-data/runs/$tag/"
else
  scp -q -r "$host:C:/halogen-winhost/pgo/train/$tag" pgo-data/runs/
fi
n=$(find "pgo-data/runs/$tag/pgo-data" -name '*.gcda' | wc -l)
echo "fetched $n gcda files into pgo-data/runs/$tag/pgo-data"
[ "$n" -gt 0 ] || exit 4
ln -sfn "runs/$tag/pgo-data" pgo-data/profile
echo "pgo-data/profile -> runs/$tag/pgo-data"
