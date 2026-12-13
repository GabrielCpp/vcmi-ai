#!/usr/bin/env bash
queue="${1:?usage: queue.sh <queue folder>}"
mkdir -p "$queue/todo" "$queue/running" "$queue/done"
while [ ! -e "$queue/stop" ]; do
    next="$(ls -1tr "$queue/todo"/*.sh 2>/dev/null | head -n 1)"
    if [ -z "$next" ]; then
        sleep 60
        continue
    fi
    name="$(basename "$next")"
    mv "$next" "$queue/running/$name"
    echo "$(date '+%F %T') start $name"
    bash "$queue/running/$name"
    echo "$(date '+%F %T') end $name exit $?"
    mv "$queue/running/$name" "$queue/done/$name"
done
