#include "cx_cmp_camera.h"
#include "cx_macro.h"
#include "cx_runtime.h"
#include "cx_runtime_renderer.h"
#include "cx_world_renderer.h"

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

    struct cx_gfx_shader_program_input_block render_pass_shader_program_input_block = {
        .s_name = "blk_camera",
        .size = 0,
        .p_data = p_cmp_camera->projection_view_matrix
    };

    struct cx_gfx_render_pass render_pass_world = {
        .p_framebuffer = p_fb,
        .viewport = { 0, 0, (int32_t)fb_width, (int32_t)fb_height },
        .clear_flags =
            CX_GFX_RENDER_TARGET_CLEAR_FLAG_color |
            CX_GFX_RENDER_TARGET_CLEAR_FLAG_depth,
        .clear_color = { 0.2f, 0.2f, 0.2f, 0.0f },
        .clear_depth = 1.0f,
        .pass_input_set = {
            .p_blocks = &render_pass_shader_program_input_block,
            .num_blocks = 1
        }
    };

    struct cx_render_draw_command_buffer render_draw_command_buffer = {
        .p_first = p_renderer->render_draw_commands,
        .capacity = CX_ARRAY_LEN(p_renderer->render_draw_commands)
    };

    cx_world_renderer_record_draw_commands_lit(&p_runtime->world, &render_draw_command_buffer);

    cx_gfx_render_pass_execute(
        &render_pass_world, render_draw_command_buffer.p_first, render_draw_command_buffer.len);
}
