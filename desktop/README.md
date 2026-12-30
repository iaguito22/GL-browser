# Lumen

Navegador ultraligero para **Windows x64** (`Lumen.exe`) y **Android** (`lumen-mobile.apk`), construido con **Blood 0.0.26**, **Direct2D 1.1 + DirectComposition + DirectWrite** (chrome 100% GPU, **0 GDI+**) y **WebView2** / **Android WebView**.

## Release `v0.0.4`

- **`Lumen.exe`** (`1,123,328` B / `1.07 MiB`, Windows x64) — [Descargar](https://github.com/iaguito22/lumen/releases/download/v0.0.4/Lumen.exe)
- **`lumen-mobile.apk`** (`652,143` B / `636.9 KiB`, Android con core real Blood `arm64-v8a`) — [Descargar](https://github.com/iaguito22/lumen/releases/download/v0.0.4/lumen-mobile.apk)

## Novedades `v0.0.4`

### Desktop (Direct2D 1.1 + `ID2D1GaussianBlur` + Zen Features)
- **Blur gaussiano real en GPU (`ID2D1GaussianBlur`):** desenfoque esmerilado auténtico detrás del buscador (`Ctrl+T` / `Ctrl+L`), Ajustes (`Ctrl+,`), popover de Shields, popover de Descargas e Historial (`Ctrl+Y`). Cero coste durante navegación normal.
- **Estética Zen refinada:** borde exterior fino de `1px`, barra URL más limpia con página activa, iconos de globo monocromo para IPs/webs sin favicon, **temas e iconos propios por Space** (9 temas + 9 iconos) y simulador **`LIVE PREVIEW`** actualizado en Ajustes (*Split View*, *Night Shade*, *Compact Floating URL Pill*).
- **Descargas integradas (`downloads.hpp`):** botón **`↓`** en el pie derecho de la sidebar con anillo de progreso circular y popover con progreso, abrir archivo, mostrar en carpeta y limpiar.
- **Audio / Mute (`ICoreWebView2_8`):** icono de altavoz interactivo en pestañas y favoritos cuando reproducen audio.
- **Night Shade por sitio:** CSS oscuro en Blood (`lumen_night_shade_css`) con `invert(0.92) hue-rotate(180deg)` y `background:#ffffff` (invierte páginas blancas a `#141414` preservando imágenes/vídeos/SVG/canvas).
- **Glance (Peek mejorado):** navegación `← → ↻` integrada y expansión a pestaña **conservando el controlador vivo** (sin recargar ni perder estado).
- **Más productividad:** **Zoom por dominio** (`Ctrl+=`/`-`/`0`, badge en URL), **Historial buscable (`Ctrl+Y`)**, **Compact Mode con URL flotante** (`Ctrl+S`), **mover pestaña a otro Space**, **duplicar**, **copiar URL**, rueda horizontal para cambiar Space, carpetas personalizadas en `PINNED`, drag-and-drop y `Ctrl+Shift+T`.
- **Limpieza de slop:** `−85 líneas / −2.7 KB` en Desktop y `−36 líneas / −1.2 KB` en Mobile (`0` warnings C++, `0` findings/dead en Blood).

### Mobile (`lumen-mobile.apk`, `636.9 KiB`)
- **Paridad total del adblocker:** **381 dominios** (`199` Standard + `182` Aggressive) + **19 tokens de ruta** + **347 B de CSS cosmético condicional** en `arm64-v8a` (Blood real) y shim `x86_64` para emulador.
- **`SyncBundle JSON v2` (PC ↔ Móvil):** Export/Import en *Site Settings* + campo **`PC LAN Sync URL`** con botón **`Pull`**.

## Benchmarks y verificación

- **Blood core:**
  - Desktop: `blood test --release` **`22/22`**, `6/6 × 128` propiedades, `0` lint/dead.
  - Mobile: `blood test --release` **`9/9`**, `2/2 × 128` propiedades, `0` lint/dead.
- **Speedometer 3.1 (mismo PC, ~`1055×750 @ 1.25×`):**
  - `Lumen v0.0.3` (`D2D + d3d11/RTX 3050`): **`27.9 ± 1.4`** (`844.1 MB` priv pico)
  - `Lumen v0.0.4` (`D2D + GaussianBlur + d3d11/RTX 3050`): **`27.0 ± 1.7`** (`887.3 MB` priv pico)
  - `Brave` (`Chrome 159.0`): `25.4 ± 1.4` (`1,158 MB` priv pico)
  - `Helium` (`Chrome 158.0`): `23.3 ± 1.3` (`1,167 MB` priv pico)
- **Desktop QA:** `smoke.py` **PASS** (`875px` scroll restore, hibernación 15s con `0` procesos web, 100 pestañas = `26.25 MiB` priv / `1` renderizador) y `glass_test.py` **PASS**.
- **Mobile QA (`oto10wh`):** **0 crashes**, `52` rastreadores bloqueados en `/dark`, `381 rules · 19 path tokens` visibles en menú y *Site Settings*.

## Compilación

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```
