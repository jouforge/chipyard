#!/usr/bin/env bash
set -eu
here=$(cd "$(dirname "$0")" && pwd)
make -C "$here/.." linux-worker
install -D -m 755 "$here/../build/v80-worker" "$here/overlay/usr/bin/v80-worker"
