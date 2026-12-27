# OpenKH-NX 0.9.1

Por **supersora22**. · [English](README.md)

Gestor de mods de OpenKH para **Kingdom Hearts**, **Kingdom Hearts II** y **Birth by Sleep** (KINGDOM HEARTS HD 1.5+2.5 ReMIX, versión nativa de Switch).
Lee los mismos `mod.yml` que el Mod Manager de PC y los compila en la propia consola.

> Proyecto de fans no oficial, sin relación con Square Enix, Disney ni Nintendo.
> Tampoco formo parte del equipo original de OpenKH: es un proyecto aparte basado en su trabajo, así que no les
> escribas a ellos por los problemas de esta app.
> Necesitas tu propia copia del juego y una Switch con Atmosphère.

## Poner

1. Descarga `openkh-nx.nro` de [Releases](https://github.com/supersora22/OpenKH-NX/releases) y cópialo en `/switch/openkh-nx/` de la SD. La app crea las demás carpetas.
2. Con la app abierta, la pestaña Descargar (`ZL`/`ZR`) baja mods de GitHub. También puedes copiar mods a `/switch/openkh-nx/install/` en `.zip`, `.bbspcpatch`, `.kh1pcpatch` o `.kh2pcpatch`
   (o ya descomprimidos en `/switch/openkh-nx/mods/bbs/<mod>/`, `mods/kh1/<mod>/` o `mods/kh2/<mod>/`).
3. Mantén R sobre el icono de KINGDOM HEARTS hasta que salga el menú homebrew y abre OpenKH-NX.
   La primera vez pregunta "¿Leer archivos de la colección?". Si aceptas, cierra todo y ábrela otra vez igual.
   Con R hay que abrirla cada vez que quieras aplicar cambios con `+`. Para jugar o descargar mods no hace falta.
   Si cambias de mods a menudo, activa `−` > Ajustes > Guardar los originales y podrás aplicarlos también desde el Álbum.
   No mantengas R al entrar en un juego desde el menú de la colección: puede colgar la consola.
4. Elige el juego con la cruceta (izquierda o derecha); los tres salen siempre arriba. Cada uno tiene sus mods y perfiles, y aplicar uno no toca los demás.
5. Descarga mods en su pestaña, o usa `−` > Instalar mods en .zip. Actívalos con `A`, ordénalos con `L`/`R` y pulsa `+` para compilar.
6. Sal y arranca el juego normal, sin mantener R.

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
mod.yml          título, autor, descripción, game: bbs, kh1 o kh2, y assets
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
- "Buscar actualizaciones" compara el último commit. Al actualizar un mod instalado solo se bajan los archivos que han cambiado; si han cambiado casi todos, o GitHub no da la lista de archivos, se baja entero.
- GitHub no admite archivos de más de 100 MB, y los de Git LFS no van en la descarga.
- No subas los `.hed/.pkg` `bbs_*`, `kh1_*` ni `kh2_*`: declara los archivos en `mod.yml`.
- Si son demasiados para declararlos, quita `assets` y ponlos en carpetas de paquete junto a `mod.yml`
  (`kh1_first/remastered/...`, `bbs_first/original/...`). Esto solo funciona en OpenKH-NX, no en PC.
- La carpeta `atmosphere` usa `010090C022978001` para Kingdom Hearts, `010090C022978003` para Kingdom Hearts II y `010090C022978004` para Birth by Sleep.
- En `atmosphere` solo se aceptan `exefs` y `romfs` de esta colección y `exefs_patches/<nombre>/*.ips`.
- Los `.txt`, `.ini`, `.cfg`, `.json` y `.toml` de `romfs` son ajustes: si el usuario los cambia, se conservan.

### Que tu mod salga en la app

Ponle a tu repositorio la etiqueta **`openkhnx-mod`** (en su página de GitHub: la rueda junto a **About** > **Topics**) y la app
lo enseña en la pestaña Descargar. GitHub puede tardar unos minutos.

- El repositorio tiene que ser público, con `mod.yml` en la raíz y `game: bbs`, `game: kh1` o `game: kh2` dentro.
- Puedes añadir también la etiqueta `bbs`, `kh1` o `kh2`: la lista carga antes.
- Úsala solo en mods que funcionen en Switch. Si el tuyo también es para PC, deja además `openkh-mod`.
- Si tu rama principal es la versión de PC, pon la de Switch en una rama llamada **`nswitch-mod`**, con su propio `mod.yml` en la raíz.
  Si esa rama existe, la app enseña e instala esa en vez de la principal.

Los mods etiquetados los publica cada autor y no los revisa nadie. Instala solo los que te den confianza.

Para tener tu propia lista, crea un repositorio con `downloadable-mods.json`:

```json
{ "mods": { "bbs": [ { "repo": "tu-usuario/tu-mod" } ], "kh1": [ { "repo": "tu-usuario/tu-mod-kh1" } ], "kh2": [ { "repo": "tu-usuario/tu-mod-kh2" } ] } }
```

Una lista también puede ocultar repositorios que usen la etiqueta: `"hidden": [ "usuario/repositorio" ]`, junto a `mods`.

Añádela en la app en Descargar > Añadir un catálogo (se guarda en `/switch/openkh-nx/catalogs.txt`).
La app trae [nswitch-kh-mods](https://github.com/supersora22/nswitch-kh-mods), una lista de mods que funcionan en Switch, donde puedes proponer el tuyo. Si no, cualquiera puede instalar tu mod
escribiendo `usuario/repositorio`.

## Para modders: archivos .arc nuevos (Birth by Sleep)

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
Se guardan sin comprimir en `/switch/openkh-nx/extracted/<juego>/original` y `.../remastered`, con la misma
estructura que usa OpenKH en PC. Extraer todo Birth by Sleep ocupa unos 9,6 GB y son unos 53.000 archivos. Se puede cancelar y seguir otro día.

No hace falta extraer nada para usar mods: la app lee el juego directamente.

## Qué escribe

Dentro de `atmosphere`, solo el primer paquete de cada juego: `bbs_first` en `/atmosphere/contents/010090C022978004/romfs/`,
`kh1_first` en `/atmosphere/contents/010090C022978001/romfs/` y `kh2_first` en `/atmosphere/contents/010090C022978003/romfs/`.
Si ya tenías uno puesto a mano, lo guarda en la carpeta `previous` de la app, pone tus mods
encima y lo devuelve a su sitio con "Quitar todos los mods".
Los archivos de `atmosphere` de cada mod se copian a su sitio; si ya había otro, se guarda y se devuelve al quitar el mod.

Los perfiles, el estado y las copias de Kingdom Hearts y Kingdom Hearts II están en `/switch/openkh-nx/juegos/kh1/` y `kh2/`; los de Birth by Sleep siguen en `/switch/openkh-nx/`.

Con "Guardar los originales" activado (viene desactivado), copia en `/switch/openkh-nx/base/usados/` solo los archivos
originales que usan tus mods: suelen ser unos pocos MB. Volverá a pedir R para un mod que use otros archivos.
Al desactivarlo se borran.

El permiso de lectura añade los juegos de la colección a la lista de programas que los homebrew pueden leer, dentro de `/atmosphere/hbl.nsp`.
La copia del original queda en `/switch/openkh-nx/hbl-original.nsp` y se deshace con `−` > Ajustes > Quitar el permiso de lectura.
Al actualizar Atmosphère se pierde y la app lo vuelve a pedir.

El resultado de la última compilación queda en `/switch/openkh-nx/log.txt`.

## Compatibilidad

| | |
|---|---|
| `copy` (también `type: internal`), `bbsarc` (BBS), `kh1ardresource` (KH1), `multi`, `required`, `platform`, `game` | Sí |
| `remastered/...`, `raw/...`, colecciones con opciones | Sí |
| Parches con carpetas `bbs_first/original/...`, `kh1_first/original/...` o `kh2_first/original/...` | Sí |
| Scripts Lua y DLL de PC | No: se omiten con aviso |
| `binarc`, `kh2msg` (no en japonés), `imgd`, `imgz`, `fac` (KH2) | Sí |
| `listpatch` (KH2): `trsr`, `item`, `fmlv`, `lvup`, `bons`, `atkp`, `lvpm`, `objentry`, `plrp`, `cmd`, `enmp`, `sklt`, `przt`, `magc`, `btlv`, `vtbl`, `limt`, `memt`, `fmab`, `prty` | Sí |
| `areadatascript`, `spawnpoint`, `bdscript`, `synthpatch` y otras tablas (KH2) | No: se omiten con aviso |
| Mods con carpeta `atmosphere` (`subsdk`, `.ips`, `romfs`) | Sí |
| Repositorios privados y Git LFS | No |

## Compilar

Ejecuta `build.bat` (necesita `switch-dev` y `switch-zlib` de devkitPro).
`herramientas/build-cli.sh` genera una versión de escritorio para probar mods sin la consola.

## Licencias

Basado en OpenKH (Apache 2.0): https://github.com/OpenKH/OpenKh. Incluye libyaml (MIT) stb (dominio público) y EB Garamond (SIL Open Font License 1.1).
