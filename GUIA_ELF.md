# Cómo convertir el proyecto en un `.elf` de PS2

Lo que tienes en esta carpeta es **el código fuente en C++ + los datos ya convertidos**.
El `.elf` se obtiene **compilando** ese código con el SDK de PS2 (PS2SDK). Nada de esto se pudo
compilar con el SDK real en la conversación (no había compilador de PS2 disponible), así que lo
probado es: la lógica y el render en un PC, y la sintaxis con cabeceras simuladas. Es normal que
al compilar por primera vez aparezcan 1 o 2 errores de nombres de funciones de gsKit/audsrv según
tu versión; abajo están los sitios donde mirar.

---

## 1. Qué necesitas instalar

**Opción recomendada: Docker (funciona igual en Windows, Linux y Mac).**

1. Instala Docker Desktop (Windows/Mac) o Docker Engine (Linux).
2. Descarga la imagen oficial del toolchain de PS2:
   ```
   docker pull ps2dev/ps2dev:latest
   ```
   Esa imagen trae el compilador (`mips64r5900el-ps2-elf-gcc`), el PS2SDK, gsKit y los módulos IOP.

**Opción alternativa (sin Docker):** instalar ps2dev a mano (https://github.com/ps2dev/ps2dev),
y definir las variables de entorno:
```
export PS2DEV=/usr/local/ps2dev
export PS2SDK=$PS2DEV/ps2sdk
export PATH=$PATH:$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PS2DEV/dvp/bin:$PS2SDK/bin
```

## 2. Qué carpeta usar

Descomprime el zip. La carpeta `ps2_level/` debe quedar así (si no la tocas, ya está así):

```
ps2_level/
├── Makefile
├── main.cpp          bucle principal
├── player.h/.cpp     PlayerBehaviour portado
├── game.h/.cpp       lógica: puertas, llaves, pilas, triggers, eventos, enemigos, objetivos
├── level2_ps2.h      datos del nivel (generado)
├── engine/           render.h cull.h collide.h mesh.h audio.h gfx_ps2.h
├── meshes/           *.msh   (394 mallas, incluidas 3 formas básicas de Unity)
├── textures/         *.png   (122 texturas, 59 usadas por level2; 8 bits con paleta)
├── audio/            *.pcm   (19 sonidos, 16 bits mono 22 kHz)
└── tools/            conversores Unity -> PS2 y vista previa en PC
```

## 3. Compilar

Desde la carpeta `ps2_level/`:

```
docker run -it --rm -v "$PWD:/src" -w /src ps2dev/ps2dev:latest make
```
(en Windows PowerShell usa `${PWD}` en vez de `$PWD`).

Si todo va bien aparece **`horror.elf`** en esa misma carpeta (≈1–2 MB). Eso es el ejecutable.
Los modelos, texturas y sonidos **no van dentro del ELF**: se cargan desde disco al arrancar.

### Si falla la compilación o el enlace

| Síntoma | Qué mirar |
|---|---|
| `gsFontM.h: No such file` | En `player.h` y `main.cpp` cambia `#include <gsFontM.h>` por `<gsToolkit.h>` o `<gsFont.h>` (según tu gsKit). |
| `undefined reference to gsKit_fontm_*` | Falta `-lgskit_toolkit` en `EE_LIBS` del Makefile (ya está). Si tu gsKit no lo trae, usa `-lgskit_toolkit` desde `$PS2SDK/ports/lib`. |
| `undefined reference to png_*` / `inflate` | Falta `ps2sdk-ports` (libpng y zlib). En la imagen `ps2dev` suelen venir; si no, instálalos desde https://github.com/ps2dev/ps2sdk-ports |
| `gsKit_set_clamp` / `gsKit_prim_triangle_texture_3d` no existe o tiene otros parámetros | Está todo en `engine/gfx_ps2.h`. Compara con `$PS2DEV/gsKit/include/gsKit.h` y `gsPrimitive.h` y ajusta esa llamada. |
| `audsrv_*` no existe / otros parámetros | Está todo en `engine/audio.h` (funciones `audioInit` y `audioUpdate`). Compara con `$PS2SDK/ee/include/audsrv.h`. |
| `padRead` / `padPortOpen` | Está en `player.cpp` (`initPad`, `readPad`). Compara con `$PS2SDK/ee/include/libpad.h`. |
| `multiple definition` | Un `.h` generado se incluyó en más de un `.cpp` con datos no estáticos. Los datos están como `static const`, así que no debería pasar. |

## 4. Dónde poner los datos y cómo ejecutar

El programa carga los archivos desde una **ruta base** (`GAME_ROOT`). Debe contener las carpetas
`meshes/`, `textures/` y `audio/`.

### A) En el emulador PCSX2 (lo más fácil para probar)

1. Abre PCSX2 y carga el ELF: menú **Sistema → Cargar ELF** (o *File → Run ELF*, según la versión).
2. Activa el **sistema de archivos del host** (en algunas versiones: *Configuración → Avanzado →
   “Enable Host Filesystem”*; el nombre y el lugar cambian entre versiones de PCSX2).
3. Deja el `horror.elf` y las carpetas `meshes/`, `textures/`, `audio/` en la misma carpeta, de modo que
   `host:meshes/...` las encuentre (es la ruta por defecto: `GAME_ROOT "host:"`).
4. El juego también intenta cargar `host:audsrv.irx`. Copia ese archivo junto al ELF; lo encuentras en
   el PS2SDK: `$PS2SDK/iop/irx/audsrv.irx` (dentro de la imagen Docker: `/usr/local/ps2dev/ps2sdk/iop/irx/audsrv.irx`).
   Sin él el juego arranca pero **sin sonido**.

### B) En una PS2 real

1. Necesitas poder ejecutar homebrew (FreeMcBoot, OPL, uLaunchELF u otro). Esto depende de tu consola.
2. **Por red (ps2client / ps2link):** deja las carpetas en tu PC y ejecuta desde ahí; `host:` apunta a tu PC.
3. **Por USB:** copia `ps2_level/` al pendrive, compila con la ruta USB y carga los drivers USB:
   ```
   make clean && make GAME_ROOT='"mass:/ps2_level/"'
   ```
   y en `main.cpp` (`loadIopModules`) añade la carga de `usbd.irx` y `usbhdfsd.irx` (están en
   `$PS2SDK/iop/irx/`). **Esto no está hecho ni probado**: requiere embeber los IRX o cargarlos desde otra ruta.
4. **Por CD/DVD (ISO):** los nombres de archivo largos de las texturas/sonidos no cumplen ISO9660 nivel 1
   (8.3); habría que renombrarlos. No recomendado todavía.

## 5. Controles

| PS2 | Acción |
|---|---|
| Stick izquierdo | Caminar |
| Stick derecho | Mirar |
| R1 | Correr |
| X | Interactuar (puertas, llaves, pilas, objetos) |
| Cuadrado | Encender / apagar linterna |
| Select (mantener) | Ver objetivos |
| Círculo | Saltar (sin gravedad real, ver límites) |
| Start | Menú de salir / reiniciar tras ganar o perder |

Flujo del juego (leído de tus scripts): suena la locución de objetivos → **Select** para empezar →
busca la linterna (objetivo 1) y los otros 5 objetos → pilas para recargar la linterna → llaves para
las 3 puertas cerradas → los triggers disparan sustos (calaveras, monstruos) → con los **6 objetivos**
ganas; si el latido llega a 0.3 pierdes.

## 6. Si va lento

En `engine/cull.h`, función `cullDefaults()`: baja `triBudget` (15000 → 8000) y/o `drawDistance` (40 → 30).
En `main.cpp`: `cam.maxEdgePx = 128` → `192` reduce triángulos extra por subdivisión.
Para texturas más livianas: `python3 tools/convert_textures.py --max 64` (y vuelve a copiar `textures/`).

## 7. Qué falta (honesto)

- **Probar en PS2/PCSX2 real**: nada se compiló con el PS2SDK real.
- **Animación de los personajes**: los 20 modelos con huesos (2 monstruos "Seu Barriga", Madruga, Kiko, Chaves) **sí están
  convertidos**, pero quedan en la *pose de la escena* (brazos en T), sin caminar ni animarse: la animación necesita los
  `AnimationClip` (curvas por hueso) y skinning en tiempo real o fotogramas horneados. Se redujeron a ~3.500 triángulos por
  personaje (el original tenía hasta 19.000 por monstruo); hay pequeñas grietas donde se ve la piel bajo la ropa.
- **Música de menús** (`intro`, `intro2`): convertida en `audio.json`, pero el nivel no la usa (no hay menú). El video de
  introducción (1.095 imágenes en `resources.assets`, 274 MB) no se convirtió.
- **Menú principal** y pantallas de victoria/derrota gráficas (hay texto).
- **Gravedad y escaleras**: el jugador camina sobre un plano; los `MeshCollider` grandes (paredes de casas,
  52 objetos) no tienen colisión.
- **Lightmaps** (luz horneada) y objetos arrastrables (`DragRigidbody`, física).
- **Puertas**: la animación original se aproxima con un giro de 90° alrededor del origen del objeto.
- **Multijugador** (`ServerController`, etc.): no se porta.
