// pngdiff a.png b.png: are two screenshots the same picture? GPUs round a shade differently from run to
// run, so a channel may differ by a few levels; more than that on more than a handful of pixels fails.
#include "raylib.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    SetTraceLogLevel(LOG_NONE);
    Image a = LoadImage(argv[1]), b = LoadImage(argv[2]);
    if (!a.data || !b.data || a.width != b.width || a.height != b.height) { printf("size or load mismatch\n"); return 1; }
    Color *p = LoadImageColors(a), *q = LoadImageColors(b);
    long n = (long)a.width * a.height, off = 0; int worst = 0;
    for (long i = 0; i < n; i++) {
        int d = abs(p[i].r - q[i].r), g = abs(p[i].g - q[i].g), bl = abs(p[i].b - q[i].b);
        if (g > d) d = g;
        if (bl > d) d = bl;
        if (d > worst) worst = d;
        off += d > 6;
    }
    if (off <= n / 100000) return 0;
    printf("%ld of %ld pixels differ visibly (worst %d)\n", off, n, worst);
    return 1;
}
