#!/bin/bash
# Build gamadril's hz-b500-linux SD image on the Mac in an x86-64 Linux container.
#   ./run.sh          build image (if needed) and start/resume the build in the background
#   ./run.sh logs     follow the build log
#   ./run.sh stop     stop the build container
#   ./run.sh sdk      first build on a fresh machine: SDK only, without the bqcc-desk package
#                     (then ./build-apps.sh, ./stage-rootfs.sh and ./run.sh for the real image)
# Sources and build tree live on the Docker volume "tina-home" (case-sensitive ext4);
# the finished SD image is copied to ./out/.
set -e
cd "$(dirname "$0")"
case "${1:-start}" in
  logs) exec docker logs -f tina-build ;;
  stop) docker stop tina-build; exit ;;
  sdk) SDK_ONLY=1 ;;
  start) ;;
  *) echo "usage: $0 [start|sdk|logs|stop]" >&2; exit 2 ;;
esac
docker info >/dev/null 2>&1 || { echo "Docker engine not running: open OrbStack first."; exit 1; }
docker build --platform linux/amd64 -t tina-build .
docker volume create tina-home >/dev/null
mkdir -p out
docker rm -f tina-build >/dev/null 2>&1 || true
docker run -d --name tina-build --platform linux/amd64 \
    -e JOBS="${JOBS:-4}" -e SDK_ONLY="${SDK_ONLY:-0}" \
    -v tina-home:/home/build -v "$PWD/out:/out" -v "$PWD/overlay:/bqcc:ro" \
    tina-build
echo "Started. Follow with: ./run.sh logs"
