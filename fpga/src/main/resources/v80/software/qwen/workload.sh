#!/usr/bin/env bash
# Assemble a FireMarshal workload using regular Linux-owned RAM on either V80 profile.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=$(mkdir -p "${1:?output directory required}" && cd "$1" && pwd)
model=$(realpath "${2:?specify Qwen3.5-0.8B-Q4_0.gguf}")
binary=$(realpath "${3:?specify the RV64 Gemmini v80-qwen executable}")
mode=${4:-regression}
case "$mode" in
    regression|resident) ;;
    *) echo "expected regression or resident" >&2; exit 2 ;;
esac
linux=$(realpath "$here/../linux")
hash=57d1997790d1744fba5b40a7317df71ea5e2acee28c47e78f0cce39c0703f8cf
printf '%s  %s\n' "$hash" "$model" | sha256sum -c -
mkdir -p "$out/overlay/opt/qwen"
"$linux/prepare.sh"
cp -a "$linux/overlay/." "$out/overlay/"
cp --reflink=auto "$model" "$out/overlay/opt/qwen/model.gguf"
printf '%s  model.gguf\n' "$hash" > "$out/overlay/opt/qwen/model.sha256"
install -m 755 "$binary" "$out/overlay/usr/bin/v80-qwen"
install -m 755 "$here/guest.sh" "$out/overlay/etc/init.d/S99zzqwen"
printf '%s\n' "$mode" > "$out/overlay/opt/qwen/mode"
python3 - "$linux" "$out" "$mode" <<'PY'
import json
import os
import sys
from pathlib import Path
linux, out = map(Path, sys.argv[1:3])
name = "v80-native-qwen-resident" if sys.argv[3] == "resident" else "v80-native-qwen"
cfg = json.loads((linux / "v80-linux.json").read_text())
cfg.update({"name": name, "workdir": str(out), "rootfs-size": "1GiB"})
del cfg["host-init"]
configs = [str(linux / "buildroot.config")]
if os.environ.get("BR_EXTRA_CONFIG"):
    configs.append(str(Path(os.environ["BR_EXTRA_CONFIG"]).resolve(strict=True)))
cfg["distro"]["opts"]["configs"] = configs
cfg["linux"]["config"] = str(linux / "linux.config")
(out / "workload.json").write_text(json.dumps(cfg, indent=2) + "\n")
PY
