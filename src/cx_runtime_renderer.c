#include "cx_cmp_camera.h"
#include "cx_dbg.h"
#include "cx_io.h"
#include "cx_macro.h"
#include "cx_runtime.h"
#include "cx_runtime_renderer.h"
#include "cx_world_renderer.h"

void cx_runtime_renderer_init(struct cx_runtime_renderer* p_renderer) {
    char* p_vsource;
    char* p_fsource;

	CX_ASSERT(cx_io_file_read_all("res/builtin/shd/lit.vert", (void**)&p_vsource, 0) == CX_SUCCESS,
		RUNTIME_RENDERER);
	CX_ASSERT(cx_io_file_read_all("res/builtin/shd/lit.frag", (void**)&p_fsource, 0) == CX_SUCCESS,
		RUNTIME_RENDERER);

	CX_ASSERT(
		cx_render_pass_build(&((struct cx_render_pass_build_info){
			.program_source = {
				.s_vertex_stage_source = p_vsource,
				.s_fragment_stage_source = p_fsource
			},
			.s_pass_block_name = "blk_camera",
			.s_object_block_name = "blk_object",
			.s_material_block_name = "blk_material_properties",
			.p_s_opaque_param_names = (const char*[]){ "u_texture_albedo" },
			.num_opaque_params = 1
		}), &p_renderer->render_pass_forward),
		RUNTIME_RENDERER);

	cx_io_file_free(p_vsource);
	cx_io_file_free(p_fsource);
}

void cx_runtime_renderer_free(struct cx_runtime_renderer* p_renderer) {
    cx_render_pass_destroy(&p_renderer->render_pass_forward);
    *p_renderer = (struct cx_runtime_renderer){0};
}

void cx_runtime_renderer_draw(
    struct cx_runtime_renderer* p_renderer,
    const struct cx_runtime* p_runtime,
    const struct cx_gfx_framebuffer* p_fb,
    uint32_t fb_width,
    uint32_t fb_height) {

    const struct cx_cmp_camera* p_cmp_camera;
    cx_world_get_active_camera(&p_runtime->world, &p_cmp_camera);

    if (p_cmp_camera == CX_NULL) {
        return;
    }

	struct cx_render_pass_execute_info render_pass_execute_info = {
		.p_framebuffer = p_fb,
		.viewport = { 0, 0, (int32_t)fb_width, (int32_t)fb_height },
		.b_clear_color = 1,
		.clear_color = { 0.2f, 0.2f, 0.2f, 0.0f },
		.b_clear_depth = 1,
		.clear_depth = 1.0f
	};

	struct cx_render_command_buffer render_command_buffer = {
		.p_commands = p_renderer->render_commands,
		.capacity = CX_ARRAY_LEN(p_renderer->render_commands)
	};

	struct cx_render_pass_data render_pass_data = {
		.p_data = p_cmp_camera->projection_view_matrix
	};

	cx_world_renderer_record_forward_pass_commands(&p_runtime->world, &render_command_buffer);

	cx_render_pass_execute(
		&p_renderer->render_pass_forward,
		&render_pass_execute_info,
		&render_pass_data,
		&render_command_buffer);
}
