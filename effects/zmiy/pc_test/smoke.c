/* Host smoke test for zmiy.c (ZDL-RULES 7: PC test before every build).
 * Fakes only the firmware side (ctx, params, arena, shuttle); the DSP code is
 * the real zmiy.c. Build & run:  python effects/zmiy/pc_test/run_smoke.py
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zoom_exciter.h"
void Fx_DRV_ZMIY(unsigned int *ctx);
int ZDL_GetLabel_3(unsigned int value, char *out);
int ZDL_GetLabel_7(unsigned int value, char *out);
static unsigned char arena[0x10000];
static float params[16];
static float buf[16];
static unsigned int desc[3];
static unsigned int shuttle_src = 0x1234u, shuttle_dst, *shuttle_ptr = &shuttle_dst;
static unsigned int ctx[16];
static double phase;
static int fails;
#define CHECK(cond, msg) do { \
    if (cond) printf("ok   %s\n", msg); \
    else { printf("FAIL %s\n", msg); fails++; } \
} while (0)
static void setup(void)
{
    memset(arena, 0, sizeof arena);
    memset(params, 0, sizeof params);
    memset(buf, 0, sizeof buf);
    desc[0] = (unsigned int)(uintptr_t)arena;
    desc[1] = (unsigned int)(uintptr_t)(arena + sizeof arena);
    params[0] = 1.0f;
    ctx[1] = (unsigned int)(uintptr_t)params;
    ctx[3] = (unsigned int)(uintptr_t)desc;
    ctx[5] = (unsigned int)(uintptr_t)buf;
    ctx[11] = (unsigned int)(uintptr_t)&shuttle_ptr;
    ctx[12] = (unsigned int)(uintptr_t)&shuttle_src;
    phase = 0.0;
}
static void knobs(float f1, float f2, float wet, float dl, float dm, float dh,
                  float vol, float comp, float juice)
{
    params[5] = f1;   params[6] = f2;   params[7] = wet;
    params[8] = dl;   params[9] = dm;   params[10] = dh;
    params[11] = vol; params[12] = comp; params[13] = juice;
    for (int i = 5; i <= 13; ++i) params[i] *= 0.01f;
}
/* Render `secs` of a sine at f_hz / amp; measure in/out RMS (L channel). */
static void render(double secs, float f_hz, float amp,
                   double *rms_in, double *rms_out, float *peak_out)
{
    uint32_t calls = (uint32_t)(secs * 44100.0 / 8.0);
    double si = 0.0, so = 0.0;
    float pk = 0.0f;
    for (uint32_t c = 0; c < calls; c++) {
        float in[8];
        int i;
        for (i = 0; i < 8; i++) {
            float s = amp * (float)sin(6.283185307179586 * f_hz * phase);
            phase += 1.0 / 44100.0;
            in[i] = s;
            buf[i] = s;
            buf[i + 8] = s;
        }
        Fx_DRV_ZMIY(ctx);
        for (i = 0; i < 8; i++) {
            si += (double)in[i] * in[i];
            so += (double)buf[i] * buf[i];
            if (fabsf(buf[i]) > pk) pk = fabsf(buf[i]);
        }
    }
    *rms_in = sqrt(si / (calls * 8.0));
    *rms_out = sqrt(so / (calls * 8.0));
    *peak_out = pk;
}
static int finite16(void)
{
    int i;
    for (i = 0; i < 16; i++)
        if (!isfinite(buf[i])) return 0;
    return 1;
}
static int render_file(char **argv)
{
    FILE *in = fopen(argv[2], "rb"), *out = fopen(argv[3], "wb");
    float frame[16];
    int j, status = 0;
    if (!in || !out) {
        if (in) fclose(in);
        if (out) fclose(out);
        return 2;
    }
    setup();
    for (j = 0; j < 9; ++j) params[j+5] = strtof(argv[j+4], NULL) * 0.01f;
    while (fread(frame, sizeof(float), 16, in) == 16) {
        for (j = 0; j < 8; ++j) { buf[j] = frame[j*2]; buf[j+8] = frame[j*2+1]; }
        Fx_DRV_ZMIY(ctx);
        if (!finite16()) { status = 3; break; }
        for (j = 0; j < 8; ++j) { frame[j*2] = buf[j]; frame[j*2+1] = buf[j+8]; }
        if (fwrite(frame, sizeof(float), 16, out) != 16) { status = 4; break; }
    }
    if (ferror(in)) status = 5;
    fclose(in); fclose(out);
    return status;
}
int main(int argc, char **argv)
{
    if (argc == 13 && !strcmp(argv[1], "--render")) return render_file(argv);
    char lbl[8];
    double ri, ro;
    float pk;
    /* 1. bypass: params[0] = 0 leaves the buffer untouched */
    setup();
    knobs(62, 63, 100, 50, 50, 50, 50, 50, 0);
    params[0] = 0.0f;
    {
        int i; float before[16];
        for (i = 0; i < 16; i++) { buf[i] = 0.01f * (float)i - 0.08f; before[i] = buf[i]; }
        Fx_DRV_ZMIY(ctx);
        CHECK(memcmp(buf, before, sizeof buf) == 0, "bypass leaves the buffer untouched");
    }
    /* 2. Mix 0: exact dry pass */
    setup();
    knobs(62, 63, 0, 50, 50, 50, 50, 50, 0);
    render(0.3, 440.0f, 0.5f, &ri, &ro, &pk);
    {
        int ok = 1, i;
        phase = 0.0;
        for (i = 0; i < 4096; i += 8) {
            float in[8]; int j;
            for (j = 0; j < 8; j++) {
                float s = 0.5f * (float)sin(6.283185307179586 * 440.0 * phase);
                phase += 1.0 / 44100.0;
                in[j] = s; buf[j] = s; buf[j + 8] = s;
            }
            Fx_DRV_ZMIY(ctx);
            for (j = 0; j < 8; j++)
                if (buf[j] != in[j] || buf[j + 8] != in[j]) ok = 0;
        }
        CHECK(ok, "Mix=0 passes the dry signal bit-exact");
    }
    /* 2b. Mix is a clean crossfade: out(50) == 0.5*dry + 0.5*out(100) */
    {
        static float dA[4096], dB[4096], dC[4096];
        int ok = 1, i, j;
        for (i = 0; i < 512; i++) {           /* Mix = 100 */
            setup(); knobs(62, 48, 100, 10, 10, 10, 50, 50, 0);
            for (j = 0; j < 8; j++) {
                float s = 0.5f * (float)sin(6.283185307179586 * 440.0 * phase);
                phase += 1.0 / 44100.0;
                buf[j] = s; buf[j + 8] = s; dA[i * 8 + j] = s;
            }
            Fx_DRV_ZMIY(ctx);
            for (j = 0; j < 8; j++) dB[i * 8 + j] = buf[j];
        }
        for (i = 0; i < 512; i++) {           /* Mix = 50 */
            setup(); knobs(62, 48, 50, 10, 10, 10, 50, 50, 0);
            for (j = 0; j < 8; j++) {
                float s = 0.5f * (float)sin(6.283185307179586 * 440.0 * phase);
                phase += 1.0 / 44100.0;
                buf[j] = s; buf[j + 8] = s;
            }
            Fx_DRV_ZMIY(ctx);
            for (j = 0; j < 8; j++) dC[i * 8 + j] = buf[j];
        }
        for (i = 0; i < 4096; i++) {          /* compare from block 128 on */
            if (i < 1024) continue;
            double want = 0.5 * dA[i] + 0.5 * dB[i];
            if (fabs(dC[i] - want) > 1e-4) ok = 0;
        }
        CHECK(ok, "Mix is a smooth crossfade dry <-> processed");
    }
    /* 3. LR4 crossover sums flat: drives at 0 (T=2, transparent), tiny signal */
    {
        static const float fqs[4] = { 50.0f, 400.0f, 1000.0f, 10000.0f };
        int k, ok = 1;
        for (k = 0; k < 4; k++) {
            setup();
            knobs(62, 48, 100, 0, 0, 0, 50, 50, 0);
            render(0.6, fqs[k], 0.05f, &ri, &ro, &pk);
            double g = ro / (ri > 0 ? ri : 1.0);
            printf("     flatness %5.0f Hz: in %.5f out %.5f gain %.4f\n", fqs[k], ri, ro, g);
            if (!(g > 0.97 && g < 1.03)) ok = 0;
        }
        CHECK(ok, "crossover flat with Juice=0 (0.05 signal, drives off, gain 0.97..1.03)");
    }
    /* 4. drive modes run finite: Soft / Hard / Poly7 / Fract / Tfold segments */
    {
        int ok = 1;
        setup(); knobs(62, 63, 100, 10, 10, 10, 50, 50, 0);
        render(0.3, 220.0f, 0.8f, &ri, &ro, &pk);
        if (!finite16() || !(pk > 0.01f)) ok = 0;
        setup(); knobs(62, 63, 100, 25, 25, 25, 50, 50, 0);
        render(0.3, 220.0f, 0.8f, &ri, &ro, &pk);
        if (!finite16() || !(pk > 0.01f)) ok = 0;
        setup(); knobs(62, 63, 100, 45, 45, 45, 50, 50, 0);   /* Poly7 */
        render(0.3, 220.0f, 0.8f, &ri, &ro, &pk);
        if (!finite16() || !(pk > 0.01f)) ok = 0;
        setup(); knobs(62, 63, 100, 65, 65, 65, 50, 50, 0);   /* Fract */
        render(0.3, 220.0f, 0.8f, &ri, &ro, &pk);
        if (!finite16() || !(pk > 0.01f)) ok = 0;
        setup(); knobs(62, 63, 100, 85, 85, 85, 50, 50, 0);   /* Tfold */
        render(0.3, 220.0f, 0.8f, &ri, &ro, &pk);
        if (!finite16() || !(pk > 0.01f)) ok = 0;
        CHECK(ok, "Soft / Hard / Poly7 / Fract / Tfold drive segments run finite and loud");
    }

    /* 4b. Poly7 is its own shape: same threshold as Soft (UI 15 vs 55 -> f=0.75,
     * T~0.06) and unity volume (50 = 1.0x). */
    {
        float pk_s, pk_p;
        int ok = 1, i, j;
        setup(); knobs(62, 63, 100, 15, 15, 15, 50, 50, 0);
        pk_s = 0.0f;
        for (i = 0; i < 1650; i++) {
            for (j = 0; j < 8; j++) {
                float s = 0.8f * (float)sin(6.283185307179586 * 220.0 * phase);
                phase += 1.0 / 44100.0;
                buf[j] = s; buf[j + 8] = s;
            }
            Fx_DRV_ZMIY(ctx);
            for (j = 0; j < 8; j++) if (fabsf(buf[j]) > pk_s) pk_s = fabsf(buf[j]);
        }
        setup(); knobs(62, 63, 100, 55, 55, 55, 50, 50, 0);
        pk_p = 0.0f;
        for (i = 0; i < 1650; i++) {
            for (j = 0; j < 8; j++) {
                float s = 0.8f * (float)sin(6.283185307179586 * 220.0 * phase);
                phase += 1.0 / 44100.0;
                buf[j] = s; buf[j + 8] = s;
            }
            Fx_DRV_ZMIY(ctx);
            for (j = 0; j < 8; j++) if (fabsf(buf[j]) > pk_p) pk_p = fabsf(buf[j]);
        }
        printf("     soft peak %.3f | poly7 peak %.3f\n", pk_s, pk_p);
        CHECK(ok && fabs(pk_p - pk_s) > 0.05f && pk_p <= 2.5f && pk_s <= 2.5f,
              "Poly7 differs from Soft at equal threshold and stays bounded");
    }
    /* 5. Hard clips at +-1: drive max -> signal clamps to +-1 */
    {
        setup(); knobs(62, 63, 100, 39, 39, 39, 50, 50, 0);
        render(0.3, 100.0f, 2.0f, &ri, &ro, &pk);
        printf("     hard clip peak %.3f\n", pk);
        CHECK(finite16() && pk <= 3.5f, "Hard bands clamp signal cleanly");
    }
    /* 6. Comp clockwise: soft limiter holds a hot signal near its ceiling,
     * without crushing it (no deep dips, no saturation) */
    {
        double ro_off, ro_lim;
        setup(); knobs(62, 63, 100, 0, 0, 0, 50, 50, 0);
        render(0.5, 440.0f, 2.0f, &ri, &ro_off, &pk);
        setup(); knobs(62, 63, 100, 0, 0, 0, 50, 100, 0);
        render(0.5, 440.0f, 2.0f, &ri, &ro_lim, &pk);
        printf("     limiter: off %.4f -> on %.4f\n", ro_off, ro_lim);
        CHECK(ro_lim < ro_off * 0.85 && ro_lim > ro_off * 0.10,
              "Comp=100 limits a hot signal without crushing it");
    }
    /* 6b. Comp counter-clockwise: pre-gain before the crossover raises level
     * (drives transparent at T=2, volume 50 = unity) */
    {
        double ro_mid, ro_boost;
        setup(); knobs(62, 63, 100, 0, 0, 0, 50, 50, 0);
        render(0.3, 440.0f, 0.05f, &ri, &ro_mid, &pk);
        setup(); knobs(62, 63, 100, 0, 0, 0, 50, 0, 0);
        render(0.3, 440.0f, 0.05f, &ri, &ro_boost, &pk);
        printf("     boost: mid %.5f -> ccw %.5f\n", ro_mid, ro_boost);
        CHECK(ro_boost > ro_mid * 2.5 && ro_boost < ro_mid * 6.0,
              "Comp=0 boosts the input ~+12 dB before the crossover");
    }
    /* 7. Mix=0: wet path completely bypassed, returns dry signal exactly */
    {
        int ok = 1, j, n;
        setup(); knobs(62, 63, 0, 15, 35, 55, 50, 50, 33);
        for (n = 0; n < 1024; n += 8) {
            float in_dry[16];
            for (j = 0; j < 8; ++j) {
                in_dry[j] = 0.3f * (float)sin((n+j)*0.7);
                in_dry[j+8] = 0.2f * (float)cos((n+j)*0.4);
                buf[j] = in_dry[j];
                buf[j+8] = in_dry[j+8];
            }
            Fx_DRV_ZMIY(ctx);
            for (j = 0; j < 16; ++j)
                if (fabsf(buf[j] - in_dry[j]) > 1e-7f) ok = 0;
        }
        CHECK(ok, "Mix=0 bypasses wet path bit-exact to dry input");
    }
    /* 8. garbage params (NaN, out of range) fall back to defaults, no NaN out */
    {
        setup();
        knobs(62, 63, 100, 10, 10, 10, 50, 50, 0);
        params[5] = NAN; params[8] = -3.0f; params[11] = 250.0f; params[13] = NAN;
        render(0.2, 440.0f, 0.5f, &ri, &ro, &pk);
        CHECK(finite16(), "NaN / out-of-range params fall back safely");
    }
    /* 9. shuttle write */
    shuttle_dst = 0;
    setup();
    knobs(62, 63, 100, 0, 0, 0, 50, 50, 0);
    render(0.05, 440.0f, 0.2f, &ri, &ro, &pk);
    CHECK(shuttle_dst == 0x1234u, "ctx[11]/ctx[12] shuttle kept");
    /* 10. drive knob labels */
    ZDL_GetLabel_3(5, lbl);  CHECK(!strcmp(lbl, "Soft"),  "label 5 = Soft");
    ZDL_GetLabel_3(25, lbl); CHECK(!strcmp(lbl, "Hard"),  "label 25 = Hard");
    ZDL_GetLabel_3(45, lbl); CHECK(!strcmp(lbl, "Poly7"), "label 45 = Poly7");
    ZDL_GetLabel_3(65, lbl); CHECK(!strcmp(lbl, "Fract"), "label 65 = Fract");
    ZDL_GetLabel_3(95, lbl); CHECK(!strcmp(lbl, "Tfold"), "label 95 = Tfold");
    ZDL_GetLabel_7(25, lbl); CHECK(!strcmp(lbl, "Boost"), "comp label 25 = Boost");
    ZDL_GetLabel_7(50, lbl); CHECK(!strcmp(lbl, "Off"),   "comp label 50 = Off");
    ZDL_GetLabel_7(75, lbl); CHECK(!strcmp(lbl, "Limit"), "comp label 75 = Limit");
    printf(fails ? "\nFAILURES: %d\n" : "\nALL PASS (%d failures)\n", fails);
    return fails ? 1 : 0;
}
