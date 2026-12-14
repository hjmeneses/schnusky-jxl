# Schnusky JXL for OBS

**SchnuskySoft — Independent Software Lab**

[Español](#español) · [English](#english)

---

## Español

Fuente de imagen **JPEG XL** (`.jxl`) para OBS Studio, con **HDR** desde el principio. La fuente de imagen de OBS no abre `.jxl`: su FFmpeg no trae decodificador de JPEG XL.

![Tres fuentes JPEG XL en un canvas SDR de OBS: una carta HDR PQ (rampa de 0 a 1000 nits, barras de color Rec.2020 y parches de 100 a 4000 nits) bajada con el tonemap de OBS, una foto de una calle y un círculo con degradado de transparencia encima](images/scene-sdr.png)

- **HDR PQ y HLG**: se muestran como HDR en un canvas HDR, con el mismo manejo que OBS da a los `.jxr` HDR (scRGB, 1.0 = 80 nits). En un canvas SDR, OBS los baja con su tonemap según el *nivel de blanco SDR* de **Configuración → Avanzado**.
- **Gama amplia**: Display P3, Rec.2020 y perfiles ICC se convierten con el gestor de color de libjxl. En un canvas HDR se conservan los colores fuera de sRGB.
- **8, 16 y 32 bits**, con o sin **transparencia**: el alfa se premultiplica en lineal, sin bordes oscuros.
- La imagen se decodifica en segundo plano, así que OBS no se traba con fotos grandes, y se **recarga sola** si el archivo cambia.
- Las imágenes animadas se muestran fijas, con el primer cuadro.

**Estado:** versión 0.1.1, compilada para OBS 33 y probada en Windows. Los paquetes de macOS y Ubuntu salen del mismo código, sin pruebas en esas plataformas.

### Uso

**Fuentes → + → Imagen JPEG XL** y elige el archivo. Las propiedades muestran el tamaño, los bits, si es SDR o HDR (PQ/HLG) y el pico en nits.

<img src="images/properties.png" alt="Propiedades de la fuente con la carta HDR: archivo, casilla para descargar la imagen cuando no se muestra y la línea 1920 × 1080 · 16 bits · HDR PQ · pico 5968 nits" width="560">

Para ver el HDR como HDR: **Configuración → Avanzado → Video → Formato de color** P010 o P216 y **Espacio de color** Rec. 2100 (PQ o HLG). Con el canvas en sRGB / Rec. 709 la imagen se ve con tonemap.

### Instalación

Descarga el paquete de tu sistema desde [**Releases**](https://github.com/hjmeneses/schnusky-jxl/releases/latest).

### Licencias

- El plugin: GPL-2.0 o posterior (`LICENSE`).
- Incluye, enlazados dentro del plugin: [libjxl](https://github.com/libjxl/libjxl) 0.13.0 (BSD-3-Clause, con su concesión de patentes), [Highway](https://github.com/google/highway) (BSD-3-Clause), [Brotli](https://github.com/google/brotli) (MIT) y [skcms](https://skia.googlesource.com/skcms) (BSD-3-Clause). Sus licencias se instalan con el plugin en `data/THIRD-PARTY-NOTICES.txt`.

### Compilación

Como cualquier plugin de la [plantilla de OBS](https://github.com/obsproject/obs-plugintemplate). libjxl y sus dependencias se bajan al configurar, con SHA-256 fijo (`cmake/libjxl.cmake`); no hacen falta submódulos ni paquetes del sistema. Las pruebas del decodificador están en [`TESTING.md`](TESTING.md).

### Uso de IA

Escrito con ayuda de Claude (Anthropic).

---

## English

A **JPEG XL** (`.jxl`) image source for OBS Studio, with **HDR** from day one. OBS's own image source can't open `.jxl`: its FFmpeg has no JPEG XL decoder.

![Three JPEG XL sources on an SDR OBS canvas: an HDR PQ chart (0 to 1000 nit ramp, Rec.2020 color bars and patches from 100 to 4000 nits) tone-mapped by OBS, a street photo, and a circle with a transparency gradient on top](images/scene-sdr.png)

- **HDR PQ and HLG**: shown as HDR on an HDR canvas, handled the same way OBS handles HDR `.jxr` files (scRGB, 1.0 = 80 nits). On an SDR canvas, OBS tone-maps them using the *SDR white level* in **Settings → Advanced**.
- **Wide gamut**: Display P3, Rec.2020 and ICC profiles are converted with libjxl's color management. Colors outside sRGB survive on an HDR canvas.
- **8, 16 and 32 bits**, with or without **transparency**: alpha is premultiplied in linear light, so there are no dark fringes.
- Images decode in the background, so large photos don't stall OBS, and they **reload** when the file changes.
- Animated images are shown still, using the first frame.

**Status:** version 0.1.1, built for OBS 33 and tested on Windows. The macOS and Ubuntu packages come from the same code and haven't been tested on those platforms.

### Usage

**Sources → + → JPEG XL Image** and pick the file. The properties show the size, bit depth, SDR or HDR (PQ/HLG) and the peak in nits.

<img src="images/properties.png" alt="The source properties with the HDR chart: the file, the unload-when-hidden checkbox and the line 1920 × 1080 · 16 bits · HDR PQ · peak 5968 nits (the dialog is in Spanish)" width="560">

To see HDR as HDR: **Settings → Advanced → Video → Color Format** P010 or P216 and **Color Space** Rec. 2100 (PQ or HLG). With an sRGB / Rec. 709 canvas the image is tone-mapped.

### Installation

Download the package for your system from [**Releases**](https://github.com/hjmeneses/schnusky-jxl/releases/latest).

### Licenses

- The plugin: GPL-2.0 or later (`LICENSE`).
- Statically linked into the plugin: [libjxl](https://github.com/libjxl/libjxl) 0.13.0 (BSD-3-Clause, with its patent grant), [Highway](https://github.com/google/highway) (BSD-3-Clause), [Brotli](https://github.com/google/brotli) (MIT) and [skcms](https://skia.googlesource.com/skcms) (BSD-3-Clause). Their licenses are installed with the plugin in `data/THIRD-PARTY-NOTICES.txt`.

### Building

Like any plugin from the [OBS plugin template](https://github.com/obsproject/obs-plugintemplate). libjxl and its dependencies are downloaded at configure time with pinned SHA-256 hashes (`cmake/libjxl.cmake`); no submodules or system packages needed. Decoder tests are described in [`TESTING.md`](TESTING.md).

### AI use

Written with help from Claude (Anthropic).
