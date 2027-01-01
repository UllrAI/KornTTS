// Compile on the host. Store the exact float values of each projection row
// once, then use a four- or eight-bit index per coefficient in flash.
#include <stdio.h>
#include "weights.h"
enum { MAX_EXPANSION = 192 };
#include "layers.h"

static float data[PARAM_COUNT];
static unsigned char codes[PARAM_COUNT];
static int used, bytes, simd;
static float *model;

static void table(const char *name, int start, int end) {
    printf("    %s = %d,\n", name, used);
    memcpy(data + used, model + start, (end - start) * sizeof(float));
    used += end - start;
}

// Recover a common exact unit per row from the model's binary scales.
static float row_unit(const float *row, int n) {
    int unit = 0;
    for (int i = 0; i < n; ++i) {
        int x = abs((int)(row[i] * 262144));
        while (x) {
            int rem = unit % x;
            unit = x;
            x = rem;
        }
    }
    return unit ? unit / 262144.f : 1;
}

static void vector_rows(const float *w, int in, int out, int transpose) {
    int stride = (in + 15) & ~15;
    int rows = transpose ? in : out, cols = transpose ? out : in;
    data[used++] = (float)bytes;
    for (int i = 0; i < rows; ++i) {
        float unit = row_unit(w + i * cols, cols);
        data[used++] = unit;
        for (int j = 0; j < cols; ++j) {
            float v = w[i * cols + j];
            int q = (int)(v / unit);
            if (q < -127 || q > 127 || q * unit != v) exit(1);
            codes[bytes + (transpose ? j * stride + i : i * stride + j)] = (unsigned char)q;
        }
    }
    bytes += out * stride;
    memcpy(data + used, w + in * out, out * sizeof(float));
    used += out;
}

static void projection(int start, int in, int out, int stride) {
    const float *w = model + start;
    if (simd) {
        vector_rows(w, in, out, 0);
        return;
    }
    data[used++] = (float)bytes;
    for (int i = 0; i < out; ++i) {
        float *row = data + used;
        int size = 0;
        for (int j = 0; j < in; ++j) {
            float value = w[i * in + j];
            int k = 0;
            while (k < size && row[k] != value) ++k;
            if (k == stride - 1) {
                fputs("Too many distinct values in a projection row\n", stderr);
                exit(1);
            }
            if (k == size) row[size++] = value;
            if (stride == 32) codes[bytes++] = k;
            else if (j % 2) codes[bytes - 1] |= k << 4;
            else codes[bytes++] = k;
        }
        row[stride - 1] = w[in * out + i];
        used += stride;
    }
}

static void blocks(const char *name, int start, int end, int width, int groups) {
    printf("    %s = %d,\n", name, used);
    for (int i = 0; i < groups; ++i) {
        projection(start, width, 192, 16);
        start += 192 * (width + 1);
        projection(start, 192, width, 16);
        start += width * 193;
    }
    if (start != end) exit(1);
}

static void array(const char *name, const unsigned char *p, int n) {
    printf("static const unsigned char %s[] = {", name);
    for (int i = 0; i < n; i++) printf("%s%u,", i % 32 ? "" : "\n", p[i]);
    puts("\n};");
}

int main(int argc, char **argv) {
    simd = argc == 2 && !strcmp(argv[1], "fast");
    model = unpack(packed, PARAM_COUNT);
    if (!model) return 1;
    puts("// Generated from model/weights.h. See MODEL-LICENSE.\nenum {");
    table("W_PHONE", W_PHONE, W_TONE);
    table("W_TONE", W_TONE, W_ATTR);
    table("W_ATTR", W_ATTR, W_DURATION);
    table("W_DURATION", W_DURATION, W_EXPAND);
    printf("    W_EXPAND = %d,\n", used);
    projection(W_EXPAND, 104, 96, 16);
    table("W_PROSODY", W_PROSODY, W_INPUT);
    printf("    W_INPUT = %d,\n", used);
    projection(W_INPUT, 108, 112, 16);
    printf("    W_SOURCE = %d,\n", used);
    projection(W_SOURCE, 112, 112, 32);
    table("W_E_LAYERS", W_E_LAYERS, W_E_MATRICES);
    blocks("W_E_MATRICES", W_E_MATRICES, W_P_LAYERS, 96, 2);
    table("W_P_LAYERS", W_P_LAYERS, W_P_MATRICES);
    blocks("W_P_MATRICES", W_P_MATRICES, W_D_LAYERS, 96, 1);
    table("W_D_LAYERS", W_D_LAYERS, W_D_MATRICES);
    blocks("W_D_MATRICES", W_D_MATRICES, W_BAND0, 112, 2);
    if (simd) {
        printf("    W_BAND0 = %d,\n", used);
        vector_rows(model + W_BAND0, 56, 256, 1);
        printf("    W_BAND1 = %d,\n", used);
        vector_rows(model + W_BAND1, 32, 128, 1);
        printf("    W_BAND2 = %d,\n", used);
        vector_rows(model + W_BAND2, 24, 64, 1);
    } else {
        table("W_BAND0", W_BAND0, W_BAND1);
        table("W_BAND1", W_BAND1, W_BAND2);
        table("W_BAND2", W_BAND2, PARAM_COUNT);
    }
    puts("};");
    array("sounds", sounds, sizeof sounds);
    if (simd) {
        puts("static const float swish_table[] = {");
        for (int i = 0; i <= 386; ++i) {
            double x = (i - 1) / 32.;
            printf("%af,%s", (float)(x / (1 + exp(1.6 * x))), i % 8 ? "" : "\n");
        }
        puts("\n};\nKORN_FAST_DATA");
    }
    array("codes", codes, bytes);
    puts("static const float flash_model[] = {");
    for (int i = 0; i < used; ++i) printf("%af,%s", data[i], (i+1) % 8 ? "" : "\n");
    puts("\n};");
    free(model);
    return ferror(stdout) != 0;
}
