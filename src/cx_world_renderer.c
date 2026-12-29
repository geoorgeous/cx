#include "cx_asset_cache.h"
#include "cx_cmp_rigidbody.h"
#include "cx_cmp_static_mesh.h"
#include "cx_color.h"
#include "cx_image.h"
#include "cx_mesh_gen.h"
#include "cx_mesh_data.h"
#include "cx_object_id_capturer.h"
#include "cx_render_pass.h"
#include "cx_texture.h"
#include "cx_world.h"
#include "cx_world_renderer.h"
#include "half_edge.h"
#include "material.h"
#include "matrix.h"
#include "physics.h"
#include "quickhull.h"
#include "vector.h"
#include "static_mesh.h"
#include "transform.h"

static struct {
    struct cx_gfx_mesh plane;
    struct cx_gfx_mesh sphere;
    struct cx_gfx_mesh capsule_cap_p0;
    struct cx_gfx_mesh capsule_cap_p1;
    struct cx_gfx_mesh capsule_middle;
} meshes;

static struct cx_gfx_texture texture_white_1x1;
static float color_white[3] = { 1, 1, 1 };
static float collider_transforms[1024][16];
static uint32_t collider_transforms_len;
static struct cx_color color_collider;
static struct cx_color color_rigidbody;

static void cx_world_renderer_init(void);
static void cx_world_renderer_make_entity_collider_trs_plane(
    const struct transform* p_transform,
    const struct physics_plane* p_plane,
    float* p_out_trs);
static void cx_world_renderer_push_collider_shape_render_command_forward_pass_plane(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_plane* p_plane,
    const struct cx_color* p_color);
static void cx_world_renderer_push_collider_shape_render_command_picker_pass_plane(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_plane* p_plane,
    uint32_t object_id);
static void cx_world_renderer_make_entity_collider_trs_sphere(
    const struct transform* p_transform,
    const struct physics_sphere* p_sphere,
    float* p_out_trs);
static void cx_world_renderer_push_collider_shape_render_command_forward_pass_sphere(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_sphere* p_sphere,
    const struct cx_color* p_color);
static void cx_world_renderer_push_collider_shape_render_command_picker_pass_sphere(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_sphere* p_sphere,
    uint32_t object_id);
static void cx_world_renderer_make_entity_collider_trs_capsule(
    const struct transform* p_transform,
    const struct physics_capsule* p_capsule,
    float* p_out_trs_cap_p0,
    float* p_out_trs_cap_p1,
    float* p_out_trs_middle);
static void cx_world_renderer_push_collider_shape_render_command_forward_pass_capsule(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_capsule* p_capsule,
    const struct cx_color* p_color);
static void cx_world_renderer_push_collider_shape_render_command_picker_pass_capsule(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_capsule* p_capsule,
    uint32_t object_id);
static void cx_world_renderer_push_collider_shape_render_command_forward_pass_hull(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_hull* p_hull,
    const struct cx_color* p_color);
static void cx_world_renderer_push_collider_shape_render_command_picker_pass_hull(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_hull* p_hull,
    uint32_t object_id);
static void cx_world_renderer_get_physics_hull_mesh(const struct physics_hull* p_hull, struct cx_gfx_mesh** pp_out);

static struct cx_world_renderer_object_picker_object_data {
    float transform[16];
    uint32_t object_id;
} picker_pass_object_data[1024];

void cx_world_renderer_record_forward_pass_commands(
	const struct cx_world* p_world,
	struct cx_render_command_buffer* p_render_command_buffer) {

	cx_world_renderer_init();

	const struct cx_component_pool* p_static_mesh_pool = cx_world_get_component_pool(p_world, &cmp_type_static_mesh);
	struct cx_cmp_static_mesh* p_static_meshes = (void*)p_static_mesh_pool->p_dense_components;

	for (size_t i = 0; i < p_static_mesh_pool->count; ++i) {
		struct static_mesh* p_static_mesh = cx_asset_cache_acquire(&p_static_meshes[i].asset_ref);

		const struct transform* p_transform =
			cx_world_entity_get_transform_const(p_world, p_static_mesh_pool->p_dense_entities[i]);

		if (!p_static_mesh->b_loaded_device_meshes) {
			static_mesh_load_device_meshes(p_static_mesh);
		}

		for (size_t j = 0; j < p_static_mesh->num_primitives; ++j) {
			const struct cx_gfx_texture* p_gfx_texture = &texture_white_1x1;
			const float* p_color = color_white;
			
			struct cx_asset_ref* p_material_asset_ref = &p_static_mesh->p_primitives_material_asset_refs[j];
			if (cx_asset_ref_is_set(p_material_asset_ref)) {
				struct material* p_material = cx_asset_cache_acquire(p_material_asset_ref);

				if (cx_asset_ref_is_set(&p_material->texture_asset_ref)) {
					struct cx_texture* p_texture = cx_asset_cache_acquire(&p_material->texture_asset_ref);
					cx_texture_load_gfx_texture(p_texture, CX_FALSE);
					p_gfx_texture = &p_texture->gfx_texture_;
				}
				p_color = p_material->color;
			}

			cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
				.p_mesh = &p_static_mesh->p_gfx_meshes[j],
				.p_object_data = p_transform->world_trs_matrix,
				.p_material_data = p_color,
				.p_opaque_resources = { p_gfx_texture },
				.num_opaque_params = 1
			}));
		}
	}

    collider_transforms_len = 0;

    const struct cx_component_pool* p_rigidbody_pool = cx_world_get_component_pool(p_world, &cmp_type_rigidbody);
	struct cx_cmp_rigidbody* p_rigidbodies = (void*)p_rigidbody_pool->p_dense_components;

    for (size_t i = 0; i < p_rigidbody_pool->count; ++i) {
        const struct physics_rigidbody* p_rb = p_rigidbodies[i].p_rigidbody;

        if (p_rb->base.p_collider_ == CX_NULL) {
            continue;
        }

		const struct transform* p_transform =
			cx_world_entity_get_transform_const(p_world, p_rigidbody_pool->p_dense_entities[i]);

        const struct cx_color* p_color = p_rb->base.b_is_rigidbody_ ? &color_rigidbody : &color_collider;

        switch (p_rb->base.p_collider_->type) {
            case PHYSICS_COLLIDER_TYPE_plane: {
                cx_world_renderer_push_collider_shape_render_command_forward_pass_plane(
                    p_render_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_plane,
                    p_color);
                break;
            }

            case PHYSICS_COLLIDER_TYPE_sphere: {
                cx_world_renderer_push_collider_shape_render_command_forward_pass_sphere(
                    p_render_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_sphere,
                    p_color);
                break;
            }

            case PHYSICS_COLLIDER_TYPE_capsule: {
                cx_world_renderer_push_collider_shape_render_command_forward_pass_capsule(
                    p_render_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_capsule,
                    p_color);
                break;
            }

            case PHYSICS_COLLIDER_TYPE_hull: {
                cx_world_renderer_push_collider_shape_render_command_forward_pass_hull(
                    p_render_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_hull,
                    p_color);
                break;
            }

            default: break;
        }
    }
}

void cx_world_renderer_record_picker_pass_commands(
	const struct cx_world* p_world,
	struct cx_render_command_buffer* p_render_command_buffer) {

	const struct cx_component_pool* p_static_mesh_pool = cx_world_get_component_pool(p_world, &cmp_type_static_mesh);
	struct cx_cmp_static_mesh* p_static_meshes = (void*)p_static_mesh_pool->p_dense_components;

	for (size_t i = 0; i < p_static_mesh_pool->count; ++i) {
		struct static_mesh* p_static_mesh = cx_asset_cache_acquire(&p_static_meshes[i].asset_ref);

		const struct transform* p_transform =
			cx_world_entity_get_transform_const(p_world, p_static_mesh_pool->p_dense_entities[i]);

		if (!p_static_mesh->b_loaded_device_meshes) {
			static_mesh_load_device_meshes(p_static_mesh);
		}

		for (size_t j = 0; j < p_static_mesh->num_primitives; ++j) {
            struct cx_world_renderer_object_picker_object_data* p_object_data =
                &picker_pass_object_data[p_render_command_buffer->num];

			matrix_copy(p_transform->world_trs_matrix, p_object_data->transform);

			p_object_data->object_id =
				CX_OBJECT_ID_MAKE(CX_OBJECT_ID_CATEGORY_ENTITY, p_static_mesh_pool->p_dense_entities[i]);

			cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
				.p_mesh = p_static_mesh->p_gfx_meshes + j,
				.p_object_data = p_object_data,
			}));
		}
	}

    const struct cx_component_pool* p_rigidbody_pool = cx_world_get_component_pool(p_world, &cmp_type_rigidbody);
	struct cx_cmp_rigidbody* p_rigidbodies = (void*)p_rigidbody_pool->p_dense_components;

    for (size_t i = 0; i < p_rigidbody_pool->count; ++i) {
        const struct physics_rigidbody* p_rb = p_rigidbodies[i].p_rigidbody;

        if (p_rb->base.p_collider_ == CX_NULL) {
            continue;
        }

        const uint32_t object_id = 
				CX_OBJECT_ID_MAKE(CX_OBJECT_ID_CATEGORY_ENTITY, p_rigidbody_pool->p_dense_entities[i]);

		const struct transform* p_transform =
			cx_world_entity_get_transform_const(p_world, p_rigidbody_pool->p_dense_entities[i]);

        switch (p_rb->base.p_collider_->type) {
            case PHYSICS_COLLIDER_TYPE_plane: {
                cx_world_renderer_push_collider_shape_render_command_picker_pass_plane(
                    p_render_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_plane,
                    object_id);
                break;
            }

            case PHYSICS_COLLIDER_TYPE_sphere: {
                cx_world_renderer_push_collider_shape_render_command_picker_pass_sphere(
                    p_render_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_sphere,
                    object_id);
                break;
            }

            case PHYSICS_COLLIDER_TYPE_capsule: {
                cx_world_renderer_push_collider_shape_render_command_picker_pass_capsule(
                    p_render_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_capsule,
                    object_id);
                break;
            }

            case PHYSICS_COLLIDER_TYPE_hull: {
                cx_world_renderer_push_collider_shape_render_command_picker_pass_hull(
                    p_render_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_hull,
                    object_id);
                break;
            }

            default: break;
        }
    }
}

static void cx_world_renderer_init(void) {
	static int b_done = 0;

	if (b_done) {
		return;
	}

    struct cx_mesh_data mesh_data;

    cx_mesh_gen_quad(0.5f, 0.5f, CX_VEC3(0, 1, 0), &mesh_data);
    cx_gfx_mesh_create(&mesh_data, CX_GFX_BUFFER_USAGE_static, &meshes.plane);
    cx_mesh_gen_free(&mesh_data);

    cx_mesh_gen_sphere(0.5f, 8, 16, &mesh_data);
    cx_gfx_mesh_create(&mesh_data, CX_GFX_BUFFER_USAGE_static, &meshes.sphere);
    cx_mesh_gen_free(&mesh_data);

    cx_mesh_gen_hemisphere(0.5f, 8, 16, &mesh_data);
    cx_gfx_mesh_create(&mesh_data, CX_GFX_BUFFER_USAGE_static, &meshes.capsule_cap_p0);
    cx_mesh_gen_free(&mesh_data);

    cx_mesh_gen_hemisphere(0.5f, 8, 16, &mesh_data);
    cx_gfx_mesh_create(&mesh_data, CX_GFX_BUFFER_USAGE_static, &meshes.capsule_cap_p1);
    cx_mesh_gen_free(&mesh_data);

    cx_mesh_gen_cylinder(0.5f, 0.5f, 0.5f, 16, CX_FALSE, CX_FALSE, &mesh_data);
    cx_gfx_mesh_create(&mesh_data, CX_GFX_BUFFER_USAGE_static, &meshes.capsule_middle);
    cx_mesh_gen_free(&mesh_data);

	uint8_t white_pixel[] = { 0xFF, 0xFF, 0xFF };
	struct cx_image white_image = {
		.width = 1,
		.height = 1,
		.pixel_data_format = {
			.pixel_format = CX_PIXEL_FORMAT_rgb,
			.pixel_type = CX_PIXEL_TYPE_u8
		},
		.p_pixel_data = white_pixel
	};

	cx_gfx_texture_create(&texture_white_1x1, white_image.width, white_image.height, CX_PIXEL_FORMAT_rgb);
	cx_gfx_texture_set_data(&texture_white_1x1, white_image.p_pixel_data, &white_image.pixel_data_format);

    CX_COLOR_R(color_collider) = 0.875f;
    CX_COLOR_G(color_collider) = 0.627f;
    CX_COLOR_B(color_collider) = 0.000f;
    CX_COLOR_A(color_collider) = 1.000f;

    CX_COLOR_R(color_rigidbody) = 0.875f;
    CX_COLOR_G(color_rigidbody) = 0.412f;
    CX_COLOR_B(color_rigidbody) = 0.729f;
    CX_COLOR_A(color_rigidbody) = 1.000f;

	b_done = 1;
}

void cx_world_renderer_make_entity_collider_trs_plane(
    const struct transform* p_transform,
    const struct physics_plane* p_plane,
    float* p_out_trs) {

    float t[3];
    vec3_mul_s(p_plane->normal, p_plane->distance, t);
    vec3_add(p_transform->position, t, t);

    float s[3];
    vec3_set(10.0f, 1.0f, 10.0f, s);

    float r[4];
    quaternion_find_rotation_between(CX_VEC3(0, 1.0f, 0), p_plane->normal, r);
    quaternion_multiply(p_transform->rotation, r, r);
    
    matrix_make_trs(t, r, s, p_out_trs);
}

void cx_world_renderer_push_collider_shape_render_command_forward_pass_plane(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_plane* p_plane,
    const struct cx_color* p_color) {
    
    float* p_collider_trs = collider_transforms[collider_transforms_len++];
    cx_world_renderer_make_entity_collider_trs_plane(p_transform, p_plane, p_collider_trs);
                                                                                                            
    cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
        .p_mesh = &meshes.plane,
        .p_object_data = p_collider_trs,
        .p_material_data = p_color,
		.p_opaque_resources = { &texture_white_1x1 },
		.num_opaque_params = 1
    }));
}

void cx_world_renderer_push_collider_shape_render_command_picker_pass_plane(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_plane* p_plane,
    uint32_t object_id) {
    
    struct cx_world_renderer_object_picker_object_data* p_object_data =
        &picker_pass_object_data[p_render_command_buffer->num];

    cx_world_renderer_make_entity_collider_trs_plane(p_transform, p_plane, p_object_data->transform);
    p_object_data->object_id = object_id;

    cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
        .p_mesh = &meshes.plane,
        .p_object_data = p_object_data,
    }));
}

void cx_world_renderer_make_entity_collider_trs_sphere(
    const struct transform* p_transform,
    const struct physics_sphere* p_sphere,
    float* p_out_trs) {

    float t[3];
    vec3_add(p_transform->position, p_sphere->center, t);

    float s[3];
    vec3_set_s(vec3_major(p_transform->scale), s);
    vec3_mul_s(s, p_sphere->radius * 2, s);

    matrix_make_trs(t, CX_QUATERNION_IDENTITY, s, p_out_trs);
}

void cx_world_renderer_push_collider_shape_render_command_forward_pass_sphere(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_sphere* p_sphere,
    const struct cx_color* p_color) {

    float* p_collider_trs = collider_transforms[collider_transforms_len++];
    cx_world_renderer_make_entity_collider_trs_sphere(p_transform, p_sphere, p_collider_trs);

    cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
        .p_mesh = &meshes.sphere,
        .p_object_data = p_collider_trs,
        .p_material_data = p_color,
		.p_opaque_resources = { &texture_white_1x1 },
		.num_opaque_params = 1
    }));
}

void cx_world_renderer_push_collider_shape_render_command_picker_pass_sphere(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_sphere* p_sphere,
    uint32_t object_id) {
    
    struct cx_world_renderer_object_picker_object_data* p_object_data =
        &picker_pass_object_data[p_render_command_buffer->num];

    cx_world_renderer_make_entity_collider_trs_sphere(p_transform, p_sphere, p_object_data->transform);
    p_object_data->object_id = object_id;

    cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
        .p_mesh = &meshes.sphere,
        .p_object_data = p_object_data,
    }));
}

void cx_world_renderer_make_entity_collider_trs_capsule(
    const struct transform* p_transform,
    const struct physics_capsule* p_capsule,
    float* p_out_trs_cap_p0,
    float* p_out_trs_cap_p1,
    float* p_out_trs_middle) {

    const float r2 = p_capsule->radius * 2;

    float t[3], r[4], s[3];

    quaternion_rotate_vec3(p_transform->rotation, p_capsule->p1, t);
    vec3_add(p_transform->position, t, t);

    vec3_set_s(r2, s);

    quaternion_find_rotation_between(CX_VEC3(0, 1, 0), p_capsule->p1, r);
    quaternion_multiply(p_transform->rotation, r, r);

    matrix_make_trs(t, r, s, p_out_trs_cap_p1);
    
    quaternion_rotate_vec3(p_transform->rotation, p_capsule->p0, t);
    vec3_add(p_transform->position, t, t);

    quaternion_multiply(r, CX_QUATERNION(1, 0, 0, 0), r);

    matrix_make_trs(t, r, s, p_out_trs_cap_p0);
    
    vec3_sub(p_capsule->p1, p_capsule->p0, t);
    const float h = vec3_len(t);
    vec3_mul_s(t, 0.5f, t);
    vec3_add(p_transform->position, t, t);
    vec3_add(p_capsule->p0, t, t);

    vec3_set(r2, h, r2, s);

    matrix_make_trs(t, r, s, p_out_trs_middle);
}

void cx_world_renderer_push_collider_shape_render_command_forward_pass_capsule(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_capsule* p_capsule,
    const struct cx_color* p_color) {

    float* p_collider_cap_p0_trs = collider_transforms[collider_transforms_len++];
    float* p_collider_cap_p1_trs = collider_transforms[collider_transforms_len++];
    float* p_collider_cap_middle_trs = collider_transforms[collider_transforms_len++];
    
    cx_world_renderer_make_entity_collider_trs_capsule(
        p_transform, p_capsule, p_collider_cap_p0_trs, p_collider_cap_p1_trs, p_collider_cap_middle_trs);

    cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
        .p_mesh = &meshes.capsule_cap_p1,
        .p_object_data = p_collider_cap_p1_trs,
        .p_material_data = p_color,
		.p_opaque_resources = { &texture_white_1x1 },
		.num_opaque_params = 1
    }));
    
    cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
        .p_mesh = &meshes.capsule_cap_p0,
        .p_object_data = p_collider_cap_p0_trs,
        .p_material_data = p_color,
		.p_opaque_resources = { &texture_white_1x1 },
		.num_opaque_params = 1
    }));
    
    cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
        .p_mesh = &meshes.capsule_middle,
        .p_object_data = p_collider_cap_middle_trs,
        .p_material_data = p_color,
		.p_opaque_resources = { &texture_white_1x1 },
		.num_opaque_params = 1
    }));
}

void cx_world_renderer_push_collider_shape_render_command_picker_pass_capsule(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_capsule* p_capsule,
    uint32_t object_id) {
    
    struct cx_world_renderer_object_picker_object_data* p_object_data_cap_p0 =
        &picker_pass_object_data[p_render_command_buffer->num + 0];

    struct cx_world_renderer_object_picker_object_data* p_object_data_cap_p1 =
        &picker_pass_object_data[p_render_command_buffer->num + 1];

    struct cx_world_renderer_object_picker_object_data* p_object_data_middle =
        &picker_pass_object_data[p_render_command_buffer->num + 2];

    cx_world_renderer_make_entity_collider_trs_capsule(
        p_transform,
        p_capsule,
        p_object_data_cap_p0->transform,
        p_object_data_cap_p1->transform,
        p_object_data_middle->transform);

    p_object_data_cap_p0->object_id =
    p_object_data_cap_p1->object_id =
    p_object_data_middle->object_id = object_id;

    cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
        .p_mesh = &meshes.sphere,
        .p_object_data = p_object_data_cap_p0,
    }));

    cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
        .p_mesh = &meshes.sphere,
        .p_object_data = p_object_data_cap_p1,
    }));

    cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
        .p_mesh = &meshes.sphere,
        .p_object_data = p_object_data_middle,
    }));
}

void cx_world_renderer_push_collider_shape_render_command_forward_pass_hull(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_hull* p_hull,
    const struct cx_color* p_color) {

    struct cx_gfx_mesh* p_hull_mesh;
    cx_world_renderer_get_physics_hull_mesh(p_hull, &p_hull_mesh);

    cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
        .p_mesh = p_hull_mesh,
        .p_object_data = p_transform->world_trs_matrix,
        .p_material_data = p_color,
		.p_opaque_resources = { &texture_white_1x1 },
		.num_opaque_params = 1
    }));
    
}

void cx_world_renderer_push_collider_shape_render_command_picker_pass_hull(
    struct cx_render_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_hull* p_hull,
    uint32_t object_id) {

    struct cx_gfx_mesh* p_hull_mesh;
    cx_world_renderer_get_physics_hull_mesh(p_hull, &p_hull_mesh);

    struct cx_world_renderer_object_picker_object_data* p_object_data =
        &picker_pass_object_data[p_render_command_buffer->num];

    matrix_copy(p_transform->world_trs_matrix, p_object_data->transform);
    p_object_data->object_id = object_id;

    cx_render_command_buffer_push(p_render_command_buffer, &((struct cx_render_command) {
        .p_mesh = p_hull_mesh,
        .p_object_data = p_object_data,
    }));
}

void cx_world_renderer_get_physics_hull_mesh(const struct physics_hull* p_hull, struct cx_gfx_mesh** pp_out) {
    static struct {
        const struct physics_hull* p_hull;
        struct cx_gfx_mesh mesh;
    } hull_meshes[128];
    static size_t num_hull_meshes;

    for (size_t i = 0; i < num_hull_meshes; ++i) {
        if (hull_meshes[i].p_hull == p_hull) {
            *pp_out = &hull_meshes[i].mesh;
            return;
        }
    }

    hull_meshes[num_hull_meshes].p_hull = p_hull;
    *pp_out = &hull_meshes[num_hull_meshes].mesh;
    num_hull_meshes++;

    struct he_mesh he_mesh;
    quickhull(p_hull->verts.p_buffer_, p_hull->verts.length_, &he_mesh);

    struct cx_mesh_data hull_mesh_data;
    cx_mesh_gen_from_halfedge_mesh(&he_mesh, &hull_mesh_data);
    
    cx_gfx_mesh_create(&hull_mesh_data, CX_GFX_BUFFER_USAGE_static, *pp_out);

    cx_mesh_gen_free(&hull_mesh_data);
}
