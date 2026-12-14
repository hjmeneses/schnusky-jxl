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

/*
 * Decodificación con libjxl, sin dependencias de libobs (las pruebas lo usan solo).
 *
 * Siempre se pide a libjxl la salida en Rec.709 lineal en float: el gestor de color (skcms)
 * convierte desde lo que traiga el archivo (XYB, sRGB, Display P3, Rec.2020 PQ/HLG, ICC...).
 * Después se escala (HDR → scRGB), se premultiplica el alfa en lineal y se pasa a binary16.
 */

#include "jxl-decode.h"

#include <jxl/cms.h>
#include <jxl/decode.h>
#include <jxl/thread_parallel_runner.h>
#include <jxl/version.h>

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define SJXL_STR2(x) #x
#define SJXL_STR(x) SJXL_STR2(x)

/* Lado máximo: las texturas de D3D11/OpenGL llegan a 16384. */
#define SJXL_MAX_SIDE 16384u

static void set_err(char *err, size_t err_size, const char *fmt, ...)
{
	if (!err || !err_size)
		return;
	va_list args;
	va_start(args, fmt);
	vsnprintf(err, err_size, fmt, args);
	va_end(args);
}

const char *sjxl_library_version(void)
{
	return SJXL_STR(JPEGXL_MAJOR_VERSION) "." SJXL_STR(JPEGXL_MINOR_VERSION) "." SJXL_STR(JPEGXL_PATCH_VERSION);
}

uint16_t sjxl_half_from_float(float f)
{
	uint32_t x;
	memcpy(&x, &f, sizeof(x));
	const uint32_t sign = (x >> 16) & 0x8000u;
	const uint32_t abs = x & 0x7fffffffu;

	if (abs >= 0x7f800000u) /* inf o NaN: NaN → 0, inf → máximo finito */
		return (uint16_t)(abs > 0x7f800000u ? 0 : (sign | 0x7bffu));
	if (abs >= 0x477ff000u) /* ≥ 65520: se redondearía a inf → máximo finito */
		return (uint16_t)(sign | 0x7bffu);
	if (abs < 0x33000000u) /* < 2^-25: cero */
		return (uint16_t)sign;

	uint32_t exp = abs >> 23;
	uint32_t mant = abs & 0x7fffffu;
	if (exp < 113) {
		/* subnormal en half */
		mant |= 0x800000u;
		const uint32_t shift = 126 - exp; /* 14..24 */
		uint32_t h = mant >> shift;
		const uint32_t rem = mant & ((1u << shift) - 1);
		const uint32_t half_point = 1u << (shift - 1);
		if (rem > half_point || (rem == half_point && (h & 1u)))
			h++;
		return (uint16_t)(sign | h);
	}
	uint32_t h = ((exp - 112) << 10) | (mant >> 13);
	const uint32_t rem = mant & 0x1fffu;
	if (rem > 0x1000u || (rem == 0x1000u && (h & 1u)))
		h++; /* puede subir el exponente; el límite de arriba evita llegar a inf */
	return (uint16_t)(sign | h);
}

float sjxl_float_from_half(uint16_t h)
{
	const uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
	uint32_t exp = (h >> 10) & 0x1fu;
	uint32_t mant = h & 0x3ffu;
	uint32_t x;
	if (exp == 0) {
		if (mant == 0) {
			x = sign;
		} else {
			exp = 113;
			while (!(mant & 0x400u)) {
				mant <<= 1;
				exp--;
			}
			mant &= 0x3ffu;
			x = sign | (exp << 23) | (mant << 13);
		}
	} else if (exp == 31) {
		x = sign | 0x7f800000u | (mant << 13);
	} else {
		x = sign | ((exp + 112) << 23) | (mant << 13);
	}
	float f;
	memcpy(&f, &x, sizeof(f));
	return f;
}

void sjxl_image_free(struct sjxl_image *img)
{
	if (!img)
		return;
	free(img->pixels);
	memset(img, 0, sizeof(*img));
}

static uint8_t *read_whole_file(const char *path, size_t *size, char *err, size_t err_size)
{
	FILE *f = NULL;
#ifdef _WIN32
	/* Las rutas de OBS son UTF-8 */
	wchar_t wpath[4096];
	if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, (int)(sizeof(wpath) / sizeof(wpath[0])))) {
		set_err(err, err_size, "ruta inválida");
		return NULL;
	}
	f = _wfopen(wpath, L"rb");
#else
	f = fopen(path, "rb");
#endif
	if (!f) {
		set_err(err, err_size, "no se pudo abrir el archivo");
		return NULL;
	}

	uint8_t *data = NULL;
	size_t cap = 0, len = 0;
	for (;;) {
		if (len == cap) {
			size_t new_cap = cap ? cap * 2 : (size_t)1 << 20;
			uint8_t *tmp = realloc(data, new_cap);
			if (!tmp) {
				free(data);
				fclose(f);
				set_err(err, err_size, "sin memoria");
				return NULL;
			}
			data = tmp;
			cap = new_cap;
		}
		size_t n = fread(data + len, 1, cap - len, f);
		len += n;
		if (n == 0)
			break;
	}
	const bool failed = ferror(f) != 0;
	fclose(f);
	if (failed || len == 0) {
		free(data);
		set_err(err, err_size, failed ? "error al leer el archivo" : "el archivo está vacío");
		return NULL;
	}
	*size = len;
	return data;
}

bool sjxl_decode_file(const char *path, struct sjxl_image *out, char *err, size_t err_size)
{
	size_t size = 0;
	uint8_t *data = read_whole_file(path, &size, err, err_size);
	if (!data)
		return false;
	const bool ok = sjxl_decode_memory(data, size, out, err, err_size);
	free(data);
	return ok;
}

/*
 * Escala de la salida lineal a la de OBS.
 *
 * libjxl entrega la salida lineal con 1.0 = intensity_target nits (para PQ, intensity_target es
 * 10000 si el archivo no dice otra cosa; para HLG, el pico de la pantalla de referencia). scRGB
 * de OBS usa 1.0 = 80 nits, así que el factor es intensity_target / 80. En SDR, 1.0 ya es el
 * blanco de referencia y no se escala.
 */
static float output_scale(bool hdr, float intensity_target)
{
	if (!hdr)
		return 1.0f;
	if (!(intensity_target > 0.0f))
		intensity_target = 10000.0f;
	return intensity_target / 80.0f;
}

bool sjxl_decode_memory(const uint8_t *data, size_t size, struct sjxl_image *out, char *err, size_t err_size)
{
	memset(out, 0, sizeof(*out));

	JxlSignature sig = JxlSignatureCheck(data, size);
	if (sig != JXL_SIG_CODESTREAM && sig != JXL_SIG_CONTAINER) {
		set_err(err, err_size, "no es un archivo JPEG XL");
		return false;
	}

	JxlDecoder *dec = JxlDecoderCreate(NULL);
	void *runner = JxlThreadParallelRunnerCreate(NULL, JxlThreadParallelRunnerDefaultNumWorkerThreads());
	float *buf = NULL;
	bool ok = false;

	if (!dec || !runner) {
		set_err(err, err_size, "no se pudo crear el decodificador");
		goto done;
	}
	if (JxlDecoderSubscribeEvents(dec, JXL_DEC_BASIC_INFO | JXL_DEC_COLOR_ENCODING | JXL_DEC_FULL_IMAGE) !=
		    JXL_DEC_SUCCESS ||
	    JxlDecoderSetParallelRunner(dec, JxlThreadParallelRunner, runner) != JXL_DEC_SUCCESS ||
	    JxlDecoderSetCms(dec, *JxlGetDefaultCms()) != JXL_DEC_SUCCESS) {
		set_err(err, err_size, "no se pudo configurar el decodificador");
		goto done;
	}
	/* Sin esto libjxl ya aplica la orientación EXIF/JXL; se deja así a propósito. */
	JxlDecoderSetInput(dec, data, size);
	JxlDecoderCloseInput(dec);

	JxlBasicInfo info;
	memset(&info, 0, sizeof(info));
	const JxlPixelFormat format = {4, JXL_TYPE_FLOAT, JXL_NATIVE_ENDIAN, 0};
	size_t buf_size = 0;

	for (;;) {
		JxlDecoderStatus st = JxlDecoderProcessInput(dec);
		if (st == JXL_DEC_ERROR) {
			set_err(err, err_size, "el archivo está dañado o usa algo que libjxl no soporta");
			goto done;
		} else if (st == JXL_DEC_NEED_MORE_INPUT) {
			set_err(err, err_size, "el archivo está incompleto");
			goto done;
		} else if (st == JXL_DEC_BASIC_INFO) {
			if (JxlDecoderGetBasicInfo(dec, &info) != JXL_DEC_SUCCESS) {
				set_err(err, err_size, "no se pudo leer la cabecera");
				goto done;
			}
			if (info.xsize == 0 || info.ysize == 0 || info.xsize > SJXL_MAX_SIDE ||
			    info.ysize > SJXL_MAX_SIDE) {
				set_err(err, err_size, "tamaño no soportado: %ux%u (máximo %u por lado)", info.xsize,
					info.ysize, SJXL_MAX_SIDE);
				goto done;
			}
			out->width = info.xsize;
			out->height = info.ysize;
			out->bits_per_sample = info.bits_per_sample;
			out->has_alpha = info.alpha_bits > 0;
			out->animated = info.have_animation != 0;
			out->intensity_target = info.intensity_target;
		} else if (st == JXL_DEC_COLOR_ENCODING) {
			JxlColorEncoding orig;
			if (JxlDecoderGetColorAsEncodedProfile(dec, JXL_COLOR_PROFILE_TARGET_ORIGINAL, &orig) ==
			    JXL_DEC_SUCCESS) {
				if (orig.transfer_function == JXL_TRANSFER_FUNCTION_PQ)
					out->transfer = SJXL_TRANSFER_PQ;
				else if (orig.transfer_function == JXL_TRANSFER_FUNCTION_HLG)
					out->transfer = SJXL_TRANSFER_HLG;
			} else {
				out->icc_only = true;
			}
			out->hdr = out->transfer != SJXL_TRANSFER_SDR;

			JxlColorEncoding want;
			memset(&want, 0, sizeof(want));
			want.color_space = info.num_color_channels == 1 ? JXL_COLOR_SPACE_GRAY : JXL_COLOR_SPACE_RGB;
			want.white_point = JXL_WHITE_POINT_D65;
			want.primaries = JXL_PRIMARIES_SRGB;
			want.transfer_function = JXL_TRANSFER_FUNCTION_LINEAR;
			want.rendering_intent = JXL_RENDERING_INTENT_RELATIVE;
			if (JxlDecoderSetOutputColorProfile(dec, &want, NULL, 0) != JXL_DEC_SUCCESS) {
				set_err(err, err_size, "no se pudo convertir el color de la imagen");
				goto done;
			}
		} else if (st == JXL_DEC_NEED_IMAGE_OUT_BUFFER) {
			if (JxlDecoderImageOutBufferSize(dec, &format, &buf_size) != JXL_DEC_SUCCESS ||
			    buf_size != (size_t)info.xsize * info.ysize * 4 * sizeof(float)) {
				set_err(err, err_size, "tamaño de salida inesperado");
				goto done;
			}
			buf = malloc(buf_size);
			if (!buf) {
				set_err(err, err_size, "sin memoria para %ux%u", info.xsize, info.ysize);
				goto done;
			}
			if (JxlDecoderSetImageOutBuffer(dec, &format, buf, buf_size) != JXL_DEC_SUCCESS) {
				set_err(err, err_size, "no se pudo preparar la salida");
				goto done;
			}
		} else if (st == JXL_DEC_FULL_IMAGE) {
			break; /* primer cuadro: suficiente (las animaciones se muestran fijas) */
		} else if (st == JXL_DEC_SUCCESS) {
			break;
		}
	}

	if (!buf) {
		set_err(err, err_size, "el archivo no tiene imagen");
		goto done;
	}

	const size_t count = (size_t)out->width * out->height;
	out->pixels = malloc(count * 4 * sizeof(uint16_t));
	if (!out->pixels) {
		set_err(err, err_size, "sin memoria para %ux%u", out->width, out->height);
		goto done;
	}

	const float scale = output_scale(out->hdr, info.intensity_target);
	const bool premultiply = out->has_alpha && !info.alpha_premultiplied;
	float peak = 0.0f;
	for (size_t i = 0; i < count; i++) {
		const float *s = buf + i * 4;
		uint16_t *d = out->pixels + i * 4;
		float a = s[3];
		if (!out->has_alpha)
			a = 1.0f;
		a = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
		const float m = premultiply ? scale * a : scale;
		const float r = s[0] * m, g = s[1] * m, b = s[2] * m;
		const float mx = fmaxf(r, fmaxf(g, b));
		if (mx > peak)
			peak = mx;
		d[0] = sjxl_half_from_float(r);
		d[1] = sjxl_half_from_float(g);
		d[2] = sjxl_half_from_float(b);
		d[3] = sjxl_half_from_float(a);
	}
	out->peak_nits = out->hdr ? peak * 80.0f : 0.0f;
	ok = true;

done:
	free(buf);
	if (runner)
		JxlThreadParallelRunnerDestroy(runner);
	if (dec)
		JxlDecoderDestroy(dec);
	if (!ok) {
		free(out->pixels);
		out->pixels = NULL;
	}
	return ok;
}
