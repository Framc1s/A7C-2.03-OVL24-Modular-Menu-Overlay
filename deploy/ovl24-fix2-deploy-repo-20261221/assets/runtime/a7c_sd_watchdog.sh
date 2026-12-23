#!/bin/sh
# a7c_sd_watchdog.sh v4 — A7C 掉电/卡死现场看门狗
#
# 启动（root shell，必须保留 stderr 供启动诊断）：
#   busybox rm -f /tmp/jiritsu/watchdog.alive
#   busybox sh /tmp/jiritsu/a7c_sd_watchdog.sh </dev/null >/tmp/jiritsu/wd-launch.log 2>&1 &
#
# 停止：
#   busybox rm -f /tmp/jiritsu/watchdog.alive
#
# A7C 2.03 实测 busybox 无 nohup/awk/ps applet；本脚本只依赖已验证的基础 applet。
# A7C 2.03 无 SD 卡 POSIX 挂载点。首选 /tmp/jiritsu（持久 flash，断电不丢，
# GET_FILE 免 root 可读；主机读取前必须 jcmd 2 MOUNT 00 00）。
# 产物：heartbeat.log、events.log、LAST-KNOWN.txt、snapshots/。

INTERVAL=2
BASE=""

for d in /tmp/jiritsu /sdcard /mnt/sdcard /storage/sdcard0 /setting/zvc; do
    if [ "$d" = "/setting/zvc" ]; then busybox mkdir -p "$d" 2>/dev/null; fi
    if [ -d "$d" ] && busybox touch "$d/.wdtest" 2>/dev/null; then
        busybox rm -f "$d/.wdtest"
        BASE="$d/a7c-watchdog"
        break
    fi
done

if [ -z "$BASE" ]; then
    echo "watchdog: no writable persistent base"
    exit 1
fi

busybox mkdir -p "$BASE/snapshots" || exit 1
HB="$BASE/heartbeat.log"
EV="$BASE/events.log"
LK="$BASE/LAST-KNOWN.txt"
ALIVE=/tmp/jiritsu/watchdog.alive
# alive 是运行态标志；持久 flash 可能跨重启残留，启动时必须重建。
busybox rm -f "$ALIVE"
busybox touch "$ALIVE" || exit 1

# 清理旧心跳，避免把上次启动误判成本次存活；events 保留作历史。
: > "$HB"
: > "$LK"

ev() {
    echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> "$EV"
    sync
}

ev "watchdog v4 start base=$BASE pid=$$"

prev_im=""
prev_tb=""
prev_ovl_size=""
prev_mod_size=""
prev_inst_hash=""

while [ -f "$ALIVE" ]; do
    ts=$(date '+%H%M%S')

    # im.elf 存活与线程数；不用 awk。
    set -- $(busybox pidof im.elf 2>/dev/null)
    im_pid=${1:-}
    if [ -n "$im_pid" ]; then
        im_alive=1
        threads=$(busybox ls /proc/$im_pid/task 2>/dev/null | busybox wc -l)
    else
        im_alive=0
        threads=0
    fi

    if busybox grep -q ' /tmp_bt ' /proc/mounts 2>/dev/null; then tb=1; else tb=0; fi

    ovl_size=$(busybox wc -c < /tmp_bt/mods/ovl_state.log 2>/dev/null || echo -1)
    mod_size=$(busybox wc -c < /tmp_bt/mods/mod_loader.log 2>/dev/null || echo -1)
    inst_size=$(busybox wc -c < /tmp/jiritsu/mlv2_install.log 2>/dev/null || echo -1)

    up_raw=unknown
    read up_raw _ < /proc/uptime 2>/dev/null
    up=${up_raw%%.*}

    echo "$ts im=$im_alive thr=$threads tmpbt=$tb ovl=${ovl_size}B mod=${mod_size}B inst=${inst_size}B up=${up}s" >> "$HB"

    [ "$im_alive" != "$prev_im" ] && [ -n "$prev_im" ] && ev "im.elf alive $prev_im -> $im_alive"
    [ "$tb" != "$prev_tb" ] && [ -n "$prev_tb" ] && ev "tmp_bt mounted $prev_tb -> $tb"
    [ "$ovl_size" != "$prev_ovl_size" ] && [ "$prev_ovl_size" = "-1" ] && [ "$ovl_size" != "-1" ] && ev "ovl_state.log APPEARED size=$ovl_size"
    [ "$mod_size" != "$prev_mod_size" ] && [ "$prev_mod_size" = "-1" ] && [ "$mod_size" != "-1" ] && ev "mod_loader.log APPEARED size=$mod_size"

    # install.log 内容变化即快照；文件名不含 vfat 非法冒号。
    inst_hash=""
    set -- $(busybox sha256sum /tmp/jiritsu/mlv2_install.log 2>/dev/null)
    inst_hash=${1:-}
    if [ -n "$inst_hash" ] && [ "$inst_hash" != "$prev_inst_hash" ]; then
        busybox cp /tmp/jiritsu/mlv2_install.log "$BASE/snapshots/install-$ts.log" 2>/dev/null
        ev "install.log snapshot sha=${inst_hash} size=$inst_size"
        prev_inst_hash="$inst_hash"
    fi

    if [ "$ovl_size" != "$prev_ovl_size" ] && [ "$ovl_size" != "-1" ] && [ -n "$prev_ovl_size" ]; then
        busybox cp /tmp_bt/mods/ovl_state.log "$BASE/snapshots/ovl_state-latest.log" 2>/dev/null
        ev "ovl_state.log size $prev_ovl_size -> $ovl_size (copied)"
    fi
    if [ "$mod_size" != "$prev_mod_size" ] && [ "$mod_size" != "-1" ] && [ -n "$prev_mod_size" ]; then
        busybox cp /tmp_bt/mods/mod_loader.log "$BASE/snapshots/mod_loader-latest.log" 2>/dev/null
        ev "mod_loader.log size $prev_mod_size -> $mod_size (copied)"
    fi

    prev_im=$im_alive
    prev_tb=$tb
    prev_ovl_size=$ovl_size
    prev_mod_size=$mod_size

    {
        echo "ts=$(date '+%Y-%m-%d %H:%M:%S')"
        echo "im_alive=$im_alive pid=$im_pid threads=$threads"
        echo "tmp_bt_mounted=$tb"
        echo "ovl_state=$ovl_size mod_loader=$mod_size install_log=$inst_size"
        echo "uptime=${up}s"
        echo "--- last 3 heartbeat ---"
        busybox tail -3 "$HB" 2>/dev/null
    } > "$LK.tmp" && busybox mv "$LK.tmp" "$LK"

    sync
    busybox sleep $INTERVAL
done

ev "watchdog exit (alive flag removed)"
sync
