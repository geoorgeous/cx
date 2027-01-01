#include "cx_cmp_camera.h"
#include "cx_macro.h"
#include "cx_stream.h"
#include "cx_world.h"
#include "matrix.h"

struct cx_component_type cmp_type_camera = {
	.s_name = "camera",
	.f_serialize = cx_cmp_camera_serialize,
	.f_deserialize = cx_cmp_camera_deserialize,
	.size = sizeof(struct cx_cmp_camera),
	.alignment = CX_ALIGNOF(struct cx_cmp_camera)
};

void cx_cmp_camera_set_perspective(
    struct cx_cmp_camera* p_cmp_camera,
    float vertical_fov,
    float aspect_ratio,
    float clip_plane_near,
    float clip_plane_far) {

    p_cmp_camera->b_perspective = CX_TRUE;
    p_cmp_camera->settings.perspective.vertical_fov = vertical_fov;
    p_cmp_camera->settings.perspective.aspect_ratio = aspect_ratio;
    p_cmp_camera->settings.perspective.clip_plane_near = clip_plane_near;
    p_cmp_camera->settings.perspective.clip_plane_far = clip_plane_far;
}

void cx_cmp_camera_set_orthographic(
    struct cx_cmp_camera* p_cmp_camera,
    float width,
    float height,
    float clip_plane_near,
    float clip_plane_far) {

    p_cmp_camera->b_perspective = CX_FALSE;
    p_cmp_camera->settings.orthographic.width = width;
    p_cmp_camera->settings.orthographic.height = height;
    p_cmp_camera->settings.orthographic.clip_plane_near = clip_plane_near;
    p_cmp_camera->settings.orthographic.clip_plane_far = clip_plane_far;
}

void cx_cmp_camera_compute_projection_matrix(struct cx_cmp_camera* p_cmp_camera) {
    if (p_cmp_camera->b_perspective) {
        matrix_make_perspective_projection(
            p_cmp_camera->settings.perspective.vertical_fov,
            p_cmp_camera->settings.perspective.aspect_ratio,
            p_cmp_camera->settings.perspective.clip_plane_near,
            p_cmp_camera->settings.perspective.clip_plane_far,
            p_cmp_camera->view_matrix);
    } else {
        const float hw = p_cmp_camera->settings.orthographic.width * 0.5f;
        const float hh = p_cmp_camera->settings.orthographic.height * 0.5f;
        matrix_make_orthographic_projection(
            hw, -hw,
            hh, -hh,
            p_cmp_camera->settings.orthographic.clip_plane_near,
            p_cmp_camera->settings.orthographic.clip_plane_far,
            p_cmp_camera->view_matrix);
    }
}

void cx_cmp_camera_compute_projection_view_matrix(
    struct cx_cmp_camera* p_cmp_camera, const float* p_view_matrix) {

    cx_cmp_camera_compute_projection_matrix(p_cmp_camera);
    matrix_multiply(p_view_matrix, p_cmp_camera->view_matrix, p_cmp_camera->projection_view_matrix);
}

int cx_cmp_camera_serialize(const void* p_cmp, struct cx_stream* p_stream) {
	const struct cx_cmp_camera* p_cmp_camera = p_cmp;

    cx_stream_serialize_uint16(p_stream, p_cmp_camera->priority);
    cx_stream_serialize_int8(p_stream, (int8_t)p_cmp_camera->b_perspective);
    
    if (p_cmp_camera->b_perspective) {
        cx_stream_serialize_float32(p_stream, p_cmp_camera->settings.perspective.vertical_fov);
        cx_stream_serialize_float32(p_stream, p_cmp_camera->settings.perspective.aspect_ratio);
        cx_stream_serialize_float32(p_stream, p_cmp_camera->settings.perspective.clip_plane_near);
        cx_stream_serialize_float32(p_stream, p_cmp_camera->settings.perspective.clip_plane_far);
    } else {
        cx_stream_serialize_float32(p_stream, p_cmp_camera->settings.orthographic.width);
        cx_stream_serialize_float32(p_stream, p_cmp_camera->settings.orthographic.height);
        cx_stream_serialize_float32(p_stream, p_cmp_camera->settings.orthographic.clip_plane_near);
        cx_stream_serialize_float32(p_stream, p_cmp_camera->settings.orthographic.clip_plane_far);
    }

	return CX_TRUE;
}

int cx_cmp_camera_deserialize(struct cx_stream* p_stream, void* p_out_cmp) {
	struct cx_cmp_camera* p_out_cmp_camera = p_out_cmp;

    cx_stream_deserialize_uint16(p_stream, &p_out_cmp_camera->priority);

    int8_t b_perspective;
    cx_stream_deserialize_int8(p_stream, &b_perspective);
    p_out_cmp_camera->b_perspective = b_perspective;

    if (p_out_cmp_camera->b_perspective) {
        cx_stream_deserialize_float32(p_stream, &p_out_cmp_camera->settings.perspective.vertical_fov);
        cx_stream_deserialize_float32(p_stream, &p_out_cmp_camera->settings.perspective.aspect_ratio);
        cx_stream_deserialize_float32(p_stream, &p_out_cmp_camera->settings.perspective.clip_plane_near);
        cx_stream_deserialize_float32(p_stream, &p_out_cmp_camera->settings.perspective.clip_plane_far);
    } else {
        cx_stream_deserialize_float32(p_stream, &p_out_cmp_camera->settings.orthographic.width);
        cx_stream_deserialize_float32(p_stream, &p_out_cmp_camera->settings.orthographic.height);
        cx_stream_deserialize_float32(p_stream, &p_out_cmp_camera->settings.orthographic.clip_plane_near);
        cx_stream_deserialize_float32(p_stream, &p_out_cmp_camera->settings.orthographic.clip_plane_far);
    }

	return CX_TRUE;
}

void cx_world_get_active_camera(const struct cx_world* p_world, const struct cx_cmp_camera** pp_out) {
	const struct cx_component_pool* p_camera_pool = cx_world_get_component_pool(p_world, &cmp_type_camera);

    if (p_camera_pool->count == 0) {
        *pp_out = CX_NULL;
        return;
    }

	struct cx_cmp_camera* p_cameras = (void*)p_camera_pool->p_dense_components;

    size_t top_priority_idx = 0;

	for (size_t i = 0; i < p_camera_pool->count; ++i) {
        struct cx_cmp_camera* p_camera = &p_cameras[i];

        const struct transform* p_transform =
            cx_world_entity_get_transform_const(p_world, p_camera_pool->p_dense_entities[i]);

        cx_cmp_camera_compute_projection_view_matrix(p_camera, p_transform->world_trs_matrix);

        if (p_camera->priority > p_cameras[top_priority_idx].priority) {
            top_priority_idx = i;
        }
	}

    *pp_out = &p_cameras[top_priority_idx];
}
