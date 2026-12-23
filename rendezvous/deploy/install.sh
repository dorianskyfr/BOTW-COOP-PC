#!/bin/sh
# Installs, updates, rolls back or removes the rendezvous server (systemd). Touches only /opt/seamless-rendezvous and
# its own unit file: no package, no firewall rule, no other service. Run as root, from the folder that holds this
# script, the unit file and the `seamless-rendezvous` program.
#   ./install.sh install | rollback | status | uninstall
set -eu
D=/opt/seamless-rendezvous
U=/etc/systemd/system/seamless-rendezvous.service
S=seamless-rendezvous
here=$(cd "$(dirname "$0")" && pwd)

healthy() {
    i=0
    while [ $i -lt 10 ]; do
        sleep 1
        if systemctl is-active --quiet $S && "$D/current" --check; then return 0; fi
        i=$((i + 1))
    done
    return 1
}

case "${1:-}" in
install)
    new=$here/seamless-rendezvous
    [ -f "$new" ] || { echo "seamless-rendezvous is not next to this script" >&2; exit 1; }
    mkdir -p $D
    v=$(sha256sum "$new" | cut -c1-12)
    install -m 755 "$new" "$D/$v"
    old=$(readlink $D/current 2>/dev/null || true)
    if [ -n "$old" ] && [ "$old" != "$v" ]; then ln -sfn "$old" $D/previous; fi
    ln -sfn "$v" $D/current
    [ -f $U ] && cp $U $D/unit.previous
    install -m 644 "$here/seamless-rendezvous.service" $U
    systemctl daemon-reload
    systemctl enable --quiet $S
    systemctl restart $S
    if healthy; then
        echo "running, version $v"
        for f in $D/????????????; do n=$(basename "$f"); [ "$n" = "$v" ] || [ "$n" = "$(readlink $D/previous 2>/dev/null)" ] || rm -f "$f"; done
    else
        echo "the new version does not answer" >&2
        journalctl -u $S -n 15 --no-pager >&2 || true
        if [ -n "$old" ]; then ln -sfn "$old" $D/current; [ -f $D/unit.previous ] && cp $D/unit.previous $U; systemctl daemon-reload; systemctl restart $S; echo "the version before is back" >&2
        else systemctl disable --now --quiet $S; fi
        exit 1
    fi ;;
rollback)
    old=$(readlink $D/previous) || { echo "no version before this one" >&2; exit 1; }
    ln -sfn "$(readlink $D/current)" $D/previous
    ln -sfn "$old" $D/current
    systemctl restart $S
    healthy && echo "running, version $old" ;;
status)
    systemctl --no-pager --lines=5 status $S || true
    systemctl show $S -p MemoryCurrent -p CPUUsageNSec -p NRestarts ;;
uninstall)
    systemctl disable --now $S || true
    rm -f $U
    rm -rf $D
    systemctl daemon-reload
    echo removed ;;
*) echo "usage: $0 install|rollback|status|uninstall" >&2; exit 2 ;;
esac
