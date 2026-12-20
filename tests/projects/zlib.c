#include "zlib.h"
#include <string.h>
int main(void) {
    unsigned char input[4096], compressed[8192], output[4096];
    for (int i = 0; i < 4096; ++i) input[i] = (i*i+23)%253;
    unsigned long len = sizeof compressed, outlen = sizeof output;
    if (compress(compressed, &len, input, sizeof input)) return 1;
    if (uncompress(output, &outlen, compressed, len)) return 2;
    if (outlen != sizeof input || memcmp(input, output, outlen)) return 3;
    return 0;
}
