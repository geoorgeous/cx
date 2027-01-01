#ifndef CX_RUNTIME_RENDERER_H
#define CX_RUNTIME_RENDERER_H

#include <stdint.h>

#include "cx_render_pass.h"

#define CX_LOG_CAT_RUNTIME_RENDERER "runtime:renderer"

struct cx_runtime_renderer {
    struct cx_render_command render_commands[1024];
    struct cx_render_pass render_pass_forward;
};

struct cx_runtime;
struct cx_gfx_framebuffer;

void cx_runtime_renderer_init(struct cx_runtime_renderer* p_renderer);
void cx_runtime_renderer_free(struct cx_runtime_renderer* p_renderer);
void cx_runtime_renderer_draw(
    struct cx_runtime_renderer* p_renderer,
    const struct cx_runtime* p_runtime,
    const struct cx_gfx_framebuffer* p_fb,
    uint32_t fb_width,
    uint32_t fb_height);

#endif
