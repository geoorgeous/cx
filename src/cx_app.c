#include <stdint.h>
#include <time.h>

#include "cx_app.h"
#include "cx_asset_cache.h"
#include "cx_asset_defs.h"
#include "cx_asset_package.h"
#include "cx_blueprint.h"
#include "cx_cmp_camera.h"
#include "cx_cmp_player_controller.h"
#include "cx_cmp_rigidbody.h"
#include "cx_cmp_static_mesh.h"
#include "cx_command.h"
#include "cx_component.h"
#include "cx_console.h"
#include "cx_console_view.h"
#include "cx_font.h"
#include "cx_gfx_context.h"
#include "cx_gfx_framebuffer.h"
#include "cx_gfx_mesh.h"
#include "cx_gfx_render_pass.h"
#include "cx_gfx_texture.h"
#include "cx_image.h"
#include "cx_logging.h"
#include "cx_material.h"
#include "cx_pixel_format.h"
#include "cx_platform_time.h"
#include "cx_shader.h"
#include "cx_text_mesher.h"
#include "cx_texture.h"
#include "cx_texture_atlas_layout.h"
#include "cx_world.h"
#include "cx_world_blueprint.h"
#include "gl.h"
#include "input.h"
#include "keys.h"
#include "matrix.h"
#include "mouse_buttons.h"
#include "platform_window.h"
#include "static_mesh.h"

enum cx_framebuffer_resize_mode {
    CX_FRAMEBUFFER_RESIZE_MODE_fixed,  // Framebuffer never resizes
    CX_FRAMEBUFFER_RESIZE_MODE_window, // Framebuffer matches window resolution
    CX_FRAMEBUFFER_RESIZE_MODE_fit     // Framebuffer preserved aspect ratio, fits to window
};

enum cx_framebuffer_present_mode {
    CX_FRAMEBUFFER_PRESENT_MODE_stretch,     // Stretch framebuffer to window dimensions
    CX_FRAMEBUFFER_PRESENT_MODE_center,      // Center framebuffer inside window
    CX_FRAMEBUFFER_PRESENT_MODE_integer_fit, // Scale framebuffer to largest integer that fits within window
    CX_FRAMEBUFFER_PRESENT_MODE_fit          // Scale framebuffer to fit window, preserving aspect ratio
};

enum cx_framebuffer_resize_policy {
    CX_FRAMEBUFFER_RESIZE_POLICY_window,         // window, n/a
    CX_FRAMEBUFFER_RESIZE_POLICY_fixed,          // fixed, center
    CX_FRAMEBUFFER_RESIZE_POLICY_pixel_fit,      // fixed, integer_fit
    CX_FRAMEBUFFER_RESIZE_POLICY_aspect_stretch, // fixed, fit
    CX_FRAMEBUFFER_RESIZE_POLICY_aspect_fit      // fit, center
};

static struct {
	struct platform_window window;
	struct cx_gfx_context  gfx_context;
    int b_gfx_context_ready;

    cx_app_update_callback_fn f_update;
    cx_app_draw_callback_fn f_draw;

	struct cx_gfx_framebuffer primary_framebuffer;
	struct cx_gfx_texture primary_framebuffer_texture_color;
	struct cx_gfx_texture primary_framebuffer_texture_depth_stencil;
    uint32_t fb_width;
    uint32_t fb_height;

    enum cx_framebuffer_resize_mode fb_resize_mode;
    enum cx_framebuffer_present_mode fb_present_mode;

	struct cx_asset_ref asset_ref_shader_screen_quad;
	struct cx_gfx_mesh dummy_mesh;

	struct cx_asset_package builtin_asset_pkg;
	struct cx_asset_ref console_font_ref;
	struct cx_texture_atlas_layout console_font_glyph_atlas_layout;
	struct cx_texture_atlas_entry console_font_glyph_atlas_layout_entries[CX_FONT_NUM_GLYPHS];
	struct cx_gfx_texture console_font_glyph_atlas_texture;
} cx_app;

static void platform_window_on_created(struct platform_window*, void*);
static void platform_window_on_close(struct platform_window*, void*);
static void platform_window_on_resize(struct platform_window*, void*, uint32_t, uint32_t);
static void platform_window_on_key(struct platform_window*, void*, enum key, int, unsigned int);
static void platform_window_on_mouse_button(struct platform_window*, void*, enum mouse_button, int, unsigned int);
static void platform_window_on_mouse_move(struct platform_window*, void*, int, int, unsigned int);
static void platform_window_on_char(struct platform_window*, void*, unsigned int);

static void on_key(const void* p_e, void* p_user_ptr);

static int console_command_quit(const struct cx_command_args* p_args, const struct cx_command_context* p_context);

static int cx_asset_source_get_package_asset_name(cx_asset_id id, void* p_context, const char** pp_out);
static int cx_asset_source_find_package_asset_by_name(
	cx_asset_type type, const char* s_name, void* p_context, struct cx_asset_ref* p_out_ref);
static int cx_asset_source_deserialize_package_asset(cx_asset_id id, void* p_context, void* p_out);

static void cx_app_construct_primary_framebuffer(uint32_t width, uint32_t height);
static void cx_app_set_framebuffer_resize_policy(enum cx_framebuffer_resize_policy policy);
static void cx_app_tick(double t);
static void cx_app_draw_console(void);
static void cx_app_present(void);

int cx_app_init(
	const char* s_name,
	uint32_t window_width,
	uint32_t window_height,
	cx_app_init_callback_fn f_init,
    cx_app_update_callback_fn f_update,
    cx_app_draw_callback_fn f_draw,
	int argc,
	const char** argv) {

    if (argc > 0) {
        CX_LOG(INFO, DONTCARE, "Arguments:\n");
        for (int i = 0; i < argc; ++i) {
            CX_LOG_FMT(INFO, DONTCARE, "  [%d]: '%s'\n", i, argv[i]);
        }
    }

	srand((unsigned int)time(CX_NULL));

	cx_result result;

	result = platform_window_create(
		window_width, window_height,
		s_name,
		platform_window_on_created,
		0,
		&cx_app.window);

	if (result != CX_SUCCESS) {
		return result;
	}

	result = cx_gfx_context_create(&cx_app.window, &cx_app.gfx_context);
	if (result != CX_SUCCESS) {
		return result;
	}

    cx_app.b_gfx_context_ready = CX_TRUE;

	cx_gfx_context_set_swap_interval(&cx_app.gfx_context, 0);

    cx_app.f_update = f_update;
    cx_app.f_draw = f_draw;

	// create framebuffer
    
	const float resolution_scale = 1.0f;
	uint32_t fb_width = (uint32_t)((float)window_width * resolution_scale);
	uint32_t fb_height = (uint32_t)((float)window_height * resolution_scale);
    cx_app_construct_primary_framebuffer(fb_width, fb_height);

    cx_app_set_framebuffer_resize_policy(CX_FRAMEBUFFER_RESIZE_POLICY_window);

	// create screen shader program
	

	// TODO(george): for materials that are saved (like entity mesh materials) we need to make sure that the shaders
	//     they use are also saved assets. for other built-in shaders, they don't necessarily need to be saved, like
	//     screen-quad, mesh-picker, or UI shaders
	// TODO(george): refactor screen quad code to use new material/shader
	// TODO(george): refactor mesh picker code to use new material/shader
	// TODO(george): refactor world renderer to use new material and render param code

	cx_asset_register_type(CX_ASSET_TYPE_IMAGE, "image", sizeof(struct cx_image),
		cx_image_asset_serialize, cx_image_asset_deserialize, CX_NULL, cx_image_asset_destroy);

	cx_asset_register_type(CX_ASSET_TYPE_TEXTURE, "texture", sizeof(struct cx_texture),
		cx_texture_asset_serialize,
		cx_texture_asset_deserialize,
		cx_texture_asset_enumerate_dependencies,
		cx_texture_asset_free);

	cx_asset_register_type(CX_ASSET_TYPE_SHADER, "shader", sizeof(struct cx_shader), 
		cx_shader_asset_serialize, cx_shader_asset_deserialize, CX_NULL, cx_shader_asset_free);

	cx_asset_register_type(CX_ASSET_TYPE_MATERIAL, "material", sizeof(struct cx_material),
		cx_material_asset_serialize, 
		cx_material_asset_deserialize,
		cx_material_asset_enumerate_dependencies,
		cx_material_asset_free);
	
	cx_asset_register_type(CX_ASSET_TYPE_STATIC_MESH, "static_mesh", sizeof(struct static_mesh),
		static_mesh_asset_serialize,
		static_mesh_asset_deserialize,
		static_mesh_asset_enumerate_dependencies,
		static_mesh_asset_free);
	
	cx_asset_register_type(CX_ASSET_TYPE_FONT, "font", sizeof(struct cx_font),
		cx_font_asset_serialize, cx_font_asset_deserialize, CX_NULL, cx_font_asset_destroy);
	
	cx_asset_register_type(CX_ASSET_TYPE_BLUEPRINT, "blueprint", sizeof(struct cx_blueprint),
		cx_blueprint_asset_serialize,
		cx_blueprint_asset_deserialize,
		cx_blueprint_asset_enumerate_dependencies,
		cx_blueprint_asset_free);

	cx_asset_register_type(CX_ASSET_TYPE_WORLD_BLUEPRINT, "world_blueprint", sizeof(struct cx_world_blueprint),
		cx_world_blueprint_asset_serialize,
		cx_world_blueprint_asset_deserialize,
		CX_NULL,
		cx_world_blueprint_asset_free);
	
    cx_component_register_type(&cmp_type_camera);
    cx_component_register_type(&cmp_type_player_controller);
	cx_component_register_type(&cmp_type_static_mesh);
	cx_component_register_type(&cmp_type_rigidbody);

	if (cx_asset_package_import("res/builtin/core.cxpkg", &cx_app.builtin_asset_pkg)) {
		cx_asset_cache_push_source(&(struct cx_asset_source) {
			.p_context = &cx_app.builtin_asset_pkg,
			.f_get_asset_name = cx_asset_source_get_package_asset_name,
			.f_find_asset_by_name = cx_asset_source_find_package_asset_by_name,
			.f_try_deserialize_asset = cx_asset_source_deserialize_package_asset
		});
	}

	input_init();

	input_event_subscribe(INPUT_EVENT_key, on_key, 0);
	
	cx_console_init(cx_console_get());

	CX_NEW_CONSOLE_COMMAND("quit", "Close application", console_command_quit, CX_NULL, CX_CONSOLE_COMMAND_NO_PARAMS);
	CX_NEW_CONSOLE_COMMAND_ALIAS("q", "quit");
	
	f_init(argc, argv);
	
	{
		cx_asset_cache_find_by_name(CX_ASSET_TYPE_FONT, "default_8x14", &cx_app.console_font_ref);
		struct cx_font* p_font = cx_asset_cache_acquire(&cx_app.console_font_ref);

		cx_app.console_font_glyph_atlas_layout.p_entries = cx_app.console_font_glyph_atlas_layout_entries;

		struct cx_image font_atlas_image;
		cx_font_create_atlas(p_font, &font_atlas_image, &cx_app.console_font_glyph_atlas_layout);

		cx_font_free_glyph_bitmap_buffer(p_font);

		cx_gfx_texture_create(
			&cx_app.console_font_glyph_atlas_texture,
			font_atlas_image.width, font_atlas_image.height,
			CX_PIXEL_FORMAT_red);

		cx_gfx_texture_set_data(
			&cx_app.console_font_glyph_atlas_texture,
			font_atlas_image.p_pixel_data,
			&font_atlas_image.pixel_data_format);

		free(font_atlas_image.p_pixel_data);
	}

	cx_asset_cache_find_by_name(CX_ASSET_TYPE_SHADER, "shader_screen_quad", &cx_app.asset_ref_shader_screen_quad);
	struct cx_shader* p_shader = cx_asset_cache_acquire(&cx_app.asset_ref_shader_screen_quad);
	cx_shader_load_device_program(p_shader);

	const struct cx_mesh_data dummy_mesh_data = {
		.layout.draw_mode = CX_MESH_DRAW_MODE_triangles,
		.vertex_count = 3
	};
	cx_gfx_mesh_create(&dummy_mesh_data, CX_GFX_BUFFER_USAGE_static, &cx_app.dummy_mesh);

	return 0;
}

void cx_app_run(void) {
	uint64_t old_frame_start = cx_platform_time_now();

	while (platform_window_is_open(&cx_app.window)) {
		const uint64_t frame_start = cx_platform_time_now();
		const double frame_delta_seconds = cx_platform_time_delta_seconds(old_frame_start, frame_start);

		old_frame_start = frame_start;

		input_frame_reset();
		platform_window_poll_events(&cx_app.window);

		if (!platform_window_is_open(&cx_app.window)) {
			break;
		}

        cx_app_tick(frame_delta_seconds);
	}
}

void cx_app_shutdown(cx_app_shutdown_callback_fn f_shutdown) {
	f_shutdown();

	cx_asset_cache_free();

	CX_LOG(INFO, DONTCARE, "Exiting\n");
}

struct platform_window* cx_app_primary_window(void) {
	return &cx_app.window;
}

void platform_window_on_created(struct platform_window* p_window, void* p_user_ptr) {
	(void)p_user_ptr;

	platform_window_set_on_close_callback(p_window, platform_window_on_close, CX_NULL);
    platform_window_set_on_resize_callback(p_window, platform_window_on_resize, CX_NULL);
	platform_window_set_on_key_callback(p_window, platform_window_on_key, CX_NULL);
	platform_window_set_on_mouse_button_callback(p_window, platform_window_on_mouse_button, CX_NULL);
	platform_window_set_on_mouse_move_callback(p_window, platform_window_on_mouse_move, CX_NULL);
	platform_window_set_on_char_callback(p_window, platform_window_on_char, CX_NULL);
}

void platform_window_on_close(struct platform_window* p_window, void* p_user_ptr) {
	(void)p_window;
	(void)p_user_ptr;

	cx_gfx_context_destroy(&cx_app.gfx_context);
}

void platform_window_on_resize(struct platform_window* p_window, void* p_user_ptr, uint32_t width, uint32_t height) {
    CX_UNUSED(p_window);
    CX_UNUSED(p_user_ptr);

    if (!cx_app.b_gfx_context_ready) {
        return;
    }

    switch (cx_app.fb_resize_mode) {
        default:
        case CX_FRAMEBUFFER_RESIZE_MODE_fixed: {
            // fb resolution remains fixed; unchanged
            break;
        }

        case CX_FRAMEBUFFER_RESIZE_MODE_window: {
            cx_app_construct_primary_framebuffer(width, height);
            break;
        }

        case CX_FRAMEBUFFER_RESIZE_MODE_fit: {
            const float window_ar = (float)width / (float)height;
            const float fb_ar = (float)cx_app.fb_width / (float)cx_app.fb_height;

            if (window_ar > fb_ar) {
                width = (uint32_t)((float)height * fb_ar);
            } else {
                height = (uint32_t)((float)width * (1.0f / fb_ar));
            }

            cx_app_construct_primary_framebuffer(width, height);
            break;
        }
    }

    cx_app_tick(0);
}

void platform_window_on_key(
	struct platform_window* p_window,
	void* p_user_ptr,
	enum key key,
	int b_is_down,
	unsigned int mods) {

	(void)p_window;
	(void)p_user_ptr;

	struct input_event_data_key event_data = {
		.key = key,
		.b_is_down = b_is_down,
		.mods = mods
	};
	input_event_broadcast(INPUT_EVENT_key, &event_data);
}

void platform_window_on_mouse_button(
	struct platform_window* p_window,
	void* p_user_ptr,
	enum mouse_button button,
	int b_is_down,
	unsigned int mods) {

	(void)p_user_ptr;

	struct input_event_data_mouse_button event_data = {
		.button = button,
		.b_is_down = b_is_down,
		.mods = mods
	};
	platform_window_get_mouse_client_coords(p_window, &event_data.client_pos[0], &event_data.client_pos[1]);
	input_event_broadcast(INPUT_EVENT_mouse_button, &event_data);
}

void platform_window_on_mouse_move(
	struct platform_window* p_window,
	void* p_user_ptr,
	int delta_x,
	int delta_y,
	unsigned int mods) {

	(void)p_window;
	(void)p_user_ptr;

	struct input_event_data_mouse_move event_data = {
		.delta_x = delta_x,
		.delta_y = delta_y,
		.mods = mods
	};
	input_event_broadcast(INPUT_EVENT_mouse_move, &event_data);
}

void platform_window_on_char(struct platform_window* p_window, void* p_user_ptr, unsigned int code) {
	(void)p_window;
	(void)p_user_ptr;

	struct input_event_data_char event_data = {
		.code = code
	};
	input_event_broadcast(INPUT_EVENT_char, &event_data);
}

void on_key(const void* p_e, void* p_user_ptr) {
	(void)p_user_ptr;

	const struct input_event_data_key* p_key_event = p_e;

	if (p_key_event->b_is_down) {
		return;
	}

    if (p_key_event->key == KEY_grave) {
        struct cx_console* p_console = cx_console_get();
        cx_console_set_is_input_enabled(p_console, CX_TRUE);
        return;
    }
}

int console_command_quit(const struct cx_command_args* p_args, const struct cx_command_context* p_context) {
	(void)p_args;
	(void)p_context;
	platform_window_destroy(&cx_app.window);
	return 0;
}

int cx_asset_source_get_package_asset_name(cx_asset_id id, void* p_context, const char** pp_out) {
	const struct cx_asset_package* p_package = p_context;
	return cx_asset_package_get_asset_name(p_package, id, pp_out);
}

int cx_asset_source_find_package_asset_by_name(
	cx_asset_type type, const char* s_name, void* p_context, struct cx_asset_ref* p_out_ref) {
	
	const struct cx_asset_package* p_package = p_context;
	return cx_asset_package_find_asset_by_name(p_package, type, s_name, p_out_ref);
}

int cx_asset_source_deserialize_package_asset(cx_asset_id id, void* p_context, void* p_out) {
	const struct cx_asset_package* p_package = p_context;
	return cx_asset_package_deserialize_asset(p_package, id, p_out);
}

void cx_app_construct_primary_framebuffer(uint32_t width, uint32_t height) {
    if (width == 0 || height == 0) {
        return;
    }

    if (cx_app.fb_width == 0) {
        cx_gfx_framebuffer_create(&cx_app.primary_framebuffer);
        cx_gfx_texture_create(&cx_app.primary_framebuffer_texture_color, width, height, CX_PIXEL_FORMAT_rgb);
        cx_gfx_framebuffer_set_attachment(
            &cx_app.primary_framebuffer,
            CX_GFX_FRAMEBUFFER_ATTACHMENT_color0,
            &cx_app.primary_framebuffer_texture_color);

        cx_gfx_texture_create(
            &cx_app.primary_framebuffer_texture_depth_stencil, width, height, CX_PIXEL_FORMAT_depth_stencil); 
        cx_gfx_framebuffer_set_attachment(
            &cx_app.primary_framebuffer,
            CX_GFX_FRAMEBUFFER_ATTACHMENT_depth_stencil,
            &cx_app.primary_framebuffer_texture_depth_stencil);
    } else {
        cx_gfx_texture_resize(&cx_app.primary_framebuffer_texture_color, width, height);
        cx_gfx_texture_resize(&cx_app.primary_framebuffer_texture_depth_stencil, width, height);
    }

    cx_app.fb_width = width;
    cx_app.fb_height = height;
}

void cx_app_set_framebuffer_resize_policy(enum cx_framebuffer_resize_policy policy) {
    switch (policy) {
        case CX_FRAMEBUFFER_RESIZE_POLICY_window: {
            cx_app.fb_resize_mode = CX_FRAMEBUFFER_RESIZE_MODE_window;
            cx_app.fb_present_mode = CX_FRAMEBUFFER_PRESENT_MODE_stretch;
            break;
        }

        case CX_FRAMEBUFFER_RESIZE_POLICY_fixed: {
            cx_app.fb_resize_mode = CX_FRAMEBUFFER_RESIZE_MODE_fixed;
            cx_app.fb_present_mode = CX_FRAMEBUFFER_PRESENT_MODE_center;
            break;
        }

        case CX_FRAMEBUFFER_RESIZE_POLICY_pixel_fit: {
            cx_app.fb_resize_mode = CX_FRAMEBUFFER_RESIZE_MODE_fixed;
            cx_app.fb_present_mode = CX_FRAMEBUFFER_PRESENT_MODE_integer_fit;
            break;
        }

        case CX_FRAMEBUFFER_RESIZE_POLICY_aspect_stretch: {
            cx_app.fb_resize_mode = CX_FRAMEBUFFER_RESIZE_MODE_fixed;
            cx_app.fb_present_mode = CX_FRAMEBUFFER_PRESENT_MODE_fit;
            break;
        }

        case CX_FRAMEBUFFER_RESIZE_POLICY_aspect_fit: {
            cx_app.fb_resize_mode = CX_FRAMEBUFFER_RESIZE_MODE_fit;
            cx_app.fb_present_mode = CX_FRAMEBUFFER_PRESENT_MODE_center;
            break;
        }

        default: {
            break;
        }
    }
}
void cx_app_tick(double t) {
    cx_app.f_update(t);

    cx_app.f_draw(&cx_app.primary_framebuffer, cx_app.fb_width, cx_app.fb_height);

    if (cx_console_get()->b_is_input_enabled) {
        cx_app_draw_console();
    }

    cx_app_present();
}

void cx_app_draw_console(void) {
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	struct cx_font_render_data font_render_data = {
		.p_font = cx_asset_cache_acquire(&cx_app.console_font_ref),
		.p_glyph_texture = &cx_app.console_font_glyph_atlas_texture,
		.p_glyph_atlas_layout = &cx_app.console_font_glyph_atlas_layout
	};

	float projection_matrix[16];
	float view_matrix[16];

	matrix_make_orthographic_projection(
		 0,
		(float)cx_app.primary_framebuffer_texture_color.width_,
		(float)cx_app.primary_framebuffer_texture_color.height_,
		 0,
		-1,
		 1,
		projection_matrix);
	matrix_make_identity(view_matrix);

	cx_console_view_draw(cx_console_get(),
		&font_render_data,
		&cx_app.primary_framebuffer,
		cx_app.primary_framebuffer_texture_color.width_,
		cx_app.primary_framebuffer_texture_color.height_,
		projection_matrix, view_matrix);
}

void cx_app_present(void) {
    uint32_t window_size[2];
    platform_window_size(&cx_app.window, &window_size[0], &window_size[1]);

    int32_t vpx, vpy, vpw, vph;

    switch (cx_app.fb_present_mode) {
        default:
        case CX_FRAMEBUFFER_PRESENT_MODE_stretch: {
            // stretch framebuffer to window
            vpx = 0;
            vpy = 0;
            vpw = (int32_t)window_size[0];
            vph = (int32_t)window_size[1];
            break;
        }

        case CX_FRAMEBUFFER_PRESENT_MODE_center: {
            // center framebuffer
            vpw = (int32_t)cx_app.fb_width;
            vph = (int32_t)cx_app.fb_height;
            vpx = ((int32_t)window_size[0] - vpw) / 2;
            vpy = ((int32_t)window_size[1] - vph) / 2;
            break;
        }

        case CX_FRAMEBUFFER_PRESENT_MODE_integer_fit: {
            const float scalex = (float)window_size[0] / (float)cx_app.fb_width;
            const float scaley = (float)window_size[1] / (float)cx_app.fb_height;
            const float scale = scalex > scaley ? scaley : scalex;
            const int iscale = CX_MAX(1, (int)scale);
            vpw = (int32_t)cx_app.fb_width * iscale;
            vph = (int32_t)cx_app.fb_height * iscale;
            vpx = ((int32_t)window_size[0] - vpw) / 2;
            vpy = ((int32_t)window_size[1] - vph) / 2;
            break;
        }

        case CX_FRAMEBUFFER_PRESENT_MODE_fit: {
            const float scalex = (float)window_size[0] / (float)cx_app.fb_width;
            const float scaley = (float)window_size[1] / (float)cx_app.fb_height;
            const float scale = scalex > scaley ? scaley : scalex;
            vpw = (int32_t)((float)cx_app.fb_width * scale);
            vph = (int32_t)((float)cx_app.fb_height * scale);
            vpx = ((int32_t)window_size[0] - vpw) / 2;
            vpy = ((int32_t)window_size[1] - vph) / 2;
            break;
        }
    }

	struct cx_gfx_shader_program_input_texture shader_input_texture = {
		.s_name = "u_texture",
		.p_texture = &cx_app.primary_framebuffer_texture_color
	};

	struct cx_gfx_render_pass render_pass_screen_quad = {
		.p_framebuffer = cx_gfx_context_get_backbuffer(&cx_app.gfx_context),
		.viewport = { vpx, vpy, vpw, vph },
		.clear_flags =
			CX_GFX_RENDER_TARGET_CLEAR_FLAG_color |
			CX_GFX_RENDER_TARGET_CLEAR_FLAG_depth,
		.pass_input_set = {
			.p_textures = &shader_input_texture,
			.num_textures = 1
		}
	};

	struct cx_render_draw_command draw_command_screen_quad = {
		.pipeline = {
			.p_shader = cx_asset_ref_get(&cx_app.asset_ref_shader_screen_quad)
		},
		.p_mesh = &cx_app.dummy_mesh
	};

	cx_gfx_render_pass_execute(&render_pass_screen_quad, &draw_command_screen_quad, 1);

    cx_gfx_context_swap_buffers(&cx_app.gfx_context);
}
