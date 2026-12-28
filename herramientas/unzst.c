// Descomprime zstd de la entrada a la salida: lo usa tar --zstd en una Mac sin zstd. (entorno.sh la compila como "zstd")
#include <stdio.h>
#include "zstd.h"
int main(void) {
    ZSTD_DStream* d = ZSTD_createDStream();
    static char ib[1 << 17], ob[1 << 18];
    size_t n;
    ZSTD_initDStream(d);
    while ((n = fread(ib, 1, sizeof ib, stdin)) > 0) {
        ZSTD_inBuffer in = {ib, n, 0};
        while (in.pos < in.size) {
            ZSTD_outBuffer o = {ob, sizeof ob, 0};
            const size_t r = ZSTD_decompressStream(d, &o, &in);
            if (ZSTD_isError(r)) { fprintf(stderr, "%s\n", ZSTD_getErrorName(r)); return 1; }
            fwrite(ob, 1, o.pos, stdout);
        }
    }
    return 0;
}
