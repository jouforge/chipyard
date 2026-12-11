#!/usr/bin/env bash
# Assemble a FireMarshal workload using regular Linux-owned RAM on either V80 profile.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=$(mkdir -p "${1:?output directory required}" && cd "$1" && pwd)
model=$(realpath "${2:?specify Qwen3.5-0.8B-Q4_0.gguf}")
binary=$(realpath "${3:?specify the RV64 Gemmini v80-qwen executable}")
mode=${4:-regression}
case "$mode" in
    regression|resident|external) ;;
    *) echo "expected regression, resident or external" >&2; exit 2 ;;
esac
linux=$(realpath "$here/../linux")
hash=57d1997790d1744fba5b40a7317df71ea5e2acee28c47e78f0cce39c0703f8cf
printf '%s  %s\n' "$hash" "$model" | sha256sum -c -
mkdir -p "$out/overlay/opt/qwen"
"$linux/prepare.sh"
cp -a "$linux/overlay/." "$out/overlay/"
if [[ "$mode" == external ]]; then
    dts=$(realpath "${5:?specify the generated native Gemmini DTS}")
    packer=$(realpath "${6:?specify the host v80-pack-weights executable}")
    # Use a dedicated output directory so an older, embedded GGUF cannot leak into this image.
    [[ ! -e "$out/overlay/opt/qwen/model.gguf" ]] || { echo "use a fresh external workload directory" >&2; exit 1; }
    mkdir -p "$out/weights"
    cp --reflink=auto "$model" "$out/weights/model.gguf"
    "$packer" "$out/weights/model.gguf" "$out/weights/matrices.bin"
    truncate -s 1536M "$out/weights.tmp"
    mke2fs -q -F -t ext2 -b 4096 -d "$out/weights" "$out/weights.tmp"
    mv "$out/weights.tmp" "$out/weights.ext2"
    (cd "$out" && sha256sum weights.ext2 >weights.sha256)
    dtc -q -I dts -O dtb -o "$out/model.dtb" "$dts"
    [[ $(fdtget -t x "$out/model.dtb" /memory@80000000 reg) == '0 80000000 8 0' ]]
    fdtput -t x "$out/model.dtb" /memory@80000000 reg 0 80000000 7 80000000
    node=/soc/weights@800000000
    fdtput -c "$out/model.dtb" "$node"
    fdtput -t s "$out/model.dtb" "$node" compatible pmem-region
    fdtput -t x "$out/model.dtb" "$node" reg 8 0 0 80000000
else
    cp --reflink=auto "$model" "$out/overlay/opt/qwen/model.gguf"
fi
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
name = "v80-native-qwen"
if sys.argv[3] != "regression":
    name += "-" + sys.argv[3]
cfg = json.loads((linux / "v80-linux.json").read_text())
cfg.update({"name": name, "workdir": str(out), "rootfs-size": "1GiB"})
del cfg["host-init"]
configs = [str(linux / "buildroot.config")]
if os.environ.get("BR_EXTRA_CONFIG"):
    configs.append(str(Path(os.environ["BR_EXTRA_CONFIG"]).resolve(strict=True)))
cfg["distro"]["opts"]["configs"] = configs
cfg["linux"]["config"] = str(linux / "linux.config")
if sys.argv[3] == "external":
    cfg["rootfs-size"] = "128MiB"
    cfg["firmware"] = {"opensbi-build-args": "FW_FDT_PATH=" + str(out / "model.dtb")}
    cfg["linux"]["config"] = [str(linux / "linux.config"), str(linux.parent / "qwen" / "pmem.config")]
(out / "workload.json").write_text(json.dumps(cfg, indent=2) + "\n")
PY
