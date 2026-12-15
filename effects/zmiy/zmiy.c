/*
 * ZMIY: 8 stereo samples per block at 44.1 kHz, normalized UI params.
 * Wet path: Bass exciter -> Comp pre-gain -> LR4 crossover -> band shapers
 * -> High exciter -> Comp limiter -> Mix crossfade dry/wet -> Master Volume.
 * Juice: 0 both off, 33 high max, 66 both max, 100 bass only.
 * Each exciter uses the native Zoom DSP with its zero-setting residual
 * removed so the inactive block is exactly neutral.
 */
#include <stdint.h>
#include "zmiy_params.h"
#include "zoom_exciter.h"
#ifndef ZMIY_AUDIO_FUNC
#define ZMIY_AUDIO_FUNC Fx_DRV_ZMIY
#endif
#define ZM_DO_PRAGMA(x) _Pragma(#x)
#define ZM_EXPAND_PRAGMA(x) ZM_DO_PRAGMA(x)
#define ZM_CODE_SECTION(f) ZM_EXPAND_PRAGMA(CODE_SECTION(f, ".audio"))
ZM_CODE_SECTION(ZMIY_AUDIO_FUNC)
#define ZDL_PTR(type, word) ((type)(uintptr_t)(word))
#define ZM_MAGIC   0x5A4D5931u   /* 'ZMY1' */
#define ZM_VERSION 2u
#define ZM_SQ2        1.41421356f    /* 1/Q of a 2nd-order Butterworth */
#define ZM_LOG2_20    4.3219281f
#define ZM_S1         0.0532193f     /* log2(40) / 100: Freq1 per UI step */
#define ZM_LOG2_800   9.6438562f
#define ZM_S2         0.03321928f    /* log2(8000/800) / 100: Freq2 per UI step */
#define ZM_LOG2_PI_FS (-13.7769949f) /* log2(pi / 44100) */
#define ZM_ATK        0.319f         /* limiter attack per sample (~1 ms) */
#define ZM_REL        0.008f         /* limiter release per sample (~40 ms) */
/* Drive gain is 1..20x, derived from the rounded UI position below. */
#define ZM_THIRD      0.33333333f

typedef struct ZmSec { float s1, s2; } ZmSec;

typedef struct ZmState {
    uint32_t magic;
    uint32_t version;
    uint32_t initialized;
    float gr;            /* limiter gain, smoothed across blocks */
    ZmeState bassL, bassR, highL, highR;
    ZmSec secL[8], secR[8];
    float co[8][5];      /* per-section b0 b1 b2 a1 a2 */
    float wL[8], wR[8];  /* wet scratch */
} ZmState;

typedef union { float f; uint32_t u; } ZmBits;

ZM_DO_PRAGMA(FUNC_ALWAYS_INLINE(zmi_ui))
static inline float zmi_ui(float raw, float def_ui)
{
    if (!(raw >= 0.0f && raw <= 100.0f)) return def_ui;
    if (raw <= 1.0f) return raw * 100.0f;
    return raw;
}
ZM_DO_PRAGMA(FUNC_ALWAYS_INLINE(zm_abs))
static inline float zm_abs(float x)
{
    ZmBits b;
    b.f = x;
    b.u &= 0x7FFFFFFFu;
    return b.f;
}
/* 2^x for -60 <= x <= 16. */
ZM_DO_PRAGMA(FUNC_ALWAYS_INLINE(zm_exp2))
static inline float zm_exp2(float x)
{
    if (x < -60.0f) x = -60.0f;
    if (x > 16.0f) x = 16.0f;
    int32_t i = (int32_t)x;
    if ((float)i > x) i -= 1;
    float f = x - (float)i;
    float p = 1.0f + f * (0.69606564f + f * (0.22449433f + f * 0.07944023f));
    ZmBits v;
    v.u = ((uint32_t)(i + 127)) << 23;
    return v.f * p;
}
/* 1/x for x > 0: bit-trick guess + 3 Newton steps (~1e-7). */
ZM_DO_PRAGMA(FUNC_ALWAYS_INLINE(zm_recip))
static inline float zm_recip(float x)
{
    ZmBits v;
    v.f = x;
    v.u = 0x7EF311C7u - v.u;
    float r = v.f;
    r = r * (2.0f - x * r);
    r = r * (2.0f - x * r);
    r = r * (2.0f - x * r);
    return r;
}
/* tan for 0 <= x <= 0.57 (crossover: pi * 8000 / 44100): 7th-order Taylor,
 * error < 2e-4 at the top end. */
ZM_DO_PRAGMA(FUNC_ALWAYS_INLINE(zm_tan))
static inline float zm_tan(float x)
{
    float x2 = x * x;
    return x * (1.0f + x2 * (ZM_THIRD + x2 * (0.13333333f + x2 * 0.05396825f)));
}
/* One biquad (transposed direct form 2), co = b0 b1 b2 a1 a2. */
ZM_DO_PRAGMA(FUNC_ALWAYS_INLINE(zm_biq))
static inline float zm_biq(float x, ZmSec *sec, const float *co)
{
    float y = co[0] * x + sec->s1;
    sec->s1 = co[1] * x - co[3] * y + sec->s2;
    sec->s2 = co[2] * x - co[4] * y;
    return y;
}

/* Five-mode shaper with smooth knee and wavefolding:
 * Soft:  cubic soft-clip (unity slope at 0, +-2/3 at knee)
 * Hard:  hard clipper at +-1
 * Poly7: 7th-order smooth saturator
 * Fract: smooth wavefolder (folds back above +-1 toward -+1)
 * Tfold: smooth tri-fold (two folds above +-1) */
ZM_DO_PRAGMA(FUNC_ALWAYS_INLINE(zm_shape))
static inline float zm_shape(float x, float soft, float hard, float poly, float fract, float tfold)
{
    float t = (x > 1.0f) ? 1.0f : ((x < -1.0f) ? -1.0f : x);
    float t2 = t * t;
    float s = t * (1.0f - ZM_THIRD * t2);
    float h = t;
    float p = t * (1.0f - t2 * (1.0f - t2 * (0.6f - t2 * 0.14285714f)));

    float x_fr = (x > 3.0f) ? 3.0f : ((x < -3.0f) ? -3.0f : x);
    float fr = (x_fr > 1.0f) ? (2.0f - x_fr) : ((x_fr < -1.0f) ? (-2.0f - x_fr) : x_fr);
    float f = fr * (1.0f - ZM_THIRD * fr * fr);

    float x_tf = (x > 5.0f) ? 5.0f : ((x < -5.0f) ? -5.0f : x);
    float tf;
    if (x_tf > 3.0f) tf = x_tf - 4.0f;
    else if (x_tf > 1.0f) tf = 2.0f - x_tf;
    else if (x_tf < -3.0f) tf = x_tf + 4.0f;
    else if (x_tf < -1.0f) tf = -2.0f - x_tf;
    else tf = x_tf;
    float tf_s = tf * (1.0f - ZM_THIRD * tf * tf);

    return soft * s + hard * h + poly * p + fract * f + tfold * tf_s;
}

/* LR4 edge coefficients from k = tan(pi*f/fs): two cascaded 2nd-order
 * Butterworth sections (Q = 1/sqrt2) share a1/a2; hp selects HP over LP. */
ZM_DO_PRAGMA(FUNC_ALWAYS_INLINE(zm_co))
static inline void zm_co(float *co, float k, float hp)
{
    float kk = k * k;
    float norm = zm_recip(1.0f + ZM_SQ2 * k + kk);
    float b0, b1, b2;
    if (hp > 0.5f) { b0 = norm; b1 = -2.0f * norm; b2 = norm; }
    else { b0 = kk * norm; b1 = 2.0f * b0; b2 = b0; }
    co[0] = b0; co[1] = b1; co[2] = b2;
    co[3] = 2.0f * (kk - 1.0f) * norm;
    co[4] = (1.0f - ZM_SQ2 * k + kk) * norm;
}
void ZMIY_AUDIO_FUNC(unsigned int *ctx)
{
    float *params = ZDL_PTR(float *, ctx[1]);
    float *fxBuf  = ZDL_PTR(float *, ctx[5]);
    unsigned int *magicSrc = ZDL_PTR(unsigned int *, ctx[12]);
    unsigned int *magicDst = ZDL_PTR(unsigned int *, *(unsigned int *)ZDL_PTR(unsigned int *, ctx[11]));
    *magicDst = *magicSrc;
    volatile unsigned int *desc = ZDL_PTR(volatile unsigned int *, ctx[3]);
    if (!desc) return;
    uintptr_t base = (uintptr_t)desc[0];
    uintptr_t end  = (uintptr_t)desc[1];
    if (base == 0u || end <= base) return;
    if ((base & 3u) != 0u) return;
    if (end - base < (uintptr_t)sizeof(ZmState)) return;
    ZmState *st = (ZmState *)base;
    int i;
    if (st->magic != ZM_MAGIC || st->version != ZM_VERSION || !st->initialized) {
        st->magic = ZM_MAGIC;
        st->version = ZM_VERSION;
        st->gr = 1.0f;
        zme_reset(&st->bassL); zme_reset(&st->bassR);
        zme_reset(&st->highL); zme_reset(&st->highR);
        for (i = 0; i < 8; i++) {
            st->secL[i].s1 = 0.0f; st->secL[i].s2 = 0.0f;
            st->secR[i].s1 = 0.0f; st->secR[i].s2 = 0.0f;
            st->wL[i] = 0.0f; st->wR[i] = 0.0f;
        }
        st->initialized = 1u;
    }
    if (params[0] < 0.5f) return;
    float u1  = zmi_ui(params[ZMIY_FREQ1_SLOT],  (float)ZMIY_FREQ1_UI_DEFAULT);
    float u2  = zmi_ui(params[ZMIY_FREQ2_SLOT],  (float)ZMIY_FREQ2_UI_DEFAULT);
    float wet = zmi_ui(params[ZMIY_MIX_SLOT],    (float)ZMIY_MIX_UI_DEFAULT) * 0.01f;
    float uLo = zmi_ui(params[ZMIY_DRVLOW_SLOT], (float)ZMIY_DRVLOW_UI_DEFAULT);
    float uMd = zmi_ui(params[ZMIY_DRVMID_SLOT], (float)ZMIY_DRVMID_UI_DEFAULT);
    float uHi = zmi_ui(params[ZMIY_DRVHI_SLOT],  (float)ZMIY_DRVHI_UI_DEFAULT);
    /* Volume: the whole visible range 0..100 maps linearly to 0..0.4 gain.
     * 0.4 is exactly the level the old knob gave at UI 20 - its loudest usable
     * point. No clamp: every knob position changes the output level. */
    float vol = zmi_ui(params[ZMIY_VOLUME_SLOT], (float)ZMIY_VOLUME_UI_DEFAULT) * 0.004f;
    float uCp = zmi_ui(params[ZMIY_COMP_SLOT],   (float)ZMIY_COMP_UI_DEFAULT);
    float juice = zmi_ui(params[ZMIY_JUICE_SLOT], (float)ZMIY_JUICE_UI_DEFAULT);
    float bass, high;
    if (juice <= 33.0f) {
        bass = 0.0f;
        high = juice * 0.0303030303f;
    } else if (juice <= 66.0f) {
        bass = (juice - 33.0f) * 0.0303030303f;
        high = 1.0f;
    } else {
        bass = 1.0f;
        high = (100.0f - juice) * 0.0294117647f;
    }
    if (wet > 1.0f) wet = 1.0f;
    /* drive knobs: 5 segments of 20 UI, gain rises 1..20x, no skipped steps */
    /* Round the knob first: raw 0.6f * 100 can land just below 60 and made
     * the old segment/gain math switch one UI step too late. */
    uint32_t uiLo = (uint32_t)(int32_t)(uLo + 0.5f);
    uint32_t uiMd = (uint32_t)(int32_t)(uMd + 0.5f);
    uint32_t uiHi = (uint32_t)(int32_t)(uHi + 0.5f);
    if (uiLo > 100u) uiLo = 100u;
    if (uiMd > 100u) uiMd = 100u;
    if (uiHi > 100u) uiHi = 100u;
    uint32_t sLo = (uiLo <= 19u) ? 0u : ((uiLo <= 39u) ? 1u :
                   ((uiLo <= 59u) ? 2u : ((uiLo <= 79u) ? 3u : 4u)));
    uint32_t sMd = (uiMd <= 19u) ? 0u : ((uiMd <= 39u) ? 1u :
                   ((uiMd <= 59u) ? 2u : ((uiMd <= 79u) ? 3u : 4u)));
    uint32_t sHi = (uiHi <= 19u) ? 0u : ((uiHi <= 39u) ? 1u :
                   ((uiHi <= 59u) ? 2u : ((uiHi <= 79u) ? 3u : 4u)));
    uint32_t posLo = uiLo - sLo * 20u;
    uint32_t posMd = uiMd - sMd * 20u;
    uint32_t posHi = uiHi - sHi * 20u;
    if (posLo > 19u) posLo = 19u;
    if (posMd > 19u) posMd = 19u;
    if (posHi > 19u) posHi = 19u;
    float gLo = 1.0f + (float)posLo;
    float gMd = 1.0f + (float)posMd;
    float gHi = 1.0f + (float)posHi;
    float s_Lo = (sLo == 0u) ? 1.0f : 0.0f;
    float s_Md = (sMd == 0u) ? 1.0f : 0.0f;
    float s_Hi = (sHi == 0u) ? 1.0f : 0.0f;
    float hLo  = (sLo == 1u) ? 1.0f : 0.0f;
    float hMd  = (sMd == 1u) ? 1.0f : 0.0f;
    float hHi  = (sHi == 1u) ? 1.0f : 0.0f;
    float pLo  = (sLo == 2u) ? 1.0f : 0.0f;
    float pMd  = (sMd == 2u) ? 1.0f : 0.0f;
    float pHi  = (sHi == 2u) ? 1.0f : 0.0f;
    float f_Lo = (sLo == 3u) ? 1.0f : 0.0f;
    float f_Md = (sMd == 3u) ? 1.0f : 0.0f;
    float f_Hi = (sHi == 3u) ? 1.0f : 0.0f;
    float tfLo = (sLo >= 4u) ? 1.0f : 0.0f;
    float tfMd = (sMd >= 4u) ? 1.0f : 0.0f;
    float tfHi = (sHi >= 4u) ? 1.0f : 0.0f;
    /* Comp knob, middle = Off: counter-clockwise boosts the input before the
     * crossover (0..+12 dB), clockwise is a soft limiter on the band sum
     * (ceiling 1.0..0.25, fast attack, short release, no makeup) */
    float pre = 1.0f, lim = 0.0f, ceilv = 1.0f;
    if (uCp < 49.5f) {
        if (uCp < 0.0f) uCp = 0.0f;
        pre = zm_exp2((49.0f - uCp) * 0.0406767f);   /* ~ +12 dB (x3.98) at UI 0 */
    } else if (uCp > 50.5f) {
        if (uCp > 100.0f) uCp = 100.0f;
        lim = (uCp - 50.0f) * 0.02f;           /* 0..1 */
        ceilv = 1.0f - 0.75f * lim;            /* ceiling 1.0 .. 0.25 */
    }
    /* LR4 crossover coefficients: k = tan(pi*f/fs) via exp2 + Taylor tan */
    float x1 = zm_exp2(ZM_LOG2_20 + u1 * ZM_S1 + ZM_LOG2_PI_FS);
    float x2 = zm_exp2(ZM_LOG2_800 + u2 * ZM_S2 + ZM_LOG2_PI_FS);
    float k1 = zm_tan(x1), k2 = zm_tan(x2);
    zm_co(st->co[0], k1, 0.0f); zm_co(st->co[1], k1, 0.0f);   /* LP @ f1 x2 */
    zm_co(st->co[2], k1, 1.0f); zm_co(st->co[3], k1, 1.0f);   /* HP @ f1 x2 */
    zm_co(st->co[4], k2, 0.0f); zm_co(st->co[5], k2, 0.0f);   /* LP @ f2 x2 */
    zm_co(st->co[6], k2, 1.0f); zm_co(st->co[7], k2, 1.0f);   /* HP @ f2 x2 */
    /* ---- split + per-band drive, both channels */
    for (i = 0; i < 8; i++) {
        float inL = fxBuf[i], inR = fxBuf[i + 8];
        float xL = zme_bass(inL, bass, &st->bassL) * pre;
        float xR = zme_bass(inR, bass, &st->bassR) * pre;
        float aL = zm_biq(xL, &st->secL[0], st->co[0]);
        float lowL = zm_biq(aL, &st->secL[1], st->co[1]);
        float bL = zm_biq(xL, &st->secL[2], st->co[2]);
        float hp1L = zm_biq(bL, &st->secL[3], st->co[3]);
        float cL = zm_biq(hp1L, &st->secL[4], st->co[4]);
        float midL = zm_biq(cL, &st->secL[5], st->co[5]);
        float dL = zm_biq(hp1L, &st->secL[6], st->co[6]);
        float highL = zm_biq(dL, &st->secL[7], st->co[7]);
        float aR = zm_biq(xR, &st->secR[0], st->co[0]);
        float lowR = zm_biq(aR, &st->secR[1], st->co[1]);
        float bR = zm_biq(xR, &st->secR[2], st->co[2]);
        float hp1R = zm_biq(bR, &st->secR[3], st->co[3]);
        float cR = zm_biq(hp1R, &st->secR[4], st->co[4]);
        float midR = zm_biq(cR, &st->secR[5], st->co[5]);
        float dR = zm_biq(hp1R, &st->secR[6], st->co[6]);
        float highR = zm_biq(dR, &st->secR[7], st->co[7]);

        float yL = zm_shape(lowL * gLo, s_Lo, hLo, pLo, f_Lo, tfLo)
                 + zm_shape(midL * gMd, s_Md, hMd, pMd, f_Md, tfMd)
                 + zm_shape(highL * gHi, s_Hi, hHi, pHi, f_Hi, tfHi);
        float yR = zm_shape(lowR * gLo, s_Lo, hLo, pLo, f_Lo, tfLo)
                 + zm_shape(midR * gMd, s_Md, hMd, pMd, f_Md, tfMd)
                 + zm_shape(highR * gHi, s_Hi, hHi, pHi, f_Hi, tfHi);
        st->wL[i] = yL; st->wR[i] = yR;
    }
    /* High Exciter -> Limiter -> Mix crossfade -> Volume (master, last) */
    float gr = st->gr;
    float invc = zm_recip(ceilv);
    for (i = 0; i < 8; i++) {
        float inL = fxBuf[i], inR = fxBuf[i + 8];
        float yL = st->wL[i];
        float yR = st->wR[i];

        /* High Exciter stands before the limiter and Mix */
        yL = zme_high(yL, high, &st->highL);
        yR = zme_high(yR, high, &st->highR);

        /* Soft limiter stands between High Exciter and Mix */
        float ayL = zm_abs(yL), ayR = zm_abs(yR);
        float am = (ayL > ayR) ? ayL : ayR;
        float target = am * invc;
        if (target < 1.0f) target = 1.0f;
        if (target > gr) gr += ZM_ATK * (target - gr);
        else gr += ZM_REL * (target - gr);
        if (!(gr >= 1.0f)) gr = 1.0f;
        if (gr > 32.0f) gr = 32.0f;
        float g = 1.0f + lim * (zm_recip(gr) - 1.0f);
        if (!(g >= 0.0f && g <= 1.0f)) g = 1.0f;
        yL *= g; yR *= g;

        /* Mix crossfade dry <-> wet */
        yL = inL + (yL - inL) * wet;
        yR = inR + (yR - inR) * wet;

        /* Volume: master output, the very last stage */
        fxBuf[i]     = yL * vol;
        fxBuf[i + 8] = yR * vol;
    }
    st->gr = gr;
}
/* Value labels for the three drive knobs. Five chars: 3-letter mode code +
 * two-digit gain 01..20, one step per UI position, no skipped values.
 * Soft=sft, Hard=hrd, Poly7=ply, Fract=fra, Tfold=tfd.
 * Stock GetString ABI: A4 = UI value, B4 = destination, return length. */
#define ZM_DRIVE_LABEL(fn) \
int fn(unsigned int value, char *out) \
{ \
    unsigned int base, frac, gain, tens, ones; \
    const char *s; \
    if (value <= 19u)       { base = 0u;  s = "sft"; } \
    else if (value <= 39u)  { base = 20u; s = "hrd"; } \
    else if (value <= 59u)  { base = 40u; s = "ply"; } \
    else if (value <= 79u)  { base = 60u; s = "fra"; } \
    else                    { base = 80u; s = "tfd"; } \
    frac = value - base; \
    if (frac > 19u) frac = 19u; \
    gain = 1u + frac; \
    tens = 0u; \
    if (gain >= 10u) tens = 1u; \
    if (gain >= 20u) tens = 2u; \
    ones = gain - tens * 10u; \
    out[0] = s[0]; \
    out[1] = s[1]; \
    out[2] = s[2]; \
    out[3] = (char)('0' + (char)tens); \
    out[4] = (char)('0' + (char)ones); \
    out[5] = 0; \
    return 5; \
}
ZM_DRIVE_LABEL(ZDL_GetLabel_3)
ZM_DRIVE_LABEL(ZDL_GetLabel_4)
ZM_DRIVE_LABEL(ZDL_GetLabel_5)

/* Comp knob label: counter-clockwise Boost, middle Off, clockwise Limit. */
int ZDL_GetLabel_7(unsigned int value, char *out)
{
    const char *s; int i;
    if (value <= 49u) s = "Boost";
    else if (value <= 51u) s = "Off";
    else s = "Limit";
    for (i = 0; i < 7; ++i) { out[i] = s[i]; if (!s[i]) return i; }
    out[7] = 0; return 7;
}
