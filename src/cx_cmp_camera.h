#ifndef CX_CMP_CAMERA_H
#define CX_CMP_CAMERA_H

#include "cx_component.h"

extern struct cx_component_type cmp_type_camera;

struct cx_cmp_camera {
    uint16_t priority;
    int b_perspective;
    union {
        struct {
            float vertical_fov;
            float aspect_ratio;
            float clip_plane_near;
            float clip_plane_far;
        } perspective;
        struct {
            float width;
            float height;
            float clip_plane_near;
            float clip_plane_far;
        } orthographic;
    } settings;
    float view_matrix[16];
    float projection_view_matrix[16];
};

void cx_cmp_camera_set_perspective(
    struct cx_cmp_camera* p_cmp_camera,
    float vertical_fov,
    float aspect_ratio,
    float clip_plane_near,
    float clip_plane_far);
void cx_cmp_camera_set_orthographic(
    struct cx_cmp_camera* p_cmp_camera,
    float width,
    float height,
    float clip_plane_near,
    float clip_plane_far);
void cx_cmp_camera_compute_projection_matrix(struct cx_cmp_camera* p_cmp_camera);
void cx_cmp_camera_compute_projection_view_matrix(
    struct cx_cmp_camera* p_cmp_camera, const float* p_view_matrix);

int cx_cmp_camera_serialize(const void* p_cmp, struct cx_stream* p_stream);
int cx_cmp_camera_deserialize(struct cx_stream* p_stream, void* p_out_cmp);

struct cx_world;
void cx_world_get_active_camera(const struct cx_world* p_world, const struct cx_cmp_camera** pp_out);

#endif
