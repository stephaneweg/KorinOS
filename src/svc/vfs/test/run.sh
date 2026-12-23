#!/bin/sh
# run.sh : les essais de vfs sous Linux (pathtest.c : chemins, alias, points de montage). sh src/svc/vfs/test/run.sh
set -e
cd "$(dirname "$0")/../../../.."
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
{
	echo "#pragma once"
	sed -nE 's/^(SYS_[A-Z0-9_]+)[[:space:]]*=[[:space:]]*(0x[0-9A-Fa-f]+).*/#define \1 \2/p' src/inc/syscalls.inc
} > "$W/korin_sys_nr.h"
${CC:-cc} -std=gnu11 -O1 -g -w -fno-builtin -ffunction-sections -fdata-sections -Wl,--gc-sections \
	-fsanitize=undefined -fno-sanitize=alignment \
	-I "$W" -I src/svc/common -I src/lib/korinrt -I src/kits/common -I src/svc/vfs \
	src/svc/vfs/test/pathtest.c -o "$W/pathtest"
"$W/pathtest"
