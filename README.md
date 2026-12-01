# Port de un juego de terror de Unity (3.5.7) a PS2 — PS2SDK + gsKit

**Estado:** código completo del nivel principal con lógica, audio y render. **No se ha compilado con el PS2SDK real ni
ejecutado en una PS2/PCSX2.** Lo verificado: lógica de juego completa en PC (`/tmp/game_test` → ver `tools/`),
render en PC con un rasterizador propio que usa el mismo `render.h`/`cull.h`/`mesh.h`, mezclador de audio, colisiones,
y sintaxis de `main.cpp`/`player.cpp`/`game.cpp` contra cabeceras simuladas del SDK.

Para generar el `.elf` lee **[GUIA_ELF.md](GUIA_ELF.md)**.

## Estructura
| Ruta | Qué es |
|---|---|
| `main.cpp` | Bucle principal: pad → jugador → colisión → lógica → culling → dibujo → audio |
| `player.h/.cpp` | `PlayerBehaviour` portado (movimiento, correr, linterna, susto, muerte, HUD) |
| `game.h/.cpp` | Lógica del nivel portada del IL de `Assembly-CSharp.dll`: puertas, llaves, pilas, linterna, objetos, triggers, `EventsBehaviour`, `EnemyBehaviour`, `ObjectivesBehaviour` |
| `level2_ps2.h` | Datos del nivel **generados**: 719 objetos, 399 colliders, 96 entidades con sus parámetros reales |
| `engine/render.h` | Pipeline 3D por software (recorte, proyección, niebla, subdivisión) |
| `engine/cull.h` | Distancia de dibujado + cono de visión + presupuesto de triángulos |
| `engine/collide.h` | Colisión del jugador contra cajas orientadas |
| `engine/mesh.h` | Cargador de `.msh` |
| `engine/audio.h` | Mezclador de audio por software sobre `audsrv` |
| `engine/gfx_ps2.h` | Backend gsKit |
| `meshes/ textures/ audio/` | Assets convertidos (`.msh`, PNG 8 bits, PCM 16 bits 22 kHz) |
| `tools/` | Conversores y lector de IL: ver abajo |

## Herramientas (`tools/`)
| Script | Para qué |
|---|---|
| `unity35.py` | Lector de archivos serializados de Unity 3.5 (formato v9, sin typetree) |
| `ildump.py` | Desensamblador de IL de .NET: lee qué hacen los scripts de `Assembly-CSharp.dll` sin ILSpy |
| `unity_fields.py` | Lee los campos públicos (valores del Inspector) de un MonoBehaviour |
| `export_level.py`, `level_dump.py` | Extracción de la escena: transformaciones, componentes, parámetros |
| `convert_textures.py` | Texture2D → PNG 8 bits con paleta, máx. 128 px |
| `convert_meshes.py`, `unity_mesh.py` | Mesh → `.msh` (+ cubo/esfera/plano integrados de Unity); `unity_mesh.py` también lee huesos/pesos y reduce triángulos |
| `convert_audio.py` | AudioClip → PCM 16 bits mono 22 kHz (requiere ffmpeg) |
| `unity_to_ps2.py` | Genera `levelN_ps2.h`; **hornea la pose de la escena en los personajes con huesos** y los reduce a ~3.500 triángulos |
| `preview.cpp`, `modelview.cpp`, `make_preview_textures.py` | Vista previa de la escena y visor de un modelo aislado (`modelview 0 20 salida.ppm`) |

Regenerar todo (orden importante):
```
python3 tools/convert_textures.py --data RUTA/Juego_Data --out . --max 128   # (usa --out textures si prefieres)
python3 tools/convert_meshes.py   --data RUTA/Juego_Data --out meshes
python3 tools/convert_audio.py    --data RUTA/Juego_Data --out audio
python3 tools/unity_to_ps2.py     --data RUTA/Juego_Data --level level2 --out .
```
(`convert_textures.py --out textures`, `convert_meshes.py --out meshes`, `convert_audio.py --out audio`.)

## Aviso sobre GitHub
El juego usa personajes e imágenes de *El Chavo del Ocho* (Televisa). Sube a un repositorio público **solo el código**
(`.gitignore` ya excluye `meshes/`, `textures/`, `audio/`, `level*.json`) salvo que tengas permiso del autor del juego.

## Pruebas en PC (`tools/tests/`, cabeceras simuladas en `tools/stubs/`)
```
cd ps2_level
g++ -std=c++11 -O2 -Itools/stubs -I. -Iengine tools/tests/game_test.cpp game.cpp player.cpp -o game_test && ./game_test   # lógica completa
g++ -O2 -Iengine tools/tests/audio_test.cpp -o audio_test && ./audio_test                                                 # mezclador
g++ -O2 -I. -Iengine tools/tests/collide_test.cpp -o collide_test && ./collide_test                                       # colisiones
g++ -std=c++11 -fsyntax-only -D_EE -Itools/stubs -I. -Iengine main.cpp game.cpp player.cpp                              # sintaxis de la rama PS2
```
(`game_test` carga los sonidos desde una ruta absoluta; cámbiala en el archivo si mueves la carpeta.)
