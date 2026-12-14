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
 * Fuente "Imagen JPEG XL".
 *
 * La imagen se decodifica en un hilo propio de la fuente (gana el último pedido) y la textura
 * se crea en video_tick. La textura es siempre GS_RGBA16F lineal con alfa premultiplicado; la
 * fuente declara su espacio de color y libobs hace la conversión al del canvas:
 *   - SDR → GS_CS_SRGB_16F (1.0 = blanco SDR)
 *   - HDR (PQ/HLG) → GS_CS_709_SCRGB (1.0 = 80 nits), como los .jxr HDR de la fuente de imagen.
 * En un canvas SDR, libobs baja el HDR con su tonemap usando el "nivel de blanco SDR" de
 * Configuración → Avanzado; en un canvas HDR se muestra tal cual.
 */

#include "jxl-decode.h"

#include <obs-module.h>
#include <plugin-support.h>
#include <util/platform.h>
#include <util/threading.h>

#include <sys/stat.h>

#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

namespace {

constexpr const char *S_FILE = "file";
constexpr const char *S_UNLOAD = "unload";
constexpr const char *S_INFO = "info";
constexpr float CHECK_INTERVAL = 1.0f; /* segundos entre revisiones del archivo */

const char *T(const char *key)
{
	return obs_module_text(key);
}

/* Firma del archivo para detectar cambios: fecha y tamaño. Solo la fecha no basta: una copia
 * que conserva la fecha del original (Explorador, Copy-Item) no se notaría. -1 = no existe. */
int64_t file_mtime(const std::string &path)
{
	if (path.empty())
		return -1;
	struct stat st;
	if (os_stat(path.c_str(), &st) != 0)
		return -1;
	return ((int64_t)st.st_mtime * 1000003) ^ (int64_t)st.st_size;
}

struct decode_result {
	uint64_t gen = 0;
	bool ok = false;
	sjxl_image img = {};
	std::string error;
};

struct jxl_source {
	obs_source_t *source = nullptr;

	/* configuración: la escribe update (interfaz), se lee bajo m */
	std::string file;
	bool unload_when_hidden = false;

	/* hilo de decodificación */
	std::thread worker;
	std::mutex m;
	std::condition_variable cv;
	bool stop = false;
	uint64_t requested_gen = 0; /* último pedido */
	std::string requested_file;
	bool has_request = false;
	bool has_result = false;
	decode_result result;

	/* estado de video (hilo de gráficos) */
	gs_texture_t *texture = nullptr;
	uint32_t cx = 0, cy = 0;
	bool hdr = false;
	int64_t loaded_mtime = -1;
	int64_t pending_mtime = INT64_MIN; /* update → tick, bajo m */
	float check_timer = 0.0f;
	bool showing = false;

	/* texto de las propiedades (cualquier hilo, bajo m) */
	std::string info;

	explicit jxl_source(obs_source_t *src) : source(src)
	{
		worker = std::thread([this] { loop(); });
	}

	~jxl_source()
	{
		{
			std::lock_guard<std::mutex> l(m);
			stop = true;
		}
		cv.notify_all();
		if (worker.joinable())
			worker.join();
		if (has_result)
			sjxl_image_free(&result.img);
		if (texture) {
			obs_enter_graphics();
			gs_texture_destroy(texture);
			obs_leave_graphics();
		}
	}

	void loop()
	{
		os_set_thread_name("schnusky-jxl-decode");
		for (;;) {
			std::string path;
			uint64_t gen;
			{
				std::unique_lock<std::mutex> l(m);
				cv.wait(l, [this] { return stop || has_request; });
				if (stop)
					return;
				path = requested_file;
				gen = requested_gen;
				has_request = false;
			}

			decode_result r;
			r.gen = gen;
			char err[256] = "";
			const uint64_t t0 = os_gettime_ns();
			r.ok = sjxl_decode_file(path.c_str(), &r.img, err, sizeof(err));
			if (r.ok) {
				obs_log(LOG_INFO, "'%s': %ux%u, %s%s, %.0f ms", path.c_str(), r.img.width, r.img.height,
					r.img.transfer == SJXL_TRANSFER_PQ    ? "HDR PQ"
					: r.img.transfer == SJXL_TRANSFER_HLG ? "HDR HLG"
									      : "SDR",
					r.img.animated ? " (animada: primer cuadro)" : "",
					(double)(os_gettime_ns() - t0) / 1e6);
			} else {
				r.error = err;
				obs_log(LOG_WARNING, "'%s': %s", path.c_str(), err);
			}

			std::lock_guard<std::mutex> l(m);
			if (gen != requested_gen || stop) {
				sjxl_image_free(&r.img); /* llegó otro pedido mientras tanto */
				continue;
			}
			if (has_result)
				sjxl_image_free(&result.img);
			result = r;
			has_result = true;
		}
	}

	/* Pide decodificar el archivo actual. Sin archivo, deja un resultado vacío que tick usa
	 * para quitar la textura: la textura solo cambia en el hilo de gráficos. */
	void request_load()
	{
		std::lock_guard<std::mutex> l(m);
		requested_gen++;
		if (has_result) {
			sjxl_image_free(&result.img);
			has_result = false;
		}
		if (file.empty()) {
			has_request = false;
			result = decode_result();
			result.gen = requested_gen;
			has_result = true;
			info.clear();
			return;
		}
		requested_file = file;
		has_request = true;
		info = T("Info.Loading");
		cv.notify_one();
	}

	std::string current_file()
	{
		std::lock_guard<std::mutex> l(m);
		return file;
	}

	void free_texture()
	{
		if (!texture)
			return;
		obs_enter_graphics();
		gs_texture_destroy(texture);
		obs_leave_graphics();
		texture = nullptr;
	}

	/* Hilo de la interfaz. Como la fuente de imagen de OBS, recarga en cada cambio. */
	void update(obs_data_t *settings)
	{
		const char *f = obs_data_get_string(settings, S_FILE);
		const bool unload = obs_data_get_bool(settings, S_UNLOAD);
		std::string path = f ? f : "";
		{
			std::lock_guard<std::mutex> l(m);
			file = path;
			unload_when_hidden = unload;
			pending_mtime = file_mtime(path);
		}
		if (!unload || obs_source_showing(source) || path.empty())
			request_load();
	}

	void tick(float seconds)
	{
		take_result();

		std::string path;
		bool unload;
		{
			std::lock_guard<std::mutex> l(m);
			path = file;
			unload = unload_when_hidden;
			if (pending_mtime != INT64_MIN) {
				loaded_mtime = pending_mtime;
				pending_mtime = INT64_MIN;
			}
		}
		if (path.empty() || (unload && !showing))
			return;
		check_timer += seconds;
		if (check_timer < CHECK_INTERVAL)
			return;
		check_timer = 0.0f;
		const int64_t mt = file_mtime(path);
		if (mt != loaded_mtime) {
			loaded_mtime = mt;
			if (mt >= 0)
				request_load(); /* el archivo cambió: recargar */
		}
	}

	void take_result()
	{
		decode_result r;
		{
			std::lock_guard<std::mutex> l(m);
			if (!has_result)
				return;
			r = result;
			has_result = false;
			result = decode_result();
		}

		if (!r.ok) {
			free_texture();
			cx = cy = 0;
			if (!r.error.empty()) {
				{
					std::lock_guard<std::mutex> l(m);
					info = std::string(T("Info.Error")) + " " + r.error;
				}
				obs_source_update_properties(source); /* refresca el diálogo si está abierto */
			}
			return;
		}

		obs_enter_graphics();
		gs_texture_t *tex =
			gs_texture_create(r.img.width, r.img.height, GS_RGBA16F, 1, (const uint8_t **)&r.img.pixels, 0);
		if (texture)
			gs_texture_destroy(texture);
		texture = tex;
		obs_leave_graphics();

		if (tex) {
			cx = r.img.width;
			cy = r.img.height;
			hdr = r.img.hdr;
		} else {
			cx = cy = 0;
			obs_log(LOG_WARNING, "no se pudo crear la textura de %ux%u", r.img.width, r.img.height);
		}

		std::string text = make_info(r.img, tex != nullptr);
		sjxl_image_free(&r.img);
		{
			std::lock_guard<std::mutex> l(m);
			info = text;
		}
		obs_source_update_properties(source);
	}

	static std::string make_info(const sjxl_image &img, bool uploaded)
	{
		char buf[512];
		const char *kind = img.transfer == SJXL_TRANSFER_PQ    ? T("Info.HdrPq")
				   : img.transfer == SJXL_TRANSFER_HLG ? T("Info.HdrHlg")
								       : T("Info.Sdr");
		int n = snprintf(buf, sizeof(buf), "%u × %u · %u bits · %s", img.width, img.height, img.bits_per_sample,
				 kind);
		if (img.hdr && n > 0 && (size_t)n < sizeof(buf))
			n += snprintf(buf + n, sizeof(buf) - (size_t)n, " · %s %.0f nits", T("Info.Peak"),
				      (double)img.peak_nits);
		if (img.has_alpha && n > 0 && (size_t)n < sizeof(buf))
			n += snprintf(buf + n, sizeof(buf) - (size_t)n, " · %s", T("Info.Alpha"));
		if (img.animated && n > 0 && (size_t)n < sizeof(buf))
			n += snprintf(buf + n, sizeof(buf) - (size_t)n, " · %s", T("Info.Animated"));
		if (!uploaded && n > 0 && (size_t)n < sizeof(buf))
			snprintf(buf + n, sizeof(buf) - (size_t)n, " · %s", T("Info.TextureError"));
		return buf;
	}

	void render(gs_effect_t *effect)
	{
		if (!texture)
			return;

		const bool previous = gs_framebuffer_srgb_enabled();
		gs_enable_framebuffer_srgb(true);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);

		gs_eparam_t *const param = gs_effect_get_param_by_name(effect, "image");
		gs_effect_set_texture_srgb(param, texture);
		gs_draw_sprite(texture, 0, cx, cy);

		gs_blend_state_pop();
		gs_enable_framebuffer_srgb(previous);
	}

	bool unload_enabled()
	{
		std::lock_guard<std::mutex> l(m);
		return unload_when_hidden;
	}

	/* show/hide llegan desde el hilo de gráficos */
	void show()
	{
		showing = true;
		if (unload_enabled() && !texture)
			request_load();
	}

	void hide()
	{
		showing = false;
		if (unload_enabled()) {
			{
				std::lock_guard<std::mutex> l(m);
				requested_gen++; /* descarta lo que esté en camino */
				has_request = false;
				if (has_result) {
					sjxl_image_free(&result.img);
					has_result = false;
				}
			}
			free_texture();
		}
	}

	enum gs_color_space color_space() const
	{
		if (!texture)
			return GS_CS_SRGB;
		return hdr ? GS_CS_709_SCRGB : GS_CS_SRGB_16F;
	}

	std::string current_info()
	{
		std::lock_guard<std::mutex> l(m);
		return info;
	}
};

const char *jxl_get_name(void *)
{
	return T("JxlImage");
}

void *jxl_create(obs_data_t *settings, obs_source_t *source)
{
	auto *s = new jxl_source(source);
	s->update(settings);
	return s;
}

void jxl_destroy(void *data)
{
	delete static_cast<jxl_source *>(data);
}

void jxl_update(void *data, obs_data_t *settings)
{
	static_cast<jxl_source *>(data)->update(settings);
}

void jxl_defaults(obs_data_t *settings)
{
	obs_data_set_default_bool(settings, S_UNLOAD, false);
}

obs_properties_t *jxl_properties(void *data)
{
	auto *s = static_cast<jxl_source *>(data);
	obs_properties_t *props = obs_properties_create();

	std::string dir;
	const std::string cur = s ? s->current_file() : std::string();
	if (!cur.empty()) {
		dir = cur;
		const size_t slash = dir.find_last_of("/\\");
		dir = slash == std::string::npos ? std::string() : dir.substr(0, slash);
	}
	std::string filter = std::string(T("Filter.Jxl")) + " (*.jxl);;" + T("Filter.All") + " (*.*)";
	obs_properties_add_path(props, S_FILE, T("File"), OBS_PATH_FILE, filter.c_str(),
				dir.empty() ? nullptr : dir.c_str());
	obs_properties_add_bool(props, S_UNLOAD, T("Unload"));

	const std::string info = s ? s->current_info() : std::string();
	if (!info.empty()) {
		obs_property_t *p = obs_properties_add_text(props, S_INFO, info.c_str(), OBS_TEXT_INFO);
		if (info.rfind(T("Info.Error"), 0) == 0)
			obs_property_text_set_info_type(p, OBS_TEXT_INFO_ERROR);
	}
	return props;
}

void jxl_tick(void *data, float seconds)
{
	static_cast<jxl_source *>(data)->tick(seconds);
}

void jxl_render(void *data, gs_effect_t *effect)
{
	static_cast<jxl_source *>(data)->render(effect);
}

uint32_t jxl_width(void *data)
{
	return static_cast<jxl_source *>(data)->cx;
}

uint32_t jxl_height(void *data)
{
	return static_cast<jxl_source *>(data)->cy;
}

void jxl_show(void *data)
{
	static_cast<jxl_source *>(data)->show();
}

void jxl_hide(void *data)
{
	static_cast<jxl_source *>(data)->hide();
}

enum gs_color_space jxl_color_space(void *data, size_t, const enum gs_color_space *)
{
	return static_cast<jxl_source *>(data)->color_space();
}

obs_missing_files_t *jxl_missing_files(void *data)
{
	auto *s = static_cast<jxl_source *>(data);
	obs_missing_files_t *files = obs_missing_files_create();
	const std::string cur = s->current_file();
	if (!cur.empty() && !os_file_exists(cur.c_str())) {
		obs_missing_file_t *f = obs_missing_file_create(
			cur.c_str(),
			[](void *src, const char *new_path, void *) {
				obs_source_t *source = static_cast<obs_source_t *>(src);
				obs_data_t *settings = obs_source_get_settings(source);
				obs_data_set_string(settings, S_FILE, new_path);
				obs_source_update(source, settings);
				obs_data_release(settings);
			},
			OBS_MISSING_FILE_SOURCE, s->source, nullptr);
		obs_missing_files_add_file(files, f);
	}
	return files;
}

} // namespace

extern "C" struct obs_source_info jxl_image_source;

struct obs_source_info jxl_image_source = []() {
	struct obs_source_info info = {};
	info.id = "schnusky_jxl_source";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_SRGB;
	info.icon_type = OBS_ICON_TYPE_IMAGE;
	info.get_name = jxl_get_name;
	info.create = jxl_create;
	info.destroy = jxl_destroy;
	info.update = jxl_update;
	info.get_defaults = jxl_defaults;
	info.get_properties = jxl_properties;
	info.video_tick = jxl_tick;
	info.video_render = jxl_render;
	info.get_width = jxl_width;
	info.get_height = jxl_height;
	info.show = jxl_show;
	info.hide = jxl_hide;
	info.video_get_color_space = jxl_color_space;
	info.missing_files = jxl_missing_files;
	return info;
}();
