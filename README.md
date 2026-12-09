# ZMIY 0.04 (English)

Three-band multimode overdrive/distortion for Zoom MS-70CDR (firmware 2.10). The stereo input is split by a Linkwitz-Riley 4th-order crossover into Low, Mid and High bands; each band gets its own drive and its own shaper mode. A bass exciter, a compressor/limiter and a master volume complete the chain. The built-in Zoom exciter is used with its neutral offset removed, so at zero settings it is exactly transparent.

Version 0.04: the ZDL file is at the repository root, sources are in `effects/`. Effect ID 515, category Dynamics (gid 3). No custom firmware required — works in stock 2.10 and DialUp CFW.

![ZMIY on the MS-70CDR screen](docs/screen.png)

## Install

1. Copy `ZMIY.ZDL` and `ZMIY.png` together into Effect Manager; the PNG is the thumbnail.
2. Before installing, remove an older ZMIY: Effect Manager does not replace an effect with the same ID.
3. Put ZMIY in a free slot and set Mix to taste. Default Mix = 100 (full effect).
4. If the pedal hangs: power off, hold the left knob, power on, All Initialize, footswitch.

## Signal chain

```
Bass Exciter -> Comp pre-gain -> LR4 crossover -> band shapers -> High Exciter
             -> soft limiter -> dry/wet Mix -> Master Volume
```

| Knob | What it does |
|---|---|
| Freq1 | Low/Mid crossover, 20 Hz … 800 Hz, logarithmic. Default 62 (200 Hz). |
| Freq2 | Mid/High crossover, 800 Hz … 8 kHz, logarithmic. Default 48 (2.4 kHz). |
| Mix | Dry / wet crossfade. 0 = bit-exact bypass, 100 = full effect. |
| DrvLow | Low band drive: shaper mode + 1…32x gain inside the mode. |
| DrvMid | Mid band drive, same five modes. |
| DrvHi | High band drive, same five modes. |
| Volume | Master output level, 0…2x. Default 50 = unity. |
| Comp | Below centre (0…49): pre-gain before the crossover up to +12 dB. Centre 50: off. Above centre (51…100): soft limiter, ceiling 1.0 … 0.25 (~ -12 dB), ~1 ms attack / ~40 ms release. |
| Juice | Mix of the two Zoom exciters: 0 both off, 33 high max, 66 both max, 100 bass max. |

### Shaper modes

Each drive knob covers 0…100 and is split into five 20-step segments. Inside a segment the gain grows smoothly from 1x to 32x.

| UI range | Mode | Sound |
|---|---|---|
| 0–19 | Soft | Cubic soft clip, smooth and musical. |
| 20–39 | Hard | Hard clip at ±1, aggressive and edge-of-breakup. |
| 40–59 | Poly7 | Smooth 7th-order polynomial, less harsh than Hard, stronger than Soft. |
| 60–79 | Fract | Wavefolder with reflection above ±1, characteristic "bouncing" harmonics. |
| 80–100 | Tfold | Triple symmetric fold, the most extreme mode with the most harmonics. |

All modes are C1-continuous at the segment edges and have unity slope near zero, so quiet signals pass through cleanly.

### What is worth knowing

- At Mix = 0 the dry signal is passed bit-for-bit; the wet path still runs but is not mixed in.
- The crossover is flat enough that the summed bands stay within 0.9926…0.9994 gain at the crossover points.
- The exciters are reverse-engineered from the stock `MS-70CDR_EXCITER.ZDL` and checked bit-for-bit at 202 UI values; their zero setting is neutral.
- Juice adds the bass exciter before the crossover and the high exciter after the wet path, so it colours both the low-end weight and the top-end sheen.
- ZDL size 22 974 bytes; DSP load about 26–28% average, up to ~58% peaks.

## Building from source

Apart from the TI C6000 CGT 8.5.0.LTS compiler, everything is here: `effects/zmiy/`, shared headers in `effects/include/`, the ZDL linker and screen helpers in `toolchain/zdl/` (from ZoomMultistompZDL, MIT, with our fixes).

1. Install TI CGT 8.5.0.LTS (part of Code Composer Studio). If it is not in the default location, set `TI_CGT_C6000` in `paths.py`.
2. Run `python effects/zmiy/build.py` — it writes `ZMIY.ZDL` and `ZMIY.png` into the root. `ZDL_OUT` changes the folder.
3. PC checks: `python effects/zmiy/pc_test/run_smoke.py` (19 tests). `run_zdl.py` compares the built ZDL with the PC model in the C674x emulator.

## History

See CHANGELOG.md for versions and test builds.

## Related Zoom MS projects

- [DialUp CFW](https://github.com/Senty3kat/dialup5-cfw) — custom firmware for MS-70CDR.
- [Zoom MS emulator](https://github.com/Senty3kat/zoom-ms-emulator) — C674x emulator for firmware, UI, audio and USB debugging.
- [ExprPedal ZDL](https://github.com/Senty3kat/ExprPedal-ZDL-MS70CDR), [Vocowder ZDL](https://github.com/Senty3kat/Vocowder-ZDL-MS70CDR), [XDuck ZDL](https://github.com/Senty3kat/XDuck-ZDL-MS70CDR), [sForm ZDL](https://github.com/Senty3kat/sForm-ZDL-MS70CDR) — other effects for MS-70CDR.
- [Doom CFW](https://github.com/Senty3kat/zoom-ms-doom-cfw) — Doom running on the same hardware.

## License

MIT. The ZDL toolchain is MIT as well (ZoomMultistompZDL).

---

# ZMIY 0.04 (Русский)

Трёхполосный многорежимный овердрайв/дистошн для Zoom MS-70CDR (прошивка 2.10). Стерео-сигнал делится фильтром Линквиц-Райли 4-го порядка на низкую, среднюю и высокую полосы; у каждой полосы свой драйв и свой режим шейпера. В цепи также басовый эксайтер, компрессор/лимитер и мастер-громкость. Штатный эксайтер Zoom используется с убранным нулевым смещением, поэтому при нулевых настройках он прозрачен.

Версия 0.04: ZDL-файл лежит в корне репозитория, исходники — в `effects/`. Номер эффекта 515, категория Dynamics. Кастомная прошивка не нужна — работает в стоке 2.10 и DialUp CFW.

![ZMIY на экране MS-70CDR](docs/screen.png)

## Установка

1. Скопируй `ZMIY.ZDL` и `ZMIY.png` рядом в Effect Manager; PNG — превью эффекта.
2. Перед установкой удали старый ZMIY: Effect Manager не заменяет эффект с тем же номером.
3. Поставь ZMIY в свободный слот и настрой Mix. По умолчанию Mix = 100 (полный эффект).
4. Если педаль зависла: выключи питание, зажми левую ручку, включи питание, выбери All Initialize, нажми футсвич.

## Сигнальная цепь

```
Bass Exciter -> Comp pre-gain -> кроссовер LR4 -> шейперы полос -> High Exciter
             -> мягкий лимитер -> Mix dry/wet -> Master Volume
```

| Ручка | Что делает |
|---|---|
| Freq1 | Кроссовер Low/Mid, 20 Гц … 800 Гц, логарифмически. По умолчанию 62 (200 Гц). |
| Freq2 | Кроссовер Mid/High, 800 Гц … 8 кГц, логарифмически. По умолчанию 48 (2,4 кГц). |
| Mix | Микс сухого и обработанного. 0 — побитово точный байпас, 100 — полный эффект. |
| DrvLow | Драйв низкой полосы: режим шейпера и гейн 1…32× внутри режима. |
| DrvMid | Драйв средней полосы, те же пять режимов. |
| DrvHi | Драйв высокой полосы, те же пять режимов. |
| Volume | Мастер-громкость, 0…2×. По умолчанию 50 — unity. |
| Comp | Ниже центра (0…49): предгейн перед кроссовером до +12 дБ. Центр 50: выключен. Выше центра (51…100): мягкий лимитер, потолок 1,0 … 0,25 (~ −12 дБ), атака ~1 мс, релиз ~40 мс. |
| Juice | Микс двух эксайтеров Zoom: 0 — оба выкл, 33 — High max, 66 — оба max, 100 — Bass max. |

### Режимы шейпера

Каждая ручка драйва занимает 0…100 и делится на пять сегментов по 20 шагов. Внутри сегмента гейн плавно растёт от 1× до 32×.

| UI | Режим | Звук |
|---|---|---|
| 0–19 | Soft | Кубический софт-клип, гладкий и музыкальный. |
| 20–39 | Hard | Жёсткое ограничение на ±1, агрессивный, на грани срыва. |
| 40–59 | Poly7 | Гладкий полином 7-го порядка: мягче Hard, сильнее Soft. |
| 60–79 | Fract | Волновой фолдер с отражением выше ±1, характерные «отскакивающие» гармоники. |
| 80–100 | Tfold | Тройной симметричный фолдер, самый экстремальный режим. |

Все режимы C1-непрерывны на стыках и имеют единичный наклон около нуля, поэтому тихий сигнал проходит чисто.

### Что важно знать

- При Mix = 0 сухой сигнал идёт побитово без изменений; wet-тракт всё равно считается, но не подмешивается.
- Кроссовер достаточно плоский: сумма полос на точках раздела даёт усиление 0,9926…0,9994.
- Эксайтеры реверс-инженерены из стокового `MS-70CDR_EXCITER.ZDL` и проверены побитово на 202 значениях ручек; нулевое положение нейтрально.
- Juice добавляет басовый эксайтер до кроссовера, а высокий — после wet-тракта: влияет и на низ, и на верх.
- Размер ZDL 22 974 байт; нагрузка DSP ~26–28% в среднем, пики ~58%.

## Сборка из исходников

Кроме компилятора TI C6000 CGT 8.5.0.LTS всё лежит в репозитории: `effects/zmiy/`, общие заголовки в `effects/include/`, линкер ZDL и помощники экрана в `toolchain/zdl/` (из ZoomMultistompZDL, MIT, с нашими исправлениями).

1. Установи TI CGT 8.5.0.LTS (входит в Code Composer Studio). Если он не в стандартном месте, укажи `TI_CGT_C6000` в `paths.py`.
2. Запусти `python effects/zmiy/build.py` — он пишет `ZMIY.ZDL` и `ZMIY.png` в корень. `ZDL_OUT` меняет папку.
3. Проверки на ПК: `python effects/zmiy/pc_test/run_smoke.py` (19 тестов). `run_zdl.py` сравнивает готовый ZDL с ПК-моделью в эмуляторе C674x.

## История

См. CHANGELOG.md — там записаны все версии, включая тестовые.

## Другие проекты по Zoom MS

- [DialUp CFW](https://github.com/Senty3kat/dialup5-cfw) — кастомная прошивка для MS-70CDR.
- [Эмулятор Zoom MS](https://github.com/Senty3kat/zoom-ms-emulator) — эмулятор C674x для отладки прошивки, UI, аудио и USB.
- [ExprPedal ZDL](https://github.com/Senty3kat/ExprPedal-ZDL-MS70CDR), [Vocowder ZDL](https://github.com/Senty3kat/Vocowder-ZDL-MS70CDR), [XDuck ZDL](https://github.com/Senty3kat/XDuck-ZDL-MS70CDR), [sForm ZDL](https://github.com/Senty3kat/sForm-ZDL-MS70CDR) — другие эффекты для MS-70CDR.
- [Doom CFW](https://github.com/Senty3kat/zoom-ms-doom-cfw) — Doom на том же железе.

## Лицензия

MIT. Тулчейн ZDL тоже MIT (ZoomMultistompZDL).
