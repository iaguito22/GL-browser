# Lumen Mobile

Navegador móvil para Android construido con **Blood 0.0.26** (`arm64-v8a`), WebView nativo del sistema y una capa UI Android ligera y fluida sin dependencias externas.

Inspirado en el diseño y arquitectura de [Lumen (escritorio)](../../2026-12-30-goal-configura-blood-desde-https-f6c1cf02/lumen/README.md) y en las capturas de referencia: barra inferior flotante adaptativa (claro/oscuro), menú agrupado oscuro con interruptor verde de bloqueo, `Tab Switcher Deck` con `Spaces`, hibernación agresiva de pestañas y animaciones con física de muelles a 60/120 Hz.

## Artefacto listo para instalar

- **APK firmada y alineada (16 KB):** `dist/lumen-mobile.apk` (**521,071 bytes ≈ 0.5 MB**)
- **Core Blood 0.0.26 (`arm64-v8a`):** `core/target/arm64-v8a/liblumen_core.so` (**387,832 bytes**, `EM_AARCH64`, alineación `PT_LOAD` de 16 KB, `NEEDED: [libdl.so, libc.so]`)
- **Nota sobre ABIs:** Blood 0.0.26 compila de forma nativa para `android-arm64` (`aarch64-unknown-linux-android28`). En `lib/arm64-v8a/` la APK ejecuta el binario real de Blood. Como el emulador local `oto10wh` es `x86_64`, `lib/x86_64/liblumen_jni.so` incluye `jni/lumen_core_x86_shim.c` con exactamente la misma ABI `core/lumen_mobile.h`.

## Estructura

- `core/` — Paquete Blood 0.0.26 (`lumen_mobile`):
  - `navigation.blood` — resolución inteligente URL/búsqueda, `display_host`, `favicon_badge` y bloqueador de 42 reglas de anuncios/rastreadores sin asignaciones en ruta caliente.
  - `session.blood` — `Page`, `Tab`, `Space` (hasta 9), `Favorites` (8), `Bookmarks` (64), `History` (64), `Downloads` (32), zoom, modo escritorio, `Night Shade` y serialización JSON.
  - `pool.blood` — piscina de **un único WebView** (`Lease`, expiración a los 15 s en segundo plano).
  - `motion.blood` — muelle armónico amortiguado (`Spring`) con cero asignaciones en memoria.
  - `omnibox.blood` — motor local de sugerencias (pestañas abiertas, marcadores, historial, URL/búsqueda, acciones rápidas).
  - `ffi.blood` y `lumen_mobile.h` — ABI C (`@export("lm_*")`) con estado en `std.hot.try_box_new_shared` (sin globales mutables ni `std.Unsafe`).
  - `tests.blood` y `bench.blood` — pruebas unitarias, de propiedades (`--seeds 128`), `@budget(max_heap_allocs: 0)` y benchmarks.
- `jni/` — puente JNI `lumen_jni.c` (resolución `snprintf` con reintento dinámico y `blood_thread_enter/leave`) y `lumen_core_x86_shim.c`.
- `android/` — app nativa Android (`dev.lumen.mobile`, Java puro + SDK `WebView`, `Choreographer` springs, sin Gradle ni librerías pesadas).
- `scripts/` — `android-env.ps1` y `debug.keystore` local.
- `qa/` — servidor local de pruebas (`test_server.py`) y suite automatizada en emulador (`verify_emulator.py`, `last_report.json`).
- `build-apk.ps1` — compilación completa rápida (`aapt2` + `javac` + `d8` + NDK Clang + `zipalign` + `apksigner`).

## Funcionalidades y gestos

- **Barra inferior flotante adaptativa (claro/oscuro):** se adapta automáticamente al `theme-color` y luminancia de cada página (`blood-lang.org` oscura, `es.wikipedia.org` clara), con iconos de barra de estado sincronizados y degradado inferior sutil.
- **Gestos fluidos:** deslizar horizontalmente sobre la píldora central cambia de pestaña con física de muelles; deslizar hacia arriba abre el `Tab Switcher Deck`; scroll hacia abajo oculta suavemente la barra y scroll hacia arriba la recupera.
- **Menú oscuro agrupado:** `< > título ↻`, acciones rápidas (`Reader Mode`, `Copiar enlace`, `Compartir`), `Find on Page`, `Print`, `History`, `Bookmarks`, `Downloads`, `Night Shade`, `Page Zoom (− 100% +)`, `Desktop Site`, `Translate`, `Block Ads and Trackers` con contador en vivo, `Site Settings` y `Open in Default Browser`.
- **Tab Switcher Deck & Spaces:** indicador `active · sleeping · blocked`, botón `Hibernate`, pills de `Spaces` (`Personal`, `Work`, `Studio`, `+`), tira de fijadas, tarjetas 2 columnas con miniaturas `RGB_565` de baja memoria, etiqueta `☾ Sleep` y swipe para cerrar.
- **Omnibox y página de inicio:** sugerencias instantáneas con filtros (`GO`, `TAB`, `HISTORY`, acciones rápidas) y cuadrícula 4×2 de favoritos.

## Resultados medidos

### Blood Core (`blood test`, `blood lint`, `blood bench -O3`)
- `blood check`: OK
- `blood test --release`: `8/8 passed` (incluye `@budget(max_heap_allocs: 0, max_buffer_copies: 0)` para `reconcile`, `blocked_host`, `spring_step`)
- `blood test --release --seeds 128`: `2/2` propiedades (`256` casos aleatorios sin fallos)
- `blood lint --dead`: `0` avisos, `0` código muerto
- Benchmarks (`-O3`):
  - `bench_spring`: **0.28 ns** (p95 0.39 ns)
  - `bench_switch_lease`: **7.18 ns** (p95 18.10 ns)
  - `bench_adblock` (42 reglas): **23.41 ns** (p95 24.70 ns)
  - `bench_startup`: **118.1 ns** (p95 148.4 ns)
  - `bench_restore_100`: **35.6 µs** (p95 40.9 µs)

### Emulador Android (`oto10wh`, x86_64 API 33, 1080×2400)
- **APK:** `521,071` bytes (~0.5 MB), firmada y alineada a 16 KB
- **Crashes (`logcat`):** `0`
- **Arranque en frío (`am start -W`):** `2,406 ms` total (en emulador SwiftShader)
- **RAM deduplicada (`Total PSS by process`):** `79.3 MB` app (`dev.lumen.mobile`) + `61.5 MB` **1 único** renderizador WebView (`sandboxed_process0`) = `140.8 MB` combinados (`157.1 MB` incluyendo `webview_zygote` y `webview_service`)
- **QA funcional:** `42` rastreadores bloqueados (contador en vivo e interruptor verde `#34C759`), zoom `100% → 110%`, auto-ocultado en scroll, cambio automático claro/oscuro e hibernación tras 16 s en segundo plano verificados.

## Compilar y verificar

```powershell
# Recompilar core Blood (host tests + arm64-v8a .so)
. .\scripts\android-env.ps1
Push-Location core
blood check
blood test --release
blood test --release --seeds 128
blood lint --dead
blood build --target android-arm64 --emit cdylib --release -o target\arm64-v8a\liblumen_core.so
Pop-Location

# Empaquetar y firmar APK
powershell -NoProfile -ExecutionPolicy Bypass -File .\build-apk.ps1

# QA automatizada en emulador
python .\qa\verify_emulator.py
```

Para instalar en un móvil Android real por USB:
```powershell
& "$env:ANDROID_HOME\platform-tools\adb.exe" install -r .\dist\lumen-mobile.apk
```
