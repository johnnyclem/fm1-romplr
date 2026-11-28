#!/bin/sh
# Exercise the boot guard without a device. A stub systemctl records restarts.
set -u
root=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
guard=$root/autorun.sh
fail=0

check() {
    name=$1
    if sh "$guard"; then
        :
    else
        echo "FAIL $name: guard exited $?"
        fail=1
    fi
}

assert_log() {
    name=$1
    needle=$2
    if grep -F -q "$needle" "$LOG"; then
        echo "ok $name"
    else
        echo "FAIL $name: log missing [$needle]"
        echo "---- log ----"
        cat "$LOG"
        fail=1
    fi
}

assert_absent() {
    name=$1
    path=$2
    if [ -e "$path" ]; then
        echo "FAIL $name: $path exists"
        fail=1
    else
        echo "ok $name"
    fi
}

setup() {
    work=$(mktemp -d)
    export RMPLR_GUARD_TEST=1
    export RMPLR_STOCK=$work/stock
    export RMPLR_LOG=$work/boot.log
    export RMPLR_DROPIN=$work/rmplr.conf
    export RMPLR_RUN_SO=$work/run.so
    export RMPLR_READY=$work/hooks
    export RMPLR_SERVICE=ac50
    export RMPLR_WAIT=1
    export LOG=$RMPLR_LOG
    mkdir -p "$work/bin" "$work/autorun"
    cp "$guard" "$work/autorun/autorun.sh"
    chmod +x "$work/autorun/autorun.sh"
    guard_run=$work/autorun/autorun.sh
    cat > "$work/bin/systemctl" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$RMPLR_CALLS"
if [ "$1" = restart ] && [ "${RMPLR_READY_ON_RESTART:-}" = 1 ] && [ ! -f "$RMPLR_READY" ]; then
    printf 'ok\n' > "$RMPLR_READY"
fi
exit 0
EOF
    chmod +x "$work/bin/systemctl"
    export PATH="$work/bin:$PATH"
    export RMPLR_CALLS=$work/calls
    : > "$RMPLR_CALLS"
}

stock_file() {
    python3 - "$1" <<'PY'
import hashlib, pathlib, sys
path = pathlib.Path(sys.argv[1])
body = b"A" * 4096 + b"B" * 100
path.write_bytes(body)
print(len(body))
print(hashlib.sha256(body).hexdigest())
print(hashlib.sha256(body[:4096]).hexdigest())
PY
}

so_file() {
    python3 - "$1" "$2" <<'PY'
import pathlib, sys
path, glibc = sys.argv[1], sys.argv[2]
hdr = bytearray(64)
hdr[0:4] = b"\x7fELF"
hdr[4] = 2
hdr[5] = 1
hdr[16] = 3
hdr[18] = 0xB7
pathlib.Path(path).write_bytes(bytes(hdr) + glibc.encode() + b"\0")
PY
}

# The published constants stay in the script that ships.
grep -q 'b6584cba76e416e432ad202509099d34373dc2c3d6a8fb625f5678bf0193b508' "$guard" || { echo "FAIL full hash constant"; fail=1; }
grep -q '44507c7a7d3029c411b2e3780ea286ca3e08b7e3ffd7b5047d52f73bf5299d1f' "$guard" || { echo "FAIL prefix hash constant"; fail=1; }
grep -q 'EXPECT_SIZE=119243440' "$guard" || { echo "FAIL size constant"; fail=1; }

setup
guard=$guard_run
check missing
assert_log missing "stock executable missing"
assert_absent missing-dropin "$RMPLR_DROPIN"
[ ! -s "$RMPLR_CALLS" ] && echo "ok missing does not restart" || { echo "FAIL missing restarted"; fail=1; }

setup
guard=$guard_run
eval "$(stock_file "$RMPLR_STOCK" | { read -r size; read -r full; read -r prefix; printf 'export RMPLR_EXPECT_SIZE=%s RMPLR_EXPECT_FULL=%s RMPLR_EXPECT_PREFIX=%s\n' "$size" "deadbeefdeadbeefdeadbeefdeadbeefdeadbeefdeadbeefdeadbeefdeadbeef" "$prefix"; })"
check bad-full
assert_log bad-full "full sha256"
assert_absent bad-full-dropin "$RMPLR_DROPIN"

setup
guard=$guard_run
eval "$(stock_file "$RMPLR_STOCK" | { read -r size; read -r full; read -r prefix; printf 'export RMPLR_EXPECT_SIZE=%s RMPLR_EXPECT_FULL=%s RMPLR_EXPECT_PREFIX=%s\n' "$size" "$full" "deadbeefdeadbeefdeadbeefdeadbeefdeadbeefdeadbeefdeadbeefdeadbeef"; })"
check bad-prefix
assert_log bad-prefix "prefix sha256"
assert_absent bad-prefix-dropin "$RMPLR_DROPIN"

setup
guard=$guard_run
eval "$(stock_file "$RMPLR_STOCK" | { read -r size; read -r full; read -r prefix; printf 'export RMPLR_EXPECT_SIZE=%s RMPLR_EXPECT_FULL=%s RMPLR_EXPECT_PREFIX=%s\n' "$size" "$full" "$prefix"; })"
so_file "$work/autorun/rmplr.so" "GLIBC_2.40"
check bad-glibc
assert_log bad-glibc "needs glibc 2.40"
assert_absent bad-glibc-dropin "$RMPLR_DROPIN"

setup
guard=$guard_run
eval "$(stock_file "$RMPLR_STOCK" | { read -r size; read -r full; read -r prefix; printf 'export RMPLR_EXPECT_SIZE=%s RMPLR_EXPECT_FULL=%s RMPLR_EXPECT_PREFIX=%s\n' "$size" "$full" "$prefix"; })"
printf 'not an elf' > "$work/autorun/rmplr.so"
check bad-elf
assert_log bad-elf "not an AArch64 shared library"
assert_absent bad-elf-dropin "$RMPLR_DROPIN"

setup
guard=$guard_run
eval "$(stock_file "$RMPLR_STOCK" | { read -r size; read -r full; read -r prefix; printf 'export RMPLR_EXPECT_SIZE=%s RMPLR_EXPECT_FULL=%s RMPLR_EXPECT_PREFIX=%s\n' "$size" "$full" "$prefix"; })"
real=$(CDPATH= cd -- "$root/../.." && pwd)/build/rmplr-pack/rmplr.so
if [ ! -f "$real" ]; then
    echo "FAIL real-elf: $real missing"
    fail=1
else
    cp "$real" "$work/autorun/rmplr.so"
    export RMPLR_READY_ON_RESTART=1
    check real-elf
    assert_log real-elf "rmplr.so is AArch64 ET_DYN"
    assert_log real-elf "hooks installed"
    unset RMPLR_READY_ON_RESTART
fi

setup
guard=$guard_run
eval "$(stock_file "$RMPLR_STOCK" | { read -r size; read -r full; read -r prefix; printf 'export RMPLR_EXPECT_SIZE=%s RMPLR_EXPECT_FULL=%s RMPLR_EXPECT_PREFIX=%s\n' "$size" "$full" "$prefix"; })"
so_file "$work/autorun/rmplr.so" "GLIBC_2.17 GLIBC_2.34"
export RMPLR_READY_ON_RESTART=1
check hooks-ready
assert_log hooks-ready "hooks installed"
[ -f "$RMPLR_DROPIN" ] && echo "ok drop-in kept" || { echo "FAIL drop-in removed after success"; fail=1; }
grep -q "restart ac50" "$RMPLR_CALLS" && echo "ok one restart" || { echo "FAIL restart"; cat "$RMPLR_CALLS"; fail=1; }
restarts=$(grep -c '^restart ' "$RMPLR_CALLS")
[ "$restarts" = 1 ] && echo "ok no rollback restart" || { echo "FAIL restart count $restarts"; fail=1; }

setup
guard=$guard_run
eval "$(stock_file "$RMPLR_STOCK" | { read -r size; read -r full; read -r prefix; printf 'export RMPLR_EXPECT_SIZE=%s RMPLR_EXPECT_FULL=%s RMPLR_EXPECT_PREFIX=%s\n' "$size" "$full" "$prefix"; })"
so_file "$work/autorun/rmplr.so" "GLIBC_2.34"
unset RMPLR_READY_ON_RESTART
check hooks-timeout
assert_log hooks-timeout "restore stock"
assert_absent hooks-timeout-dropin "$RMPLR_DROPIN"
restarts=$(grep -c '^restart ' "$RMPLR_CALLS")
[ "$restarts" = 2 ] && echo "ok rollback restarts stock" || { echo "FAIL rollback restart count $restarts"; cat "$RMPLR_CALLS"; fail=1; }

if [ "$fail" = 0 ]; then
    echo "guard tests passed"
else
    echo "guard tests failed"
    exit 1
fi
