# Lumen

Navegador de escritorio para Windows x64, hecho con Blood 0.0.26 y WebView2. Abre **Lumen.exe** y escribe una dirección o una búsqueda. Las búsquedas se envían a Google al confirmar. Las sugerencias se calculan localmente.

La compilación se probó en Windows 11 con WebView2 Runtime, las bibliotecas de ejecución de Visual C++ x64 y una CPU compatible con x86-64-v3. El ejecutable incluye el cargador de WebView2. No incorpora una distribución de Chromium. La interfaz está en inglés, como en la captura de referencia.

## Controles

| Acción | Teclado o ratón |
| --- | --- |
| Abrir en una pestaña nueva | Ctrl+T |
| Editar la dirección actual | Ctrl+L |
| Elegir sugerencia o cancelar | ↑, ↓, Enter, Esc |
| Cerrar pestaña | Ctrl+W, clic central o × al pasar el ratón |
| Avanzar o retroceder entre pestañas | Ctrl+Tab o Ctrl+Mayús+Tab |
| Ocultar o mostrar la barra lateral | Ctrl+S |
| Recargar o detener | Ctrl+R o botón de recarga |
| Hibernar o reactivar | Ctrl+H o clic en la pestaña para despertarla |
| Fijar o soltar | Clic derecho sobre la pestaña o chincheta al pasar el ratón |
| Añadir o quitar favorito | Ctrl+D. El clic derecho sobre un favorito lo elimina |
| Cambiar de Space | Ctrl+1 a Ctrl+9 o puntos de color inferiores |
| Crear o renombrar Space | Botón + inferior o engranaje y Rename space |
| Bloqueo e historial | Engranaje inferior izquierdo |

Puedes arrastrar la ventana desde un hueco de la barra lateral o desde el borde superior. El marco usa el material acrílico de Windows y responde al fondo del escritorio. Con el efecto desactivado o en alto contraste, el sistema puede mostrar un fondo sólido. La página mantiene su opacidad. La barra de comandos utiliza una miniatura temporal de 48 × 32 de la vista cuando está disponible y un fondo local difuminado en caso contrario.

## Memoria y sesión

Blood dirige la sesión, la resolución de direcciones, los atajos, las reglas de bloqueo y la asignación de la única vista. El adaptador Win32 en C++ usa una interfaz C para los mensajes, el dibujo nativo y WebView2. Esta versión incluye el adaptador de Windows. No incluye adaptadores para macOS ni Linux.

Cambiar de pestaña destruye el controlador anterior. Una pestaña inactiva conserva su URL, título, desplazamiento vertical y estado de fijado. Tras 15 segundos minimizado se libera también la vista activa. Al restaurar la ventana se recarga la página. La hibernación manual se conserva incluso tras reiniciar.

La recarga puede perder formularios sin enviar, reproducción, historial de atrás y adelante y estado de JavaScript. El desplazamiento se intenta restaurar en el documento principal. Puede variar en aplicaciones con scroll interno o contenido que tarda en cargar. Durante la captura del desplazamiento hay un límite de espera de 180 ms.

El perfil se guarda en `%LOCALAPPDATA%\Lumen`. `session.json` contiene las pestañas, hasta 9 Spaces, 8 favoritos y las 48 direcciones recientes en texto plano. La escritura es atómica y se agrupa durante 650 ms. Los Spaces comparten el perfil de WebView2 y las cookies. Limpiar el historial de sugerencias solo borra la lista reciente de Lumen. El bloqueo básico filtra solicitudes secundarias de nueve dominios y sus subdominios. Los documentos principales están exentos.

## Compilación desde las fuentes

Instala [Blood 0.0.26](https://github.com/anomalyco/blood/releases/tag/v0.0.26) siguiendo la [guía de Windows](https://github.com/anomalyco/blood/blob/v0.0.26/docs/windows-bootstrap.md). En el equipo de desarrollo ya están instalados Blood y las herramientas. Para una copia nueva usa Python 3.11 o posterior y ejecuta estos comandos desde la carpeta del código.

```powershell
python bootstrap.py
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

El primer comando prepara LLVM, cabeceras, SDK de Windows, bibliotecas MSVC y WebView2 en `../.tools` y verifica cada archivo con SHA-256. El segundo compila el adaptador, ejecuta check, test y lint y genera el ejecutable. Las herramientas de compilación quedan fuera del paquete de ejecución.

## Verificación

En una sesión de PowerShell que admita scripts locales, después de compilar, carga el entorno y ejecuta las pruebas.

```powershell
. .\env.ps1
blood check
blood test
blood test --release --engine native
blood test --release --engine native --seeds 128
blood lint --dead
blood bench --samples 9
blood profile lumen.profile_session --alloc --heap-live
```

Las pruebas de escritorio requieren un escritorio interactivo desbloqueado, Lumen cerrado y el foco en la ventana de prueba. Utilizan perfiles temporales y un servidor de prueba en 127.0.0.1. La segunda compara píxeles sobre dos fondos con transparencias activadas. Guarda las capturas en `qa`.

```powershell
python -m pip install psutil Pillow
$env:LUMEN_LONG_TEST = '1'
python smoke.py
python glass_test.py
```

## Resultados en este equipo

El ejecutable ocupa 636 416 bytes. La ventana inicial respondió en 57 ms en la última prueba larga. La medición incluye crear el proceso y esperar a que la ventana sea visible y atienda un mensaje. La carga de red y la puesta en marcha de WebView2 ocurren después, al abrir una dirección.

| Escenario | Privada de Lumen | Residente de Lumen | Privada de procesos web |
| --- | ---: | ---: | ---: |
| Ventana inicial | 5,59 MiB | 18,50 MiB | 0 MiB |
| Una página local | 6,98 MiB | 27,68 MiB | 127,01 MiB |
| Dos pestañas tras un cambio | 7,07 MiB | 27,86 MiB | 168,78 MiB |
| Hibernación manual | 8,36 MiB | 29,13 MiB | 0 MiB |
| Restauración de 100 pestañas | 6,96 MiB | 26,79 MiB | 131,07 MiB |

Son muestras puntuales de psutil. La memoria privada y la residente se solapan. WebView2 usó seis procesos con una sola página local activa, de los cuales uno era el renderizador. En sitios con otros orígenes, vídeo o marcos internos, el motor puede usar más procesos y memoria.

Pasaron las nueve pruebas de Blood y las seis propiedades con 128 semillas por propiedad. La prueba de escritorio confirmó desde el propio documento la recuperación de 875 píxeles de desplazamiento tras cambiar de pestaña y reabrir el programa. También verificó la liberación de los procesos web al hibernar.

En nueve muestras de `blood bench`, la mediana al deserializar y validar una sesión de 100 pestañas fue 20,88 µs. La transición de selección y asignación del modelo midió 3,73 ns sin dibujar ni cargar la web. El test de presupuesto limita esta operación a cero asignaciones y cero copias de buffers de Blood. En Windows, el perfilador de Blood 0.0.26 solo da información estática de asignaciones. Los datos de memoria de la tabla proceden de los procesos reales.

Los avisos de Blood y WebView2 se incluyen en `licenses`.
