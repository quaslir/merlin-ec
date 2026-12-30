#!/usr/bin/env bash
# Find the Raspberry Pi and connect to it over SSH.
#
#   tools/pi.sh              open a shell on the Pi
#   tools/pi.sh uname -r     run one command
#   tools/pi.sh --push       copy linux/driver/ to ~/merlin-driver/ on the Pi
#
# PI_HOST=<address> skips the search. PI_USER defaults to karl.
set -euo pipefail

PI_USER="${PI_USER:-karl}"
SUBNET="172.20.10" # iPhone hotspot: .2 to .14
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

ssh_open() { timeout 1 bash -c "exec 3<>/dev/tcp/$1/22" 2>/dev/null; }

find_pi() {
    if getent hosts merlin.local >/dev/null && ssh_open merlin.local; then
        echo merlin.local
        return
    fi
    local own ip
    own="$(ip -4 -o addr show | awk '{sub("/.*", "", $4); print $4}')"
    for i in {2..14}; do
        ip="$SUBNET.$i"
        grep -qxF "$ip" <<<"$own" && continue
        if ssh_open "$ip"; then
            echo "$ip"
            return
        fi
    done
    return 1
}

HOST="${PI_HOST:-$(find_pi)}" || {
    echo "Pi not found. Is the hotspot on, and is this laptop connected to it?" >&2
    exit 1
}
echo "Pi: $PI_USER@$HOST" >&2

# One known_hosts entry named "merlin", whatever address the Pi gets.
SSH=(ssh -o HostKeyAlias=merlin -o ConnectTimeout=5)

case "${1:-}" in
    "") exec "${SSH[@]}" "$PI_USER@$HOST" ;;
    --push) exec rsync -av -e "${SSH[*]}" "$ROOT/linux/driver/" "$PI_USER@$HOST:merlin-driver/" ;;
    *) exec "${SSH[@]}" -t "$PI_USER@$HOST" "$*" ;;
esac
