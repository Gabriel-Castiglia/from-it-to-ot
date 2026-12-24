#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# file: 20_verify_app.sh - does this application (.so) go with this MainDevice?
# Dry-run verification (section 5.7): it starts neither the MainDevice nor the application.
# Usage: ./20_verify_app.sh <maindevice-executable> <application.so> [stack-library.so ...]
MD=$1; APP=$2; shift 2
for f in "$MD" "$APP"; do
  nm -D "$f" >/dev/null 2>&1 || { echo "ERROR     nm cannot read $f" >&2; exit 2; }
done
bad=0
# 1. What the application ASKS FOR: each undefined symbol has to be defined in the
#    executable or in the stack libraries. Two kinds are filtered out: the versioned ones
#    (@, from libc) and the weak ones that gcc adds, which nobody resolves and nobody needs.
nm -D --defined-only "$MD" "$@" 2>/dev/null | awk '$2 ~ /^[TWBDRi]$/ {print $3}' | sort -u > /tmp/def.$$
nm -D --undefined-only "$APP" | awk '{print $2}' | grep -v '@' \
  | grep -vE '^(__gmon_start__|_ITM_(de)?registerTMCloneTable|__cxa_finalize)$' | sort -u > /tmp/und.$$
while read -r s; do
  grep -qx "$s" /tmp/def.$$ ||
    { echo "MISSING   $s (the application uses it and the MainDevice does not have it)"; bad=1; }
done < /tmp/und.$$
# 2. What the application OFFERS: each app_* entry point it defines has to appear as
#    text in the executable (it is the name passed to dlsym). If it does not appear,
#    nobody will ever call it, and loading the application gives no error at all.
for s in $(nm -D --defined-only "$APP" | awk '$2 == "T" && $3 ~ /^app_/ {print $3}'); do
  strings "$MD" | grep -qx "$s" ||
    { echo "NOT CALLED $s (the application offers it and the MainDevice does not know it)"; bad=1; }
done
# 3. The libraries that the application needs, resolved.
n=$(ldd "$APP" | grep -c 'not found')
[ "$n" -eq 0 ] || { echo "LDD       $n unresolved libraries"; bad=1; }
rm -f /tmp/def.$$ /tmp/und.$$
[ $bad -eq 0 ] && echo "OK        $(basename "$APP") with $(basename "$MD")"
exit $bad
