#include <stdint.h>

#include "cx_gfx_texture.h"
#include "cx_gfx_texture.gl.h"
#include "cx_pixel_format.h"
#include "cx_texture_sampler_settings.h"
#include "gl.h"
#include "cx_logging.h"

static const GLint gl_pixel_format_table[] = {
	GL_RED,
	GL_RG,
	GL_RGB,
	GL_RGBA,
	GL_BGR,
	GL_BGRA,
	GL_DEPTH24_STENCIL8,
	GL_R32UI
};

static const GLint gl_pixel_type_table[] = {
	GL_UNSIGNED_BYTE,
	GL_BYTE,
	GL_UNSIGNED_SHORT,
	GL_SHORT,
	GL_UNSIGNED_INT,
	GL_INT
};

static const GLint gl_filter_mode_table[] = {
	GL_NEAREST,
	GL_LINEAR,
	GL_NEAREST_MIPMAP_NEAREST,
	GL_LINEAR_MIPMAP_NEAREST,
	GL_NEAREST_MIPMAP_LINEAR,
	GL_LINEAR_MIPMAP_LINEAR
};

static const GLint gl_address_mode_table[] = {
	GL_REPEAT,
	GL_MIRRORED_REPEAT,
	GL_CLAMP_TO_EDGE
};

void get_valid_pixel_transfer_params_for_format(
	GLint internal_format,
	GLint* p_out_pixel_format,
	GLint* p_out_pixel_type);

cx_result cx_gfx_texture_create(
	struct cx_gfx_texture* p_texture,
	uint32_t width, uint32_t height,
	enum cx_pixel_format pixel_format) {
	
	struct cx_gfx_texture_gl_internals* p_internals = CX_GET_OPAQUE_INTERNALS(*p_texture);

	GLuint id;

	glGenTextures(1, &id);

    if (id == 0) {
        return CX_ERROR_GFX;
    }

	glBindTexture(GL_TEXTURE_2D, id);

	const GLint gl_internal_format = gl_pixel_format_table[pixel_format];
	
	GLint gl_pixel_format;
	GLint gl_pixel_type;
	get_valid_pixel_transfer_params_for_format(gl_internal_format, &gl_pixel_format, &gl_pixel_type);

	glTexImage2D(
		GL_TEXTURE_2D,
		0,
		gl_internal_format,
		(GLsizei)width,
		(GLsizei)height,
		0,
		(GLenum)gl_pixel_format,
		(GLenum)gl_pixel_type,
		0);
	
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

	CX_LOG_FMT(INFO, GFX_TEXTURE,
		"Texture created: (%ux%u) internal_format=%x, pixel_format=0x%x, pixel_type=0x%x\n",
		width, height, gl_internal_format, gl_pixel_format, gl_pixel_type);

	*p_texture = (struct cx_gfx_texture) {
		.width_ = width,
		.height_ = height,
		.pixel_format_ = pixel_format
	};

	*p_internals = (struct cx_gfx_texture_gl_internals) {
		.id = id
	};

	return CX_SUCCESS;
}

void cx_gfx_texture_destroy(struct cx_gfx_texture* p_texture) {
	struct cx_gfx_texture_gl_internals* p_internals = CX_GET_OPAQUE_INTERNALS(*p_texture);
	glDeleteTextures(1, &p_internals->id);
	*p_texture = (struct cx_gfx_texture){0};
}

void cx_gfx_texture_resize(struct cx_gfx_texture* p_texture, uint32_t width, uint32_t height) {
    if (width == 0 || height == 0) {
        return;
    }

    if (p_texture->width_ == width && p_texture->height_ == height) {
        return;
    }

	struct cx_gfx_texture_gl_internals* p_internals = (void*)p_texture->internals_.bytes_;

	glBindTexture(GL_TEXTURE_2D, p_internals->id);

	const GLint gl_internal_format = gl_pixel_format_table[p_texture->pixel_format_];
	
	GLint gl_pixel_format;
	GLint gl_pixel_type;
	get_valid_pixel_transfer_params_for_format(gl_internal_format, &gl_pixel_format, &gl_pixel_type);

	glTexImage2D(
		GL_TEXTURE_2D,
		0,
		gl_internal_format,
		(GLsizei)width,
		(GLsizei)height,
		0,
		(GLenum)gl_pixel_format,
		(GLenum)gl_pixel_type,
		0);
	
	CX_LOG_FMT(INFO, GFX_TEXTURE,
		"Texture resized: old=(%ux%u), new=(%ux%u)\n",
		p_texture->width_, p_texture->height_, width, height);

    p_texture->width_ = width;
    p_texture->height_ = height;
}

void cx_gfx_texture_set_data(
	const struct cx_gfx_texture* p_texture,
	const void* p_data,
	const struct cx_pixel_buffer_format* p_format) {
	
	cx_gfx_texture_set_data_subregion(
		p_texture,
		p_data,
		p_format,
		0, 0,
		p_texture->width_, p_texture->height_);
}

void cx_gfx_texture_set_data_subregion(
	const struct cx_gfx_texture* p_texture,
	const void* p_data,
	const struct cx_pixel_buffer_format* p_data_format,
	uint32_t offset_x, uint32_t offset_y,
	uint32_t width, uint32_t height) {

	const struct cx_gfx_texture_gl_internals* p_internals = CX_GET_OPAQUE_INTERNALS_CONST(*p_texture);

	glBindTexture(GL_TEXTURE_2D, p_internals->id);

	glTexSubImage2D(
		GL_TEXTURE_2D,
		0,
		(GLint)offset_x,(GLint)offset_y,
		(GLint)width, (GLint)height,
		(GLenum)gl_pixel_format_table[p_data_format->pixel_format],
		(GLenum)gl_pixel_type_table[p_data_format->pixel_type],
		p_data);

	if (p_internals->b_mipmaps) {
		glGenerateMipmap(GL_TEXTURE_2D);
	}
}

void cx_gfx_texture_set_sampler_settings(
	struct cx_gfx_texture* p_texture,
	const struct cx_texture_sampler_settings* p_sampler_settings) {

	struct cx_gfx_texture_gl_internals* p_internals = CX_GET_OPAQUE_INTERNALS(*p_texture);

	glBindTexture(GL_TEXTURE_2D, p_internals->id);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,  gl_filter_mode_table[p_sampler_settings->min_filter_mode]);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, gl_filter_mode_table[p_sampler_settings->mag_filter_mode]);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, gl_address_mode_table[p_sampler_settings->address_mode_u]);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, gl_address_mode_table[p_sampler_settings->address_mode_v]);

	p_internals->b_mipmaps =
		gl_filter_mode_table[p_sampler_settings->min_filter_mode] != GL_NEAREST &&
		gl_filter_mode_table[p_sampler_settings->min_filter_mode] != GL_LINEAR;

	if (p_internals->b_mipmaps) {
		glGenerateMipmap(GL_TEXTURE_2D);
	}
}

void get_valid_pixel_transfer_params_for_format(
	GLint internal_format,
	GLint* p_out_pixel_format,
	GLint* p_out_pixel_type) {
	
	switch(internal_format) {
		case GL_DEPTH24_STENCIL8: {
			*p_out_pixel_format = GL_DEPTH_STENCIL;
			*p_out_pixel_type = GL_UNSIGNED_INT_24_8;
			break;
		}

		case GL_R32UI: {
			*p_out_pixel_format = GL_RED_INTEGER;
			*p_out_pixel_type = GL_UNSIGNED_INT;
			break;
		}

		default: {
			*p_out_pixel_format = internal_format;
			*p_out_pixel_type = GL_UNSIGNED_BYTE;
			break;
		}
	}
}
