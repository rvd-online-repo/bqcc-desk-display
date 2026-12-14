#!/bin/bash
# Follow the build as one line per package (host tools, toolchain, target packages),
# plus the script's own [HH:MM:SS] status lines. Ctrl-C to stop watching (the build keeps running).
docker logs -f tina-build 2>&1 \
  | grep --line-buffered -oE "compile_dir/(host|target|toolchain)/[^/' ]+|^\[[0-9:]+\].*|FAILED.*" \
  | awk '{ if (!($0 in seen)) { seen[$0] = 1; print; fflush() } }' \
  | while IFS= read -r line; do printf '%s  %s\n' "$(date +%H:%M:%S)" "${line#compile_dir/}"; done
