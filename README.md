# nouaNX

**Tu Switch, con un menú de inicio que sí se siente tuyo.**

nouaNX reemplaza el menú HOME de las consolas con Atmosphère por uno de cristal esmerilado. Tus juegos van en
tarjetas que dejan ver el fondo, la pantalla toma la imagen del juego que eliges y casi todo se puede cambiar a tu gusto.

**[Descargar la última versión](../../releases/latest)** · [Cómo se instala](#instalar) · [Cómo se agregan las carátulas](#agregar-carátulas-y-fondos) ·
[Cómo se quita](#volver-al-menú-de-nintendo)

![La pantalla de inicio con tarjetas horizontales](docs/inicio.png)

**¿Prefieres ver las carátulas completas?** Cambia a las tarjetas verticales en Ajustes > Apariencia.

![La pantalla de inicio con tarjetas verticales](docs/verticales.png)

## Tus juegos, a tu manera

- **Colecciones:** junta los juegos y homebrew que quieras. Uno puede estar en varias.
- **Pestañas:** decide cuáles se ven, en qué orden y con cuál empieza el menú.
- **Juegos ocultos:** quita un juego de la vista sin borrarlo.
- **Tiempo de juego** en cada tarjeta.

| Opciones de un juego | Colecciones |
|---|---|
| ![Las opciones de un juego](docs/juego.png) | ![Una colección con tres juegos](docs/colecciones.png) |

## Hazlo tuyo

![Las miniaturas, carátulas y fondos disponibles para un juego](docs/imagenes.png)

- **Imágenes:** mira juntas todas las miniaturas, carátulas y fondos disponibles para un juego y elige los que más te
  gusten, de SteamGridDB (con tu clave) o tuyos. Si no eliges carátula, nouaNX busca una por ti.
- **Temas:** transparente, claro, oscuro, automático según la hora, adaptativo al juego o con tu propio color.
- **Fondos:** la imagen de cada juego o una foto tuya, desde el Álbum o la tarjeta SD.
- **Tarjetas:** horizontales, con una grande y las demás cuadradas, o verticales, con la carátula completa.
- **Pantalla de bloqueo:** luces suaves, tu foto, el juego en pausa o el color del tema.
- **Botón −:** abre lo que tú elijas, sea un juego, un homebrew o una app del sistema.
- **Sonidos:** dos paquetes incluidos, y puedes agregar los tuyos.

| Pantalla de bloqueo | Ajustes |
|---|---|
| ![La pantalla de bloqueo](docs/bloqueo.png) | ![Los ajustes de apariencia](docs/ajustes.png) |

## Fácil de usar

- **Tutorial:** la primera vez te enseña los controles sobre tu propio menú, en unos pasos cortos. Puedes repetirlo
  cuando quieras.
- **Panel rápido con R:** brillo, volumen, Wi-Fi, modo avión, Bluetooth y los accesos que elijas, en el orden que quieras.
- **Ajustes manteniendo R:** todo en una sola pantalla.
- **Homebrew:** ábrelo dentro de un juego, con toda la memoria, o sobre el Álbum.
- **En tu idioma:** español, inglés o portugués, según el de la consola.
- **Actualizaciones desde la consola:** nouaNX te avisa cuando hay una versión nueva y la instalas sin sacar la tarjeta SD.
  Hasta la luz del botón HOME puede avisarte.

| Panel rápido | Apps del sistema |
|---|---|
| ![El panel rápido](docs/panel.png) | ![La pestaña Sistema, con el Álbum](docs/sistema.png) |

## Antes de instalar

- Necesitas una Switch con **Atmosphère**.
- Está hecho y probado en una Switch Lite con sistema 23.0.1 y Atmosphère 1.12.1. Si lo usas en otro modelo o
  versión, [cuéntame cómo te fue](https://github.com/nouamx/nouaNX/issues).
- nouaNX no se conecta a los servidores de Nintendo.

> **Importante.** Con una consola modificada no entres a la eShop ni a otros servicios de Nintendo: pueden bloquearla.

## Instalar

1. Descarga `noua-nx-<versión>.zip` de [Releases](../../releases/latest).
2. Apaga la consola y pon la tarjeta SD en tu computadora.
3. Si existe, guarda una copia de `atmosphere/contents/0100000000001000`, si no existe, haz caso omiso a este paso.
4. Copia las carpetas `atmosphere` y `switch` del zip a la raíz de la tarjeta y acepta reemplazar.
5. Enciende la consola. El tutorial te enseña el resto.

¿Vienes de CardsNX? La primera vez, nouaNX trae tus nombres, carátulas elegidas, juegos fijados y clave de SteamGridDB.

## Agregar carátulas y fondos

nouaNX los descarga de [SteamGridDB](https://www.steamgriddb.com). Solo necesitas internet en la consola y una clave
gratuita:

1. En tu teléfono o computadora, inicia sesión en SteamGridDB con tu cuenta de Steam. Si no tienes, crearla es gratis.
2. Genera tu clave en [Preferences > API](https://www.steamgriddb.com/profile/preferences/api). Es personal: no la compartas.
3. En la consola, ve a Ajustes > Pestañas y juegos > Carátulas > **Clave de SteamGridDB**, escríbela y presiona +.
4. Ahí mismo, elige **Descargar todo otra vez**. Las imágenes aparecen conforme pasas por tus juegos.

**¿No quieres escribirla con el control?** En esa misma pantalla, elige **Poner la clave con el teléfono** y escanea el
código QR: la página te lleva a sacar la clave y la envía a la consola. El teléfono y la consola deben estar en la misma
red Wi-Fi. El tutorial también te muestra ese código.

**¿No ves los fondos?** En Ajustes > Apariencia > Fondo de pantalla, elige **Imagen de cada juego**.

**¿Quieres otra imagen?** Ponte sobre el juego, presiona + y entra a **Cambiar imágenes**. También puedes usar las tuyas:
cópialas a `noua_nx/imagenes` en la tarjeta SD y aparecerán ahí.

## Volver al menú de Nintendo

Probarlo no te compromete: ve a Ajustes > Acerca de > **Desactivar nouaNX** y la consola se reinicia con el menú de
siempre. Si la pantalla queda negra, borra `atmosphere/contents/0100000000001000` de la tarjeta SD.

Más detalles en [LEEME.txt](LEEME.txt).

## Ayúdame a mejorarlo

¿Encontraste un error o se te ocurrió algo? Cuéntamelo en [Issues](https://github.com/nouamx/nouaNX/issues). Varias
funciones de nouaNX empezaron como una sugerencia. Y si te gusta, deja una ⭐: ayuda a que más gente lo encuentre.

## Licencia

GPL-3.0 ([LICENSE](LICENSE)). nouaNX deriva de [CardsNX](https://github.com/ad3333m/CardsNX), HomeNX y
[SwitchU](https://github.com/PoloNX/SwitchU). Los créditos de cada parte están en
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

nouaNX no tiene relación con Nintendo. Nintendo Switch es una marca de Nintendo.
