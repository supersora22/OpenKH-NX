# Pruebas

No hacen falta para usar ni para compilar la app con `codigo/build.bat`. Sirven para probarla en Linux sin la consola.

- `emu.py` y `run.sh`: ejecutan el `.nro` real en un emulador del procesador, con las funciones de la consola imitadas.
  Hace falta `pip install unicorn`, `aarch64-linux-gnu-nm` y el `.elf` de la misma compilación (`ELF=...`).
  Ejemplo: `ELF=openkh-nx.elf ./run.sh prueba 's+sa' "" 'autor/arena\nm0\n'`
- `off.bin`: posiciones de los datos de libnx que usa `emu.py`. Se genera al compilar `off.c` con las cabeceras de libnx.
- `xbuild.sh` y `mknro.py`: compilan sin el devkitPro completo, con `DKP=` apuntando a sus carpetas `libnx`, `devkitA64` y `portlibs`.
- `comparar.cpp`: compara archivo a archivo lo que aplica la app con un paquete hecho a mano.
- `juego.py`: crea paquetes inventados, rellenos de la letra x, para las pruebas. `run.sh` lo usa solo.
- `mods`: mods inventados.
