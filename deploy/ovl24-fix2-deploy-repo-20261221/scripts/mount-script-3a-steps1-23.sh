# mount-script-3a steps [01]-[23] (unpack + validation), independent OVL24-fix2 update.
# The 23 command bodies are byte-for-byte unchanged from the first-deploy OVL24 script.
# OVL24-fix2 bundle layout (shared core/req/guard unchanged; fix2 key-root-cause mod segment):
#   core  off=0     len=11032 sha256=f38d18eb8433aa132e30773d0936ddd3786970a29f3f1f219e96965f7f2d06af fnv1a_32=01dfa030
#   req   off=11032 len=1168  sha256=e28a10863bd9a50800023967235583d1c1f2a0d7032b442713900cb40e9b9f65 fnv1a_32=12e386f8
#   guard off=12200 len=13436 sha256=b471c99624910def3f0d315a8a6e2381e987a433774e28de8fb784c228666cc5 fnv1a_32=87d13be7
#   mod   off=25636 len=104760 sha256=2210e24a149f6e8154e090ca4cd1279226fb8656bd454443588e5051b9c189b6 fnv1a_32=90e1e169 (code 104224 B / FNV 62a2a1be; BSS 491520)
# bundle total 130396 B sha256=b0154d00705f2519890c3b5510875621f55edd3713823389d24164665eaa82a9 fnv1a_32=d0d5f5f3
# OVL24-fix2: canonical shared event->ACT mapping + canonical bridge/gateway; UI rendering code and persistent pack bytes unchanged; SMOD flags 0x4 (no AUTO_ON, default OFF).
# The four dd/tail commands below stay byte-for-byte consistent with these offsets.
busybox cat /proc/uptime; busybox cat /proc/162/maps | busybox head -3 || busybox grep -E 'libObj.so|libtestcmd.so|viewUnified2.so' /proc/162/maps
busybox cat /proc/162/stat
busybox mkdir -p /tmp_bt || mkdir -p /tmp_bt
busybox grep -q ' /tmp_bt ' /proc/mounts || busybox mount -t tmpfs -o size=16m,mode=0755 tmpfs /tmp_bt
busybox grep ' /tmp_bt ' /proc/mounts || echo TMP_BT_MOUNT_FAILED
busybox mkdir -p /tmp_bt/mlv2 /tmp_bt/mods || mkdir -p /tmp_bt/mlv2 /tmp_bt/mods
busybox dd if=/tmp/jiritsu/c2.bin of=/tmp_bt/mlv2/core.bin bs=1 skip=0 count=11032
busybox dd if=/tmp/jiritsu/c2.bin of=/tmp_bt/mlv2.req bs=1 skip=11032 count=1168
busybox dd if=/tmp/jiritsu/c2.bin of=/tmp_bt/mlv2_guard bs=1 skip=12200 count=13436
busybox tail -c +25637 /tmp/jiritsu/c2.bin > /tmp_bt/mods/MenuOverlay.mod
busybox wc -c /tmp_bt/mlv2/core.bin /tmp_bt/mlv2.req /tmp_bt/mlv2_guard /tmp_bt/mods/MenuOverlay.mod
busybox chmod 700 /tmp_bt/mlv2_guard || chmod 700 /tmp_bt/mlv2_guard
busybox --list
/tmp_bt/mlv2_guard fnv /tmp_bt/mlv2/core.bin
/tmp_bt/mlv2_guard fnv /tmp_bt/mlv2.req
/tmp_bt/mlv2_guard fnv /tmp_bt/mlv2_guard
/tmp_bt/mlv2_guard fnv /tmp_bt/mods/MenuOverlay.mod
busybox sha256sum /tmp_bt/mlv2/core.bin /tmp_bt/mlv2.req /tmp_bt/mlv2_guard /tmp_bt/mods/MenuOverlay.mod 2>&1 || echo NO_SHA256SUM_APPLET
busybox dd if=/proc/162/mem of=/tmp_bt/cave_pre.bin bs=1 skip=67168256 count=2048
/tmp_bt/mlv2_guard fnv /tmp_bt/cave_pre.bin
busybox cat /proc/162/maps > /tmp_bt/maps_pre.txt
busybox grep -E 'libObj.so|libtestcmd.so|viewUnified2.so' /proc/162/maps
BASES_OK=0; busybox grep -q '^063bd000-' /proc/162/maps && busybox grep -q '^0400c000-' /proc/162/maps && busybox grep -q '^162a0000-' /proc/162/maps && BASES_OK=1; echo BASES_OK=$BASES_OK
