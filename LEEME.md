# OpenKH-NX 0.8.1

Por **supersora22**. · [English](README.md)

Gestor de mods de OpenKH para **Birth by Sleep** (KINGDOM HEARTS HD 1.5+2.5 ReMIX, versión nativa de Switch).
Lee los mismos `mod.yml` que el Mod Manager de PC y los compila en la propia consola.

> Proyecto de fans no oficial, sin relación con Square Enix, Disney ni Nintendo.
> Tampoco formo parte del equipo original de OpenKH: es un proyecto aparte basado en su trabajo, así que no les
> escribas a ellos por los problemas de esta app.
> Necesitas tu propia copia del juego y una Switch con Atmosphère.

## Poner

1. Descarga `openkh-nx.nro` de [Releases](https://github.com/supersora22/OpenKH-NX/releases) y cópialo en `/switch/openkh-nx/` de la SD. La app crea las demás carpetas.
2. Con la app abierta, la pestaña Descargar (`ZL`/`ZR`) baja mods de GitHub. También puedes copiar mods a `/switch/openkh-nx/install/` en `.zip` o `.bbspcpatch`
   (o ya descomprimidos en `/switch/openkh-nx/mods/bbs/<mod>/`).
3. Mantén R sobre el icono de KINGDOM HEARTS hasta que salga el menú homebrew y abre OpenKH-NX.
   La primera vez pregunta "¿Leer archivos de la colección?". Si aceptas, cierra todo y ábrela otra vez igual.
   Con R hay que abrirla cada vez que quieras aplicar cambios con `+`. Para jugar o descargar mods no hace falta.
   Si cambias de mods a menudo, activa `−` > Ajustes > Guardar los originales y podrás aplicarlos también desde el Álbum.
   No mantengas R al entrar en Birth by Sleep desde el menú de la colección: puede colgar la consola.
4. Descarga mods en su pestaña, o usa `−` > Instalar mods en .zip. Actívalos con `A`, ordénalos con `L`/`R` y pulsa `+` para compilar.
5. Sal y arranca el juego normal, sin mantener R.

El primero de la lista gana si dos mods tocan el mismo archivo, igual que en PC. La app marca con "Choca" el mod que pierde algo;
`X` enseña qué archivos son y quién gana.

## Idioma

Español e inglés. Usa el de la consola (inglés si no es español) y se cambia en `−` > Ajustes > Idioma.
Para añadir otro: copia `codigo/source/idiomas/en.inc`, traduce la segunda columna, apúntalo en `source/core/lang.cpp`
y comprueba que no falte nada con `herramientas/idiomas.py`.

## Actualizar la app

Usa `−` > Ajustes > Actualizar la app. Baja la última versión publicada en GitHub y pregunta antes de instalarla.
Tus mods, perfiles y ajustes se conservan.

## Perfiles

La pestaña Perfil guarda conjuntos de mods distintos: cuáles están activados, su orden y sus opciones.
`A` usa el perfil y pregunta si quieres aplicarlo, `X` crea uno vacío, `Y` copia el seleccionado, `R` le cambia el nombre y `−` lo borra.
Lo que cambies en la pestaña Mods se guarda solo en el perfil activo. Las partidas guardadas del juego son comunes a todos.

## Publicar tu mod en GitHub

Un mod es un repositorio público con esta estructura (la misma de OpenKH, más `atmosphere`):

```
mod.yml          título, autor, descripción, game: bbs y assets
icon.png         opcional
preview.png      opcional
assets/...       los archivos que cita mod.yml
atmosphere/      opcional, solo Switch
  contents/010090C022978004/exefs/subsdk2
  contents/010090C022978004/romfs/mimod/config.txt
  exefs_patches/Mi mod/<BUILDID>.ips
```

- La app baja la rama principal, o la que indiques con `usuario/repositorio@rama`. Así un solo repositorio puede tener
  el catálogo en la rama principal y un mod en cada rama. En el catálogo: `{ "repo": "tu-usuario/mods-switch@mi-mod" }`.
- "Buscar actualizaciones" compara el último commit.
- GitHub no admite archivos de más de 100 MB, y los de Git LFS no van en la descarga.
- No subas `bbs_*.hed/.pkg`: declara los archivos en `mod.yml`.
- En `atmosphere` solo se aceptan `exefs` y `romfs` de esta colección y `exefs_patches/<nombre>/*.ips`.
- Los `.txt`, `.ini`, `.cfg`, `.json` y `.toml` de `romfs` son ajustes: si el usuario los cambia, se conservan.

Para tener tu propia lista, crea un repositorio con `downloadable-mods.json`:

```json
{ "mods": { "bbs": [ { "repo": "tu-usuario/tu-mod" } ] } }
```

y añádelo en la app en Descargar > Añadir un catálogo (se guarda en `/switch/openkh-nx/catalogs.txt`).
La app trae [nswitch-kh-mods](https://github.com/supersora22/nswitch-kh-mods), una lista de mods que funcionan en Switch, donde puedes proponer el tuyo. Si no, cualquiera puede instalar tu mod
escribiendo `usuario/repositorio`.

## Para modders: archivos .arc nuevos

Si solo cambias texturas o archivos que ya existen en el juego, no necesitas esto.

Si tu mod añade un `.arc` nuevo, o con más texturas que el original, y la app avisa de
"el juego no usa el recurso HD...", descarga `tabla-texturas.html` de [Releases](https://github.com/supersora22/OpenKH-NX/releases)
y ábrelo en el navegador. Arrastra tu `.arc` y sus texturas, di cuál es cada una y usa
el archivo que te guarda. Necesita OpenKH-NX 0.6.4 o posterior.

Detalles técnicos: es una tabla detrás del último archivo del `.arc`, alineada a 16 bytes.
Por cada textura HD: nombre (32 bytes, 31 caracteres como mucho) y posición de su textura
SD dentro del `.arc` (4 bytes, little-endian). Las que no estén en la tabla se pierden.

## Extraer archivos del juego

`−` > Extraer archivos del juego abre un explorador. `A` entra en una carpeta, `X` extrae lo seleccionado
(un archivo, una carpeta o todo) e `Y` incluye o quita las texturas HD.
Se guardan sin comprimir en `/switch/openkh-nx/extracted/bbs/original` y `.../remastered`, con la misma
estructura que usa OpenKH en PC. Extraer todo ocupa unos 9,6 GB y son unos 53.000 archivos. Se puede cancelar y seguir otro día.

No hace falta extraer nada para usar mods: la app lee el juego directamente.

## Qué escribe

Dentro de `atmosphere`, solo `bbs_first.hed` y `bbs_first.pkg` en `/atmosphere/contents/010090C022978004/romfs/`.
Si ya tenías un `bbs_first` puesto a mano, lo guarda en `/switch/openkh-nx/previous/`, pone tus mods
encima y lo devuelve a su sitio con "Quitar todos los mods".
Los archivos de `atmosphere` de cada mod se copian a su sitio; si ya había otro, se guarda y se devuelve al quitar el mod.

Con "Guardar los originales" activado (viene desactivado), copia en `/switch/openkh-nx/base/usados/` solo los archivos
originales que usan tus mods: suelen ser unos pocos MB. Volverá a pedir R para un mod que use otros archivos.
Al desactivarlo se borran.

El permiso de lectura añade Birth by Sleep a la lista de programas que los homebrew pueden leer, dentro de `/atmosphere/hbl.nsp`.
La copia del original queda en `/switch/openkh-nx/hbl-original.nsp` y se deshace con `−` > Ajustes > Quitar el permiso de lectura.
Al actualizar Atmosphère se pierde y la app lo vuelve a pedir.

El resultado de la última compilación queda en `/switch/openkh-nx/log.txt`.

## Compatibilidad

| | |
|---|---|
| `copy` (también `type: internal`), `bbsarc`, `multi`, `required`, `platform`, `game` | Sí |
| `remastered/...`, `raw/...`, colecciones con opciones | Sí |
| Parches con carpetas `bbs_first/original/...` | Sí |
| Scripts Lua y DLL de PC | No: se omiten con aviso |
| `binarc`, `listpatch`, `kh2msg` y demás métodos de KH1/KH2 | No: se omiten con aviso |
| Mods con carpeta `atmosphere` (`subsdk`, `.ips`, `romfs`) | Sí |
| Repositorios privados y Git LFS | No |

## Compilar

Ejecuta `build.bat` (necesita `switch-dev` y `switch-zlib` de devkitPro).
`herramientas/build-cli.sh` genera una versión de escritorio para probar mods sin la consola.

## Licencias

Basado en OpenKH (Apache 2.0): https://github.com/OpenKH/OpenKh. Incluye libyaml (MIT) stb (dominio público) y EB Garamond (SIL Open Font License 1.1).
