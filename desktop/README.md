# Lumen

Navegador de escritorio v2 para Windows x64, hecho con Blood 0.0.26 y WebView2. Abre **Lumen.exe** y escribe una dirección o una búsqueda. El motor de búsqueda predeterminado es Google y puede cambiarse en Ajustes (Google, DuckDuckGo, Brave o Kagi). Las sugerencias se calculan localmente.

La compilación se probó en Windows 11 con WebView2 Runtime (`159.0.4402.78`), las bibliotecas de ejecución de Visual C++ x64 y una CPU compatible con x86-64-v3. El ejecutable incluye el cargador de WebView2. No incorpora una distribución de Chromium. La interfaz está en inglés, como en la captura de referencia.

## Novedades de v2

- **Ajustes completos con simulador visual en vivo (`Ctrl+,`):** cinco categorías (*Appearance*, *Adblock & Privacy*, *Performance*, *Search & Sync*, *Shortcuts*) con vista previa interactiva que refleja en tiempo real la opacidad del cristal (`25–95%`), el ancho de la barra lateral (`200–320 px`), el radio de las esquinas (`0–20 px`), los colores de acento por Space, el modo compacto, el nivel de bloqueo y la hibernación.
- **Bloqueador de anuncios Blood de nueva generación:** 381 dominios reales (`199` en *Standard* + `182` extra en *Aggressive*) + `19` tokens de ruta en *Aggressive*, tabla hash FNV-1a inversa de 1024 huecos residente en L1 (`8 KiB`), lista de permitidos por sitio, CSS cosmético estático condicional de `347 B` (solo se inyecta si la página contiene algún nodo coincidente, sin `MutationObserver`) y panel rápido **Shields** en la barra de direcciones.
- **Productividad:** pestañas cerradas recuperables (`Ctrl+Shift+T`, pila circular de 16), carpetas personalizadas en `PINNED`, arrastrar y soltar pestañas entre carpetas y `TODAY`, iconos cacheados (`32 × 32` LRU máx. 48 entradas + disco), **Find on Page (`Ctrl+F`)**, **Peek Preview** (`Shift+Click` / `Alt+Click`), **Split View** (2 pestañas lado a lado compartiendo un único entorno WebView2, divisor `25–75%`) y barra lateral con auto-revelado al acercar el cursor al borde izquierdo (`8 px`).
- **Sincronización portátil:** exportación e importación de `SyncBundle` JSON (`Spaces`, favoritos e historial) y servidor HTTP **LAN Wi-Fi Sync** opcional (carga `ws2_32.dll` solo mientras está activo: 0 hilos y 0 RAM cuando está apagado).

## Controles y atajos

| Acción | Teclado o ratón |
| --- | --- |
| Abrir en una pestaña nueva / Barra de comandos | Ctrl+T |
| Editar la dirección actual | Ctrl+L |
| Buscar en la página | Ctrl+F |
| Paleta de comandos | Ctrl+Shift+P |
| Abrir Ajustes | Ctrl+, o engranaje inferior izquierdo |
| Recuperar pestaña cerrada | Ctrl+Shift+T o insignia `↺ N` |
| Cerrar pestaña | Ctrl+W, clic central o × al pasar el ratón |
| Avanzar o retroceder entre pestañas | Ctrl+Tab o Ctrl+Mayús+Tab |
| Ocultar o mostrar la barra lateral | Ctrl+S (auto-revelado en borde izquierdo si está activo) |
| Recargar o detener | F5, Esc o botón de recarga |
| Hibernar o reactivar | Ctrl+H o clic en la pestaña para despertarla |
| Fijar o soltar | Clic derecho sobre la pestaña o chincheta al pasar el ratón |
| Menú contextual completo (Split, Peek, carpeta) | Shift+Clic derecho sobre la pestaña |
| Reordenar / mover pestaña a carpeta | Arrastrar y soltar (>6 px) |
| Vista previa flotante (Peek) | Shift+Click o Alt+Click en un enlace |
| Añadir o quitar favorito | Ctrl+D. El clic derecho sobre un favorito lo elimina |
| Cambiar de Space | Ctrl+1 a Ctrl+9 o puntos de color inferiores |
| Crear Space / carpeta fijada | Botón `+` inferior / `+` junto a `PINNED` |
| Panel rápido Shields | Icono de escudo en la barra de dirección |

Puedes arrastrar la ventana desde un hueco de la barra lateral o desde el borde superior. El marco, la tarjeta vacía, la barra de comandos y el modal de Ajustes usan cristal acrílico translúcido de Windows que responde suavemente al fondo del escritorio. La página web activa mantiene su opacidad.

## Memoria, sesión y WebView2

Blood dirige la sesión, la resolución de direcciones, los atajos, las reglas de bloqueo y la asignación de vistas. El adaptador Win32 en C++ usa una interfaz C para mensajes, dibujo nativo GDI+ y WebView2.

- **Un único entorno WebView2:** cambiar de pestaña destruye el controlador anterior; **Split View** y **Peek** comparten el mismo `ICoreWebView2Environment` y destruyen su controlador secundario inmediatamente al cerrarse.
- **Suspensión e hibernación:** cuando la pestaña está pausada o minimizada se usa `ICoreWebView2_3::TrySuspend` / `Resume` (`MemoryUsageTargetLevel::NORMAL` mientras está activa). El tiempo de auto-hibernación es configurable en Ajustes (`Off`, `10s`, `15s`, `30s`, `1m`, `2m`, `5m`; `0` = manual).
- **Subprocesos innecesarios desactivados:** extensiones, autocompletado general, guardado de contraseñas, páginas de error integradas, DevTools, gestos de deslizamiento y zoom de pellizco desactivados por defecto. El pipeline V8 (Sparkplug/Maglev/TurboFan) y la rasterización GPU (`--enable-gpu-rasterization --enable-zero-copy --ignore-gpu-blocklist`) permanecen activos.
- **Compatibilidad de sesión:** `%LOCALAPPDATA%\Lumen\session.json` mantiene compatibilidad total con sesiones v1 mediante valores predeterminados en todos los campos nuevos. La escritura es atómica y se agrupa durante 650 ms.

## Compilación desde las fuentes

Instala [Blood 0.0.26](https://github.com/anomalyco/blood/releases/tag/v0.0.26) siguiendo la [guía de Windows](https://github.com/anomalyco/blood/blob/v0.0.26/docs/windows-bootstrap.md). Para una copia nueva usa Python 3.11 o posterior desde `desktop/`:

```powershell
python bootstrap.py
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

## Verificación

```powershell
. .\env.ps1
blood check
blood test
blood test --release --engine native --seeds 128
blood lint --dead
blood bench --samples 9
```

Pruebas de escritorio y benchmark real (requieren escritorio interactivo desbloqueado y Lumen cerrado):

```powershell
python -m pip install psutil Pillow
$env:LUMEN_LONG_TEST = '1'
python smoke.py
python glass_test.py
python qa/verify_v2_ui.py
python qa/speedometer_bench.py --label post-v2 --out qa/speedometer-post-v2.json
```

## Resultados en este equipo

El ejecutable ocupa **1 020 928 bytes** (`997,0 KiB`, compilado con `blood build --release --opt s` y 0 advertencias con `-Wall -Wextra -Werror`). La ventana inicial respondió en **60,1 ms** en frío (`42,6–58,8 ms` en reinicios).

### Memoria (`smoke.py`, `LUMEN_LONG_TEST=1`)

| Escenario | Privada de Lumen | Residente de Lumen | Privada de procesos web | Procesos |
| --- | ---: | ---: | ---: | ---: |
| Ventana inicial | 11,53 MiB | 24,20 MiB | 0 MiB | 0 |
| Una página local | 7,06 MiB | 28,10 MiB | 130,04 MiB | 6 |
| Dos pestañas tras un cambio | 7,13 MiB | 29,07 MiB | 166,40 MiB | 6 |
| Hibernación manual | 7,23 MiB | 5,75 MiB | 0 MiB | 0 |
| Restauración de 100 pestañas | 7,02 MiB | 27,37 MiB | 132,91 MiB | 6 (1 renderizador) |

`smoke.py` confirmó la recuperación de `875 px` de desplazamiento tras cambio de pestaña y reinicio, la hibernación automática tras `15 s` minimizado y `100` pestañas con un único proceso renderizador. `glass_test.py` confirmó la respuesta acrílica en barra lateral (`(96, 52, 34)` frente a `(43, 64, 88)`), tarjeta vacía (`(96, 62, 46)` frente a `(66, 69, 77)`), barra de comandos (entrada `(68, 57, 58)` frente a `(59, 59, 68)`, cuerpo `(50, 33, 28)` frente a `(38, 36, 39)`) y opacidad exacta de la página web (`(60, 119, 127)` en ambos).

### Blood (`blood check`, `test`, `lint`, `bench`)

- `blood check`: `ok: check`
- `blood test`: **`21/21` passed** (incluye compatibilidad con `session.json` v1, carpetas, drag-and-drop, pila de cerradas, Split View, ajustes, SyncBundle y suite exhaustiva de 381 dominios + 19 rutas)
- `blood test --release --seeds 128`: **`6/6` passed** (`768` casos nativos en release)
- `blood lint --dead`: **`0` hallazgos, `0` código muerto**

| Microbenchmark (`blood bench --samples 9`, `-O3`) | Mediana | p95 | Pico RSS |
| --- | ---: | ---: | ---: |
| `bench_switch` | 3,74 ns | 3,78 ns | 3,8 MiB |
| `bench_adblock_aggr_path` (URL + hash + 19 rutas) | 17,56 ns | 17,76 ns | 3,8 MiB |
| `bench_adblock_allow` (3 hosts limpios vs 381 reglas) | 35,52 ns | 36,01 ns | 3,8 MiB |
| `bench_adblock` (2 hosts vs 381 reglas) | 44,37 ns | 59,17 ns | 3,8 MiB |
| `bench_adblock_hit` (2 anuncios vs 381 reglas) | 55,67 ns | 69,06 ns | 3,8 MiB |
| `bench_startup` | 61,63 ns | 62,96 ns | 3,8 MiB |
| `bench_restore_100` | 23,96 µs | 24,75 µs | 4,1 MiB |

### Speedometer 3.1 real (`Edg/159.0.4402.78`, `1056×750 @ 1.25×`)

| Ejecución | Puntuación (± CI) | Geomean | Duración | RAM pico (WS / Priv) | Procesos |
| --- | ---: | ---: | ---: | ---: | ---: |
| `baseline` (v1, 24 reglas) | **27,2 ± 1,7** | 37,03 ms | 30,04 s | 863,55 / 847,16 MB | 7 |
| `post-v2` (default, 381+19 reglas) | **26,3 ± 1,5** | 38,21 ms | 32,53 s | 962,91 / 925,43 MB | 7 |
| `post-v2-r2` (repetición default) | **26,6 ± 1,6** | 37,84 ms | 30,07 s | 931,12 / 880,26 MB | 7 |
| `post-v2-gpu` (`--enable-gpu-rasterization --enable-zero-copy --ignore-gpu-blocklist`) | **27,6 ± 1,4** | 36,39 ms | 30,07 s | 924,76 / 889,49 MB | 7 |
| `post-v2-noblk` (`blocking=False`) | **27,7 ± 1,4** | 36,31 ms | 30,09 s | 937,20 / 912,50 MB | 7 |
| **`post-v2-final` (build final con GPU + CSS condicional + bloqueo ON)** | **27,3 ± 1,4** | **36,80 ms** | **30,14 s** | 964,44 / 926,57 MB | 7 |

*Nota:* en todas las ejecuciones `Lumen.exe` mantiene ~27 MB WS / ~7 MB privados; más del 96% de la RAM pico pertenece a `msedgewebview2.exe`. Los artefactos JSON están en `qa/speedometer-*.json`.

Los avisos de Blood y WebView2 se incluyen en `licenses`.
