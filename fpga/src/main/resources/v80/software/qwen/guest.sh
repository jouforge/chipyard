#!/bin/sh
case "$1" in
    start)
        (
            set -e
            cd /opt/qwen
            if [ "$(cat mode)" = resident ]; then
                exec /usr/bin/v80-qwen --resident --profile /opt/qwen/model.gguf </dev/console
            fi
            sha256sum -c model.sha256
            grep -E '^(MemTotal|MemAvailable):' /proc/meminfo
            /usr/bin/v80-qwen /opt/qwen/model.gguf
        ) >/dev/console 2>&1
        echo "QWEN_CASE_DONE rc=$?" >/dev/console
        ;;
esac
