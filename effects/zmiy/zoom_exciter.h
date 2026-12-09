#ifndef ZMIY_ZOOM_EXCITER_H
#define ZMIY_ZOOM_EXCITER_H

/*
 * Перенос MS-70CDR_EXCITER.ZDL, Fx_FLT_Exciter .text+0x000..0x45f.
 * Частота stock: 44100 Гц. Нет таблиц, глобальной памяти или math runtime.
 * Для совпадения float32: запретить reassociation/fast-math и FMA contraction
 * (TI: --fp_mode=strict; clang/gcc: -fno-fast-math -ffp-contract=off).
 * На ПК при сравнении включить FTZ/DAZ, как в C674x.
 *
 * Coe[5..10] = .72, .04986138269305229, 6, Trebl, 8, Bass.
 * .text+0x8c..0x1d4, C(v)=min(1,max(-1,v)), каждое действие float32:
 *   h = C((.72*x - 6*band_old) - low_old)
 *   b = C(band_old + .04986138269305229*h)
 *   l = C(low_old + 1.600000023841858*(.04986138269305229*b))
 *   v = C((8*b + Trebl*h) + Bass*l)
 * band_old=b; low_old=l. Порядок умножений и отдельные clip существенны.
 * Stock ctx[2][0..2], [5..7] -- scratch h,b,l; память [3,4], [8,9].
 * Coe[11..15]=1,0,0,0,0: следующий линейный каскад (.text+0x220..0x388)
 * тождественный, его восемь delay words не влияют на конечные отсчёты.
 * .text+0x390..0x440: wet*.9*Coe[2]*Coe[0] + dry*(1-Coe[0]),
 * затем Coe[4]. zme_stock фиксирует On=1, Level=100, Coe[4]=1.
 *
 * Точное масштабирование, а НЕ линейная догадка:
 * loContour_edit +0x568: helper(10, bits(0x406943f2), 101, 1, UI), -> Coe[10].
 * process_edit   +0x460: helper( 6, bits(0x3ff1999a), 101, 1, UI), -> Coe[8].
 * Действительный state[21]=firmware 0xc00ca380 (не старый адрес c00c8c80).
 * Нормализация UI/100; таблица 0xc00ef1c4, запись 1 -> 0xc00ca4d4:
 *   span=upper-lower; result=((amount*span)*amount)+lower.
 * Запись/переход Coe через state[8]=c00cc8c8 принадлежит хосту.
 * Здесь воспроизведены установившиеся настройки, НЕ firmware-очередь ramps.
 * Для внешнего ramp коэффициентов есть zme_stock_coefficients; сглаживание
 * amount не эквивалентно сглаживанию Coe из-за квадратичного отображения.
 *
 * ВАЖНО: stock Bass=Trebl=0 НЕ является нейтральным проходом.
 * zme_stock -- точное stock-звучание; zme_bass/zme_high -- явно отдельный
 * нейтральный адаптер: x + (stock(amount,0)-stock(0,0)), либо Trebl-аналог.
 * Оба stock-выхода считаются из ОДНОГО и того же обновления фильтра.
 * Это не утверждение, что адаптер целиком равен stock ZDL.
 * При amount==0 возвращается сам x (включая знак нуля), память обновлена.
 *
 * Один ZmeState на канал И НА вызов обработки. Для последовательных
 * zme_bass/zme_high нужны отдельные состояния. Для двух ручек stock вместе
 * вызывать zme_stock(x,bass,trebl,state) один раз, не оба адаптера.
 * Инициализация: ZmeState s={0}; либо zme_reset(&s).
 * Вход и параметры конечные float; amount в [0,1], без квантования к UI.
 * Доказательства и воспроизводимые тесты: pc_test/exciter_reverse/.
 */

#if defined(__TI_COMPILER_VERSION__)
#define ZME_PRAGMA_I(x) _Pragma(#x)
#define ZME_PRAGMA(x) ZME_PRAGMA_I(x)
#define ZME_INLINE(name) ZME_PRAGMA(FUNC_ALWAYS_INLINE(name)) static inline
#else
#define ZME_INLINE(name) static inline
#endif

typedef struct ZmeState {
    float band;
    float low;
} ZmeState;

typedef struct ZmeBands {
    float high;
    float band;
    float low;
} ZmeBands;

ZME_INLINE(zme_reset) void zme_reset(ZmeState *s)
{
    s->band = 0.0f;
    s->low = 0.0f;
}

ZME_INLINE(zme_clip) float zme_clip(float v)
{
    v = v > 1.0f ? 1.0f : v;
    return v < -1.0f ? -1.0f : v;
}

ZME_INLINE(zme_bass_coefficient) float zme_bass_coefficient(float amount)
{
    float span = 10.0f - 3.644772052764892578125f;
    float v = amount * span;
    v = v * amount;
    return v + 3.644772052764892578125f;
}

ZME_INLINE(zme_high_coefficient) float zme_high_coefficient(float amount)
{
    float span = 6.0f - 1.8875000476837158203125f;
    float v = amount * span;
    v = v * amount;
    return v + 1.8875000476837158203125f;
}

ZME_INLINE(zme_filter) void zme_filter(float x, ZmeState *s, ZmeBands *v)
{
    float h = 0.7200000286102294921875f * x;
    h = h - 6.0f * s->band;
    h = zme_clip(h - s->low);
    float b = zme_clip(s->band + 0.0498613826930522918701171875f * h);
    float l = 0.0498613826930522918701171875f * b;
    l = 1.60000002384185791015625f * l;
    l = zme_clip(s->low + l);
    s->band = b;
    s->low = l;
    v->high = h;
    v->band = b;
    v->low = l;
}

ZME_INLINE(zme_stock_wet) float zme_stock_wet(const ZmeBands *v,
                                            float bass_co, float high_co)
{
    float y = 8.0f * v->band + high_co * v->high;
    y = bass_co * v->low + y;
    return zme_clip(y) * 0.89999997615814208984375f;
}

ZME_INLINE(zme_stock_coefficients) float zme_stock_coefficients(float x, float bass_co,
                                                              float high_co, ZmeState *s)
{
    ZmeBands v;
    zme_filter(x, s, &v);
    return zme_stock_wet(&v, bass_co, high_co);
}

ZME_INLINE(zme_stock) float zme_stock(float x, float bass, float trebl, ZmeState *s)
{
    return zme_stock_coefficients(x, zme_bass_coefficient(bass),
                                 zme_high_coefficient(trebl), s);
}

ZME_INLINE(zme_bass) float zme_bass(float x, float amount, ZmeState *s)
{
    ZmeBands v;
    zme_filter(x, s, &v);
    if (amount == 0.0f) return x;
    float y = zme_stock_wet(&v, zme_bass_coefficient(amount), 1.8875000476837158203125f);
    float zero = zme_stock_wet(&v, 3.644772052764892578125f, 1.8875000476837158203125f);
    return x + (y - zero);
}

ZME_INLINE(zme_high) float zme_high(float x, float amount, ZmeState *s)
{
    ZmeBands v;
    zme_filter(x, s, &v);
    if (amount == 0.0f) return x;
    float y = zme_stock_wet(&v, 3.644772052764892578125f, zme_high_coefficient(amount));
    float zero = zme_stock_wet(&v, 3.644772052764892578125f, 1.8875000476837158203125f);
    return x + (y - zero);
}

#undef ZME_INLINE
#if defined(__TI_COMPILER_VERSION__)
#undef ZME_PRAGMA
#undef ZME_PRAGMA_I
#endif
#endif
