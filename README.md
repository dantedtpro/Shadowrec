# GD ShadowRec (Beta v1)

**GD ShadowRec** es un grabador de pantalla y **Replay Buffer estilo OBS** integrado nativamente en **Geometry Dash** (Windows / Geode SDK `v6.1.0` / GD `2.2091`). Diseñado para ofrecer el menor consumo posible de RAM, CPU y FPS, sin modificar el gameplay y con automatización inteligente para tus runs.

---

## Instalación de FFmpeg (Automática en 1 clic o Manual)

Al abrir **ShadowRec Studio** por primera vez, si no tenés `ffmpeg.exe` instalado, el mod te ofrece **descargarlo e instalarlo automáticamente en 1 clic** dentro de su propia carpeta (sin salir de Geometry Dash).

### Instalación manual (opcional)

GD ShadowRec utiliza `ffmpeg.exe` para codificar tus videos con aceleración por GPU (NVIDIA, AMD o Intel) o CPU.

1. **Descarga directa recomendada (Windows 64-bit - gyan.dev Essentials):**
   👉 **[Descargar ffmpeg-release-essentials.zip](https://www.gyan.dev/ffmpeg/builds/ffmpeg-release-essentials.zip)**
2. **Página oficial de descargas (alternativa):**
   👉 **[https://www.gyan.dev/ffmpeg/builds/](https://www.gyan.dev/ffmpeg/builds/)** | **[https://ffmpeg.org/download.html](https://ffmpeg.org/download.html)**

### Cómo instalar FFmpeg en 30 segundos
1. Descomprimí el archivo `.zip` que descargaste.
2. Entrá a la carpeta `bin` y copiá `ffmpeg.exe` en una carpeta fija (por ejemplo `C:\ffmpeg\ffmpeg.exe`).
3. Abrí Geometry Dash → **ShadowRec Studio** → **Ajustes** → **Hotkeys & Paths** → **Path to ffmpeg.exe** y seleccioná tu `ffmpeg.exe` (o dejalo como `ffmpeg.exe` si ya está en el `PATH` de Windows).

---

## Características Principales

### Rendimiento al Máximo (Nivel OBS)
* **Pipeline 100% GPU NV12 sin `swscale` (BT.709):** Convierte RGB a NV12, voltea (`vflip`) y escala directamente en tu GPU, y entrega el formato `nv12` nativo directo a NVENC/AMF/QSV sin reconversión en CPU.
* **PBOs con Mapeo Persistente + Fences sin bloqueo (`GL_ARB_buffer_storage`):** Captura asíncrona de **30 a 240 FPS** con **0 `memcpy` en el hilo principal de GD** y sin frenar los FPS (con fallback automático para GPUs antiguas).
* **Detección automática de GPU (`Auto (GPU)`):** Detecta y verifica tu placa al abrir el juego para usar **NVENC (NVIDIA)**, **AMF (AMD)** o **QSV (Intel)**, con fallback automático a **CPU (`libx264`)** si los drivers no soportan codificación por hardware.
* **Calidad Constante (`CQP / CRF`) por defecto:** Reduce el peso de los videos y el consumo de RAM del Replay Buffer entre un **40% y 65%** (~35–55 MB para 45s en 1080p60).
* **Prioridad inteligente y pausa al minimizar:** FFmpeg corre con prioridad baja (`BELOW_NORMAL`) para que GD siempre tenga prioridad total de CPU, y pausa video + audio sincronizados al minimizar el juego.

### Comodidad pensada para Geometry Dash
* **Replay Buffer en RAM Zero-Copy (estilo OBS):** Pool de bloques reciclables (`shared_ptr`) que mantiene los últimos *X* segundos (10s a 300s) comprimidos en RAM con **0 fragmentación**, **0 picos de RAM al guardar** y **0 escrituras en disco** hasta que guardás el clip.
* **Auto-guardado inteligente:** Guarda automáticamente tus **100%**, **New Best**, runs desde **StartPos** (etiquetados como `42-100%`) o al salir del nivel, con fechas legibles (`Nivel_100%_2026-12-11_02-30-00.mp4`).
* **Whitelist por nivel:** Botón `REC: ON / OFF` directamente en la pantalla de cada nivel.
* **Mixer de Audio en vivo (2 Pistas o 1 Pista):** Captura limpia del audio de GD (FMOD) + Micrófono (`miniaudio` 48 kHz) con volúmenes hasta **500%**, **Noise Gate suave estilo OBS** (250 ms hold + fade), protección anti-cuelgue sin micrófono, botón de **Mute rápido** y selector de dispositivo en vivo.
* **Studio bilingüe (Español / English) con Guía integrada:** Botón **Guía** con tutorial paso a paso scrolleable dentro del juego, accesos rápidos para Resolución, FPS, segundos de RAM, Encoder, Calidad, 2/1 Pistas, Práctica, Icono `REC`, botón **Abrir Clips**, atajos personalizables y botón **Recom.** para restaurar los valores óptimos en 1 clic.

---

## Requirements (English)
* **Geometry Dash** `2.2091` (Windows) with **Geode** `v6.1.0` and `geode.node-ids` (`>=v1.13.0`).
* **FFmpeg (`ffmpeg.exe`)**: Download from **[gyan.dev Essentials (Direct ZIP)](https://www.gyan.dev/ffmpeg/builds/ffmpeg-release-essentials.zip)** or **[ffmpeg.org](https://ffmpeg.org/download.html)** and set its path in the mod settings.
