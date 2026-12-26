# Estado de la versión 0.9.0 (26-12-2026)

Framework: JUCE 9.0.1 (a petición tuya; sustituye al VST3 SDK propuesto en el informe de Fase 1).

## Probado aquí (motor DSP, g++ en Linux) — detalle en informe_pruebas.txt
Curvas y knees, Threshold, Ratio, FF/FB, tiempos, Auto Release, Lookahead, latencia de los 9 factores,
nulo de transparencia, Dry/Wet, Bypass, conmutaciones, Tape/Tube, Pre/Post, sidechain, Listen, Link,
Dual Mono, Mid/Side, techo True Peak, bloques y sample rates, entradas no válidas.

## Escrito pero SIN verificar
- Capa JUCE (procesador, interfaz, presets, estado): solo comprobación de sintaxis con cabeceras simuladas.
- CMake, parche de JUCE, `build_windows.bat` y flujo de GitHub Actions: no ejecutados.
- Automatización con precisión de muestra: depende del parche. Aplica cada punto como escalón suavizado,
  no como rampa lineal entre puntos.
- Carga en DAW, escalado de interfaz, sidechain por host.

## No cumplido o pendiente
- **128x y 264x no funcionan en tiempo real en el equipo de prueba** (Xeon 2,3 GHz, un núcleo, 48 kHz):
  128x ~100 % FF / ~144 % FB; 264x ~200 % FF / ~285 % FB (varía unos puntos entre ejecuciones).
  El cálculo es correcto (útil para render offline),
  pero en directo habrá cortes salvo que tu CPU sea bastante más rápida (sin medir).
  El 34 % del informe de Fase 1 era de un prototipo simplificado y no vale para el motor real.
  Siguiente paso: vectorizar detector, curvas y saturación (SIMD).
- Sin SIMD escrito a mano; todo el motor usa doble precisión.
- Sin validador de Steinberg ni pluginval.
- Interfaz dibujada con vectores: sigue la distribución y colores del boceto, sin sus texturas fotorrealistas.
  El logotipo usa la fuente Segoe Script de Windows.
- La musicalidad (Hold, Auto Release, saturación, curvas) necesita tu escucha y ajuste.

## Comportamientos que conviene saber
- Latencia a 48 kHz: 340 muestras (7,1 ms) en 1x; 387–400 (unos 8,3 ms) con oversampling.
- Tiempos medidos en tono sostenido: Attack 10 ms → 12,9 ms; Release 200 ms → 318 ms
  (el Release manual se alarga hasta 1,5x con compresión densa).
- Cambiar Mid/Side hace un fundido breve. Cambiar oversampling reinicia el motor con fundido de entrada.
- En Mid/Side, Listen devuelve la señal del detector decodificada a estéreo.
- El sidechain interno se toma tras Input Gain; SC Gain actúa solo sobre el externo.
- Bypass no pasa por la protección True Peak.

## Curvas (d = nivel − Threshold; o = d con knee de 0/6/12 dB; S = 1 − 1/Ratio)
Clean S·o · Vintage S·o·(1−0,35·e^(−o/8)) · Punch S·o²/(o+2) ·
Limiting S·[o+0,8·(1−S)·(o−6·(1−e^(−o/6)))] · en Feed-Back se divide por (1−S) dentro del bucle.

## Ruta de señal
Entrada → Input Gain → subida Nx → retardo lookahead → [M/S] → Pre-Sat → VCA → Post-Sat → [L/R] →
bajada Nx → filtro DC → Makeup → Dry/Wet → limitador True Peak → Bypass → salida.
Detector: (interno ↔ externo) → HPF 120 → LPF 18k → Peak/RMS → curva → Hold/Attack/Release → ganancia.
