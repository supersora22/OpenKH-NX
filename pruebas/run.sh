#!/bin/bash
# run.sh nombre teclas [juego] [lista de mods]     NRO=... ELF=... para usar otro binario
# teclas: a b x y l r z(ZL) Z(ZR) + - u d < > , s = captura
H=$(cd "$(dirname "$0")" && pwd); W=${WORK:-/tmp/openkh-pruebas}/$1; rm -rf "$W"; mkdir -p "$W"/{o,sd/atmosphere/contents,sd/switch/openkh-nx/mods}
G=${3:-${WORK:-/tmp/openkh-pruebas}/juego}; [ -d "$G" ] || python3 "$H/juego.py" "$G"
r=$W/sd/switch/openkh-nx; cp -r "$H/mods" "$r/mods/bbs"; [ -n "$4" ] && printf "$4" > "$r/mods-BBS.txt"; [ -n "$PRE" ] && eval "$PRE"
timeout -s INT ${LIM:-280} python3 -u "$H/emu.py" "${NRO:-$H/../SD/switch/openkh-nx/openkh-nx.nro}" "${ELF:-/tmp/openkh-nx.elf}" "$W/sd" "$G" "$W/o" "$2" > "$W/log" 2>&1
grep -vE '^INT|sin simbolo' "$W/log" | tail -2; ls "$W/o"
