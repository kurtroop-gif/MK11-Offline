#!/usr/bin/env bash
# Offline source build. Run from the repository root. No game installation or signing.
set -euo pipefail
export LC_ALL=C PYTHONPATH="$PWD" PYTHONDONTWRITEBYTECODE=1
python3 -B native/ota/preflight.py "${MK11_TEST_PRX:?Set MK11_TEST_PRX to a previous release PRX}"
SDK=${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to the directory containing link.x}
LD=${PS4_LD:-ld.lld-18}
CC=${PS4_CC:-clang}
D="$PWD/work/native"
O="$PWD/work/standalone"
N="$PWD/native"
SQL="$O/sqlite-amalgamation-3470200"
BLAKE="$O/Python-3.11.11/Modules/_blake2/impl"
G="$PWD/vendor/GoldHEN_Plugins_SDK"
sha256sum -c build-support/inputs.sha256
mkdir -p "$D"
T=$(mktemp -d "$D/build.XXXXXXXX")
cp "$G/source/Detour.c" "$T/Detour.c"
patch --batch "$T/Detour.c" < build-support/Detour.patch
for step in schema shop_build sha_source tables; do python3 "build-support/$step.py"; done
target=(-target x86_64-pc-freebsd12-elf -fPIC -nostdinc -isystem "$SDK/include")
resource=$("$CC" -print-resource-dir)/include
adapter=("${target[@]}" -ffunction-sections -fno-builtin -I"$G/include" -I"$N" -funwind-tables -Os -std=gnu11)
"$CC" "${adapter[@]}" -ffreestanding -c "$G/crt/crtprx.c" -o "$T/crtprx.o"
for unit in storage loadout_bindings; do
    "$CC" "${adapter[@]}" -c "$N/$unit.c" -o "$T/$unit.o"
done
sdk_objects=()
for unit in Detour GoldHEN HDE64 Patcher Syscall Utilities; do
    src="$G/source/$unit.c"
    if [[ $unit == Detour ]]; then src="$T/Detour.c"; fi
    "$CC" "${adapter[@]}" -D__USE_KLOG__ -DDEBUG=0 -c "$src" -o "$T/$unit.o"
    sdk_objects+=("$T/$unit.o")
done
ar rcs "$T/sdk-ps4.a" "${sdk_objects[@]}"
sql=(-DSQLITE_ENABLE_MEMSYS5 -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION
    -DSQLITE_TEMP_STORE=3 -DSQLITE_MAX_MMAP_SIZE=0 -DSQLITE_DEFAULT_CACHE_SIZE=-128
    -DSQLITE_DEFAULT_MEMSTATUS=0 -DSQLITE_DQS=0 -DNDEBUG -fvisibility=hidden
    -O1 -ffunction-sections -fdata-sections)
"$CC" "${target[@]}" "${sql[@]}" -fshort-wchar -U__FreeBSD__ -idirafter "$resource" \
    -include "$N/diagnostics/stat14.h" -c "$SQL/sqlite3.c" -o "$T/sqlite3.o"
for unit in ws ag_read; do
    "$CC" "${target[@]}" -I"$SQL" -DNDEBUG -I"$D" -I"$BLAKE" -DNATIVE_LITTLE_ENDIAN \
        -std=gnu11 -Wall -Wextra -Werror -O2 -D__ORBIS__ -fshort-wchar -U__FreeBSD__ \
        -idirafter "$resource" -c "$N/$unit.c" -o "$T/$unit.o"
done
ar rcs "$T/liblogin.a" "$T"/{ws,ag_read}.o
flags=("${target[@]}" -fshort-wchar -I"$resource" -I"$N" -I"$G/include" -I"$T"
       -ffunction-sections -fno-builtin -O1 -std=gnu11)
"$CC" "${flags[@]}" -c "$N/plugin_main.c" -o "$T/plugin_main.o"
for unit in worker login profile shop transactions gear; do
    "$CC" "${flags[@]}" -D__ORBIS__ -U__FreeBSD__ -I"$D" -I"$BLAKE" -DNATIVE_LITTLE_ENDIAN \
        -I"$SQL" -include "$N/diagnostics/stat14.h" -include "$N/probe.h" -c "$N/$unit.c" -o "$T/$unit.o"
done
for unit in monocypher monocypher-ed25519; do
    "$CC" "${flags[@]}" -c "$N/ota/$unit.c" -o "$T/$unit.o"
done
cd "$T"
: >required.inc
for pass in 1 2 3 4; do
    "$CC" "${flags[@]}" -c "$N/launch_check.c" -o gate.o
    "$LD" -m elf_x86_64 -pie --gc-sections --undefined=_fini --undefined=module_start --undefined=module_stop \
        --script "$SDK/link.x" -e _init --eh-frame-hdr crtprx.o storage.o loadout_bindings.o sdk-ps4.a \
        plugin_main.o worker.o login.o profile.o shop.o transactions.o gear.o monocypher.o monocypher-ed25519.o \
        sqlite3.o gate.o liblogin.a -L"$SDK/lib" -lkernel -lSceLibcInternal -lc -lSceNet -lSceSysmodule -o probe.elf
    nm -u probe.elf | awk '{print "\"" $2 "\","}' >found.inc
    if cmp -s found.inc required.inc; then break; fi
    if [[ $pass == 4 ]]; then exit 1; fi
    cp found.inc required.inc
done
test -s required.inc
"$SDK/bin/linux/create-fself" -in=probe.elf -out=probe.oelf --lib=mk11-offline.prx --paid 0x3800000000000011
echo "Output: $T/mk11-offline.prx"
echo '70da9398c188307e1036b2cd59c34b273608cc587afc27b1bf4db3e1ba666ce0  mk11-offline.prx' |sha256sum -c -
