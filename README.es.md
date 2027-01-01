# OpenLara para Game & Watch (Retro-Go SD)

*[In English](README.md)*

Tomb Raider 1 en la Game & Watch con [Retro-Go SD](https://github.com/sylverb/game-and-watch-retro-go-sd),
con el motor [OpenLara](https://github.com/XProger/OpenLara) de XProger. Es un fork de
[sylverb/openlara-retro-go-sd](https://github.com/sylverb/openlara-retro-go-sd).

Se juega con **tu propia copia del juego**: ni aquí ni en las versiones publicadas hay
datos de Tomb Raider. Es una versión de prueba: todos los niveles se pueden terminar
(comprobado en un ordenador) y se abren en la consola, pero ninguno se ha jugado allí
todavía entero.

## Instalar

1. Copia `OpenLara.bin` a `/homebrews/` en la tarjeta SD.
2. Prepara los niveles en un ordenador, a partir de tu Tomb Raider 1 de **PC**
   (los archivos `.PHD` de la carpeta `DATA`; la versión de PlayStation no sirve):

   ```bash
   python3 scripts/phd_to_pkd.py /ruta/a/TR1_PC -o sd_assets/openlara
   ```

   Si está la carpeta `FMV` y tienes `ffmpeg`, prepara también los vídeos.
   Los créditos y las demostraciones salen de la misma carpeta `DATA`:

   ```bash
   python3 scripts/credits_to_scr.py /ruta/a/TR1_PC/DATA -o sd_assets/openlara
   python3 scripts/phd_to_demo.py /ruta/a/TR1_PC/DATA sd_assets/openlara
   ```
3. Copia lo que haya en `sd_assets/openlara/` a `/homebrews/openlara/` en la tarjeta:

   | Archivo | Qué es | |
   |---------|--------|---|
   | `*.PKD` | Los niveles | hace falta |
   | `TITLE.SCR` | El fondo del título | opcional |
   | `TRACKS.AD4` | La música de la demo de OpenLara, y las voces si las añades (`music_to_ad4.py`) | opcional |
   | `*.AVI` | Los vídeos | opcional |
   | `END.SCR` y de `CRED0.SCR` a `CRED3.SCR` | Las imágenes de los créditos | opcional |
   | `LEVEL2.DEM` y `LEVEL3A.DEM` | Las demostraciones del título | opcional |

4. Abre OpenLara en la lista de homebrew. Se recomienda Retro-Go SD 2.0.0 o posterior.

## Botones

| Consola | Juego |
|---------|-------|
| Cruceta | Moverse |
| B | **Acción** (disparar, agarrarse, palancas, bloques) / aceptar |
| A | Saltar, nadar / cancelar |
| GAME | Andar (mantener) |
| GAME + B | Sacar o guardar el arma |
| GAME + A | Voltereta |
| GAME + TIME | Mirar alrededor (mantener, con la cruceta) |
| TIME | Inventario; con el pasaporte se guarda, se carga y se sale al título |
| START (Zelda) | Sacar o guardar el arma |
| SELECT (Zelda) | Andar (mantener) |
| PAUSE/SET | Menú de Retro-Go |

Pulsa GAME primero y después A o B.

## Partidas

- El pasaporte guarda y carga **cuatro** partidas. Los archivos son `OPENLARA.SAV` (la
  de las primeras versiones) y de `OPENLARA2.SAV` a `OPENLARA4.SAV`, junto a los
  niveles; las opciones están en `OPENLARA.CFG`.
  - Guardar: TIME, abajo, B en el pasaporte, elige una de las cuatro y B. Un
    mensaje dice si se ha guardado o no.
  - Cargar: TIME, abajo, B en el pasaporte, izquierda, elige la partida y B. Desde el
    título, B en el pasaporte.
- Guardar, guardar y salir y apagar, en el menú de Retro-Go, también conservan el juego.
- Las partidas pueden dejar de valer de una versión a otra. En ese caso el juego no las
  carga, pero no las estropea.

## Qué cambia respecto al original

- Larson, el vaquero, el patinador, Mr. T y la mano de Midas ya no cierran el juego, y
  los enemigos no se quedan congelados.
- Funcionan las salas que cambian, los bloques, la lava, las bolas, los pinchos, las
  espadas, las prensas, las llamas, los puentes, la barca, la cabaña, los huevos, el
  gigante y Natla.
- Se puede guardar y cargar, que en la consola no estaba hecho.
- Cambiar de nivel no cuelga la consola, y una partida larga no llena la memoria externa.
- Botones nuevos, con todo al alcance en los dos modelos.
- Armas, munición y botiquines como en el original: Lara empieza con las pistolas,
  encuentra lo demás, la munición se gasta y pierde las armas en las minas de Natla. Un
  nivel elegido en la lista empieza con lo normal para él.
- El resumen al acabar cada nivel, y los créditos al terminar el juego.
- Los mutantes y los centauros revientan en trozos.
- La imagen es de 320x240, todos los puntos de la pantalla, y no de 240x160 estirada
  (`make HIRES=0` compila la antigua).
- Volumen de la música y de los efectos por separado.
- Las demostraciones grabadas, si nadie toca el título durante un rato.
- Las voces de los jefes, el sonido de ambiente de los niveles y el de las cuatro
  escenas, con un guion que los saca de tu propia copia del juego (`music_to_ad4.py`,
  explicado en el README en inglés). La parte del CD solo se ha probado, por ahora, con
  un CD inventado.

Falta, comparado con el juego original de PC:

- Elegir los botones.

No hay multijugador.

## Créditos

- [XProger](https://github.com/XProger/OpenLara): OpenLara, el motor.
- [sylverb](https://github.com/sylverb): Retro-Go SD y este port a la Game & Watch.
- julenvitoria: los cambios de este fork.
- Carátula: dibujo propio para este proyecto; el título usa la letra Cinzel (SIL OFL).
- Tomb Raider pertenece a sus dueños. Este proyecto no tiene relación con ellos.

Cómo compilarlo y el resto de detalles, en el [README en inglés](README.md).
