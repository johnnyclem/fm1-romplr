#!/bin/sh
# RmPLR boot guard for the stock MPC Sample app.
#
# Two published identities of /usr/bin/MPC Sample, firmware 1.3.0.12, must
# both match. They are not substitutes for each other:
#   FULL    sha256sum of every byte. SampleBoot firmware.txt labels this
#           1.3.0.12. Same command the device runs: sha256sum of the file.
#   PREFIX  sha256sum of the first 4096 bytes. mpc-sample-sdk v0.8.0
#           docs/22 and build-mod.sh publish this for the same path.
#   SIZE    119243440 bytes, the size named in mpc-sample-sdk docs/17.
# A file that fails any one of them is left alone. The stock service is
# not restarted and LD_PRELOAD is not set.
#
# This tree does not contain Update.img, so the two published hashes were
# not recomputed from one local binary. Requiring both is the check.

set -u

DIR=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
STOCK=${RMPLR_STOCK:-/usr/bin/MPC Sample}
SO="$DIR/rmplr.so"
RUN_SO=${RMPLR_RUN_SO:-/run/rmplr.so}
DROPIN=${RMPLR_DROPIN:-/run/systemd/system/ac50.service.d/rmplr.conf}
READY=${RMPLR_READY:-/run/rmplr.hooks}
LOG=${RMPLR_LOG:-$DIR/boot.log}
SERVICE=${RMPLR_SERVICE:-ac50}
WAIT=${RMPLR_WAIT:-20}

FULL=b6584cba76e416e432ad202509099d34373dc2c3d6a8fb625f5678bf0193b508
PREFIX=44507c7a7d3029c411b2e3780ea286ca3e08b7e3ffd7b5047d52f73bf5299d1f
EXPECT_SIZE=119243440
if [ "${RMPLR_GUARD_TEST:-}" = 1 ]; then
    FULL=${RMPLR_EXPECT_FULL:-$FULL}
    PREFIX=${RMPLR_EXPECT_PREFIX:-$PREFIX}
    EXPECT_SIZE=${RMPLR_EXPECT_SIZE:-$EXPECT_SIZE}
fi

log() {
    printf '%s\n' "$*" >> "$LOG"
    sync
}

refuse() {
    log "refuse: $1"
    exit 0
}

restore_stock() {
    log "restore stock: $1"
    rm -f "$DROPIN" "$RUN_SO" "$READY"
    systemctl daemon-reload
    systemctl restart "$SERVICE"
    log "stock service restarted without RmPLR"
}

hash_of() {
    sha256sum "$1" | cut -d ' ' -f 1
}

prefix_hash() {
    dd if="$1" bs=4096 count=1 2>/dev/null | sha256sum | cut -d ' ' -f 1
}

elf_ok() {
    # 64-bit LSB, ET_DYN, EM_AARCH64. The previous check formatted the header
    # with od and matched it with a '?' pattern. This unit's boot log got past
    # both firmware hashes and then refused a valid AArch64 rmplr.so, so this
    # check uses only dd and sha256sum, the same tools as the stock hash.
    #   bytes 0..6   7f 45 4c 46 02 01
    #   bytes 16..20 03 00 b7 00
    ident=$(dd if="$1" bs=1 count=6 2>/dev/null | sha256sum | cut -d ' ' -f 1)
    kind=$(dd if="$1" bs=1 skip=16 count=4 2>/dev/null | sha256sum | cut -d ' ' -f 1)
    if [ "$ident" = "786d95ff4308ec8ee6ce17efdaa94531800558a865f1db5c979a86d4b651fd51" ] \
        && [ "$kind" = "34b5e140752bbea7f41522e191bdc87e8fef1869baae8fe4f697382a61890b23" ]; then
        return 0
    fi
    log "elf slices ident=$ident kind=$kind"
    return 1
}

glibc_ok() {
    found=$2
    : > "$found"
    LC_ALL=C tr -c 'A-Za-z0-9._' '\n' < "$1" | sed -n 's/^GLIBC_//p' > "$found.vers"
    if [ ! -s "$found.vers" ]; then
        return 1
    fi
    while read -r version; do
        major=${version%%.*}
        rest=${version#*.}
        minor=${rest%%.*}
        case $major in *[!0-9]*|'') continue ;; esac
        case $minor in *[!0-9]*|'') continue ;; esac
        if [ "$major" -gt 2 ] || { [ "$major" -eq 2 ] && [ "$minor" -gt 39 ]; }; then
            printf '%s\n' "$version" >> "$found"
        fi
    done < "$found.vers"
    [ ! -s "$found" ]
}

log "RmPLR guard start"

if [ ! -f "$STOCK" ]; then
    refuse "stock executable missing: $STOCK"
fi
size=$(wc -c < "$STOCK" | tr -d ' ')
if [ "$size" != "$EXPECT_SIZE" ]; then
    refuse "stock size $size, expected $EXPECT_SIZE"
fi

got_full=$(hash_of "$STOCK")
if [ "$got_full" != "$FULL" ]; then
    refuse "full sha256 $got_full"
fi
got_prefix=$(prefix_hash "$STOCK")
if [ "$got_prefix" != "$PREFIX" ]; then
    refuse "prefix sha256 $got_prefix"
fi
log "stock executable matches 1.3.0.12 full and first-4096 sha256"

if [ ! -f "$SO" ]; then
    refuse "rmplr.so missing"
fi
if ! elf_ok "$SO"; then
    refuse "rmplr.so is not an AArch64 shared library"
fi
bad=$(mktemp)
if ! glibc_ok "$SO" "$bad"; then
    if [ -s "$bad" ]; then
        need=$(tr '\n' ' ' < "$bad")
        rm -f "$bad" "$bad.vers"
        refuse "rmplr.so needs glibc $need"
    fi
    rm -f "$bad" "$bad.vers"
    refuse "rmplr.so has no glibc version"
fi
rm -f "$bad" "$bad.vers"
log "rmplr.so is AArch64 ET_DYN, glibc at most 2.39"

rm -f "$READY"
cp "$SO" "$RUN_SO" || refuse "could not copy rmplr.so to $RUN_SO"
chmod 755 "$RUN_SO" || true
mkdir -p "$(dirname "$DROPIN")"
printf '[Service]\nEnvironment=LD_PRELOAD=%s\n' "$RUN_SO" > "$DROPIN"
log "drop-in written, restarting $SERVICE"
systemctl daemon-reload
systemctl restart "$SERVICE"

waited=0
while [ "$waited" -lt "$WAIT" ]; do
    if [ -f "$READY" ]; then
        log "hooks installed after ${waited}s"
        exit 0
    fi
    sleep 1
    waited=$((waited + 1))
done

restore_stock "hooks did not report ready within ${WAIT}s"
exit 0
