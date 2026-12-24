#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# file: 14_build_and_deploy.sh - build in WSL and copy the .so to the Linux RT target.
# It runs inside WSL; Eclipse calls it through a .bat (section 9.3).
# Save it with LF line endings: with CRLF, bash fails
# with "cannot execute" or "bad interpreter", depending on the version.
# CAUTION: it overwrites the target's library. Only with the MainDevice stopped and machine power removed.
set -euo pipefail                 # -e: stop at the first error; -u: an undefined
                                  # variable = error; pipefail: an error in a | counts

# ---- parameters (set them for each installation) ------------------------------------
TARGET_HOST="${TARGET_HOST:?TARGET_HOST is missing (the address of the target)}"
TARGET_USER="operator"                         # SSH user on the target
TARGET_DIR="/home/operator/tests"              # destination directory of the .so
KEY="$HOME/.ssh/id_ed25519_target"             # key with no passphrase, for this only
EXPECTED_GCC="${EXPECTED_GCC:-}"               # "package version": dpkg-query -W gcc-NN, on the target
TARGET_GLIBC="${TARGET_GLIBC:-2.35}"           # "ldd --version" on the target
ARTIFACT="bin/libapp.so"                       # what make produces
GOAL="${1:-all}"                               # Eclipse passes all or clean

# ---- 1. the compiler is the expected one --------------------------------------------
if [ -n "$EXPECTED_GCC" ]; then
    PACKAGE=$(echo "$EXPECTED_GCC" | awk '{print $1}')      # awk splits at spaces or tabs
    VERSION=$(echo "$EXPECTED_GCC" | awk '{print $2}')
    INSTALLED=$(dpkg-query -W -f='${Version}' "$PACKAGE")   # only the version, without the name
    [ "$INSTALLED" = "$VERSION" ] ||
        { echo "ERROR: $PACKAGE is '$INSTALLED', expected '$VERSION'"; exit 1; }
fi

# ---- 2. build -------------------------------------------------------------------------
make "$GOAL"
[ "$GOAL" = "clean" ] && exit 0                # cleaning deploys nothing
[ -f "$ARTIFACT" ] || { echo "ERROR: $ARTIFACT was not generated"; exit 1; }

# ---- 3. do not require a newer glibc than the target's --------------------------------
# || true: if the binary requires none, grep fails and pipefail would stop the script with no message
NEEDED=$(objdump -T "$ARTIFACT" | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1 | cut -d_ -f2 || true)
NEWEST=$(printf '%s\n%s\n' "$NEEDED" "$TARGET_GLIBC" | sort -V | tail -1)    # the newer of the two
if [ -n "$NEEDED" ] && [ "$NEWEST" != "$TARGET_GLIBC" ]; then
    echo "ERROR: the binary requires glibc $NEEDED and the target has $TARGET_GLIBC"; exit 1
fi
echo "=== glibc OK: requires up to ${NEEDED:-none}, the target has $TARGET_GLIBC ==="

# ---- 4. the entry points are exported (chapter 7) -------------------------------------
# no -q: grep -q exits at the first match, nm dies of SIGPIPE, and pipefail counts it as an error
for f in app_start app_cycle; do
    nm -D --defined-only "$ARTIFACT" | grep " T $f\$" >/dev/null ||
        { echo "ERROR: $f is not exported"; exit 1; }
done

# ---- 5. copy and check that what arrived is identical ---------------------------------
SSH_OPTS=(-i "$KEY" -o BatchMode=yes -o StrictHostKeyChecking=accept-new)
scp "${SSH_OPTS[@]}" "$ARTIFACT" "$TARGET_USER@$TARGET_HOST:$TARGET_DIR/"
LOCAL=$(sha256sum "$ARTIFACT" | cut -d' ' -f1)
DEST="$TARGET_DIR/$(basename "$ARTIFACT")"
REMOTE=$(ssh "${SSH_OPTS[@]}" "$TARGET_USER@$TARGET_HOST" "sha256sum $DEST" | cut -d' ' -f1)
echo "    local : $LOCAL"
echo "    remote: $REMOTE"
[ "$LOCAL" = "$REMOTE" ] || { echo "ERROR: the file on the target is not the one just built"; exit 1; }
echo "=== DEPLOYMENT OK ==="
