#!/bin/bash
# vista/probar.sh <carpeta de salida> "<guion>"      (con VIVA=1: rápido, para usarlo en su ventana)
D="$(cd "$(dirname "$0")/.." && pwd)"; mkdir -p "$1"
source "$D/herramientas/entorno.sh" >/dev/null 2>&1
NL="$(ls -d "$XMAKE_GLOBALDIR"/.xmake/packages/n/nlohmann_json/*/*/include 2>/dev/null | head -1)" # (lo baja xmake al compilar para la consola)
if [ -n "$VIVA" ]; then OP="-O2"; else OP="-O1 -g -fsanitize=address,undefined"; fi
O="$1/obj"; mkdir -p "$O"; F="-std=c++20 $OP -w"
clang++ $F -I"$D" -I"$NL" -c "$D/vista/main.cpp" -o "$O/main.o" & a=$!
clang++ $F -I"$D" -I"$NL" -c "$D/noua-nx/menu/src/Ui.cpp" -o "$O/ui.o" & b=$!
clang++ $F -fobjc-arc -c "$D/vista/ventana.mm" -o "$O/ventana.o" & c=$!
wait $a && wait $b && wait $c && clang++ $F "$O"/*.o -framework Cocoa -framework QuartzCore -framework OpenGL -framework CoreText -framework CoreGraphics -framework ImageIO -framework CoreFoundation -o "$1/vista" && "$1/vista" "$D/noua-nx" "$1" "$2"
