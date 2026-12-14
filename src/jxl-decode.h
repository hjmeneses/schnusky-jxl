/*
Schnusky JXL
Copyright (C) 2026 hjmeneses

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Cómo venía codificado el color del archivo. */
enum sjxl_transfer {
	SJXL_TRANSFER_SDR = 0, /* sRGB, gamma, lineal SDR, perfil ICC... */
	SJXL_TRANSFER_PQ = 1,  /* HDR10 / SMPTE ST 2084 */
	SJXL_TRANSFER_HLG = 2, /* HDR HLG / ARIB STD-B67 */
};

/*
 * Imagen lista para subir a OBS como GS_RGBA16F: RGBA en medias precisiones (IEEE 754 binary16),
 * primarios Rec.709/sRGB, valores LINEALES y alfa premultiplicado.
 *
 * - SDR: 1.0 = blanco de referencia (espacio GS_CS_SRGB_16F de OBS).
 * - HDR: 1.0 = 80 nits, como scRGB (espacio GS_CS_709_SCRGB de OBS, el mismo que usa OBS
 *   para los .jxr HDR). Los colores fuera de sRGB quedan como valores negativos o > 1.
 */
struct sjxl_image {
	uint16_t *pixels; /* width * height * 4 halfs, filas sin relleno */
	uint32_t width;
	uint32_t height;
	bool hdr;
	enum sjxl_transfer transfer;
	float intensity_target; /* nits del valor máximo, según el archivo */
	uint32_t bits_per_sample;
	bool has_alpha;
	bool animated;   /* solo se decodifica el primer cuadro */
	bool icc_only;   /* color descrito solo con perfil ICC (no se puede saber si es HDR) */
	float peak_nits; /* brillo máximo real de la imagen decodificada (HDR) */
};

/* Decodifica un archivo .jxl. Devuelve false y escribe el motivo en err (si no es NULL). */
bool sjxl_decode_file(const char *path, struct sjxl_image *out, char *err, size_t err_size);

/* Igual, desde memoria. */
bool sjxl_decode_memory(const uint8_t *data, size_t size, struct sjxl_image *out, char *err, size_t err_size);

void sjxl_image_free(struct sjxl_image *img);

/* "0.13.0" */
const char *sjxl_library_version(void);

/* Conversión de float a binary16 (redondeo al par más cercano; satura a ±65504). */
uint16_t sjxl_half_from_float(float f);
float sjxl_float_from_half(uint16_t h);

#ifdef __cplusplus
}
#endif
