#include "cx_asset_cache.h"
#include "cx_cmp_rigidbody.h"
#include "cx_cmp_static_mesh.h"
#include "cx_gfx_mesh.h"
#include "cx_material.h"
#include "cx_mesh_gen.h"
#include "cx_mesh_data.h"
#include "cx_object_id_capturer.h"
#include "cx_render_draw_command.h"
#include "cx_shader.h"
#include "cx_world.h"
#include "cx_world_renderer.h"
#include "half_edge.h"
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

static struct cx_gfx_shader_program_input_block draw_shader_program_input_set_blocks[1024];
static uint32_t num_draw_shader_program_input_set_blocks;

static float collider_transforms[1024][16];
static uint32_t num_collider_transforms;

static struct cx_world_renderer_object_picker_object_data {
    float transform[16];
    uint32_t object_id;
} picker_pass_object_data[1024];
static uint32_t num_picker_pass_object_data;

static struct cx_asset_ref g_object_id_shader_asset_ref;

static struct cx_material material_physics_collider;
static struct cx_material material_physics_rigidbody;

static void cx_world_renderer_init(void);
void cx_world_renderer_push_forward_pass_command(
	struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
	const float* p_trs,
	struct cx_material* p_material,
	const struct cx_gfx_mesh* p_mesh);
void cx_world_renderer_push_object_id_pass_command(
	struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
	const float* p_trs,
	uint32_t object_id,
	const struct cx_gfx_mesh* p_mesh);
static void cx_world_renderer_make_entity_collider_trs_plane(
    const struct transform* p_transform,
    const struct physics_plane* p_plane,
    float* p_out_trs);
static void cx_world_renderer_push_collider_shape_render_command_forward_pass_plane(
    struct cx_render_draw_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_plane* p_plane,
    struct cx_material* p_material);
static void cx_world_renderer_push_collider_shape_render_command_picker_pass_plane(
    struct cx_render_draw_command_buffer* p_render_command_buffer,
    const struct transform* p_transform,
    const struct physics_plane* p_plane,
    uint32_t object_id);
static void cx_world_renderer_make_entity_collider_trs_sphere(
    const struct transform* p_transform,
    const struct physics_sphere* p_sphere,
    float* p_out_trs);
static void cx_world_renderer_push_collider_shape_render_command_forward_pass_sphere(
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_sphere* p_sphere,
    struct cx_material* p_material);
static void cx_world_renderer_push_collider_shape_render_command_picker_pass_sphere(
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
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
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_capsule* p_capsule,
    struct cx_material* p_material);
static void cx_world_renderer_push_collider_shape_render_command_picker_pass_capsule(
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_capsule* p_capsule,
    uint32_t object_id);
static void cx_world_renderer_push_collider_shape_render_command_forward_pass_hull(
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_hull* p_hull,
    struct cx_material* p_material);
static void cx_world_renderer_push_collider_shape_render_command_picker_pass_hull(
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_hull* p_hull,
    uint32_t object_id);
static void cx_world_renderer_get_physics_hull_mesh(const struct physics_hull* p_hull, struct cx_gfx_mesh** pp_out);

void cx_world_renderer_record_draw_commands_lit(
	const struct cx_world* p_world,
	struct cx_render_draw_command_buffer* p_render_draw_command_buffer) {

	cx_world_renderer_init();

	num_draw_shader_program_input_set_blocks = 0;

	const struct cx_component_pool* p_static_mesh_pool = cx_world_get_component_pool(p_world, &cmp_type_static_mesh);
	struct cx_cmp_static_mesh* p_static_meshes = (void*)p_static_mesh_pool->p_dense_components;

	for (size_t i = 0; i < p_static_mesh_pool->count; ++i) {
		struct static_mesh* p_static_mesh = cx_asset_cache_acquire(&p_static_meshes[i].asset_ref);

		if (!p_static_mesh->b_loaded_device_meshes) {
			static_mesh_load_device_meshes(p_static_mesh);
		}

		const struct transform* p_transform =
			cx_world_entity_get_transform_const(p_world, p_static_mesh_pool->p_dense_entities[i]);

		struct cx_gfx_shader_program_input_block* p_input_block =
			&draw_shader_program_input_set_blocks[num_draw_shader_program_input_set_blocks++];

		p_input_block->s_name = "blk_object";
		p_input_block->p_data = p_transform->world_trs_matrix;
		p_input_block->size = sizeof(p_transform->world_trs_matrix);

		for (size_t j = 0; j < p_static_mesh->num_primitives; ++j) {
			struct cx_asset_ref* p_material_asset_ref = &p_static_mesh->p_primitives_material_asset_refs[j];
			struct cx_material* p_material = cx_asset_cache_acquire(p_material_asset_ref);
			struct cx_shader* p_pipeline_shader = cx_asset_cache_acquire(&p_material->pipeline_shader_asset_ref);

			struct cx_render_draw_command draw_command = {
				.pipeline = {
					.p_shader = p_pipeline_shader,
					.state = p_material->pipeline_state
				},
				.material_input_set = p_material->shader_program_input_set,
				.draw_input_set = {
					.p_blocks = p_input_block,
					.num_blocks = 1
				},
				.p_mesh = &p_static_mesh->p_gfx_meshes[j]
			};

			cx_render_draw_command_buffer_push(p_render_draw_command_buffer, &draw_command);
		}
	}

    num_collider_transforms = 0;

    const struct cx_component_pool* p_rigidbody_pool = cx_world_get_component_pool(p_world, &cmp_type_rigidbody);
	struct cx_cmp_rigidbody* p_rigidbodies = (void*)p_rigidbody_pool->p_dense_components;

    for (size_t i = 0; i < p_rigidbody_pool->count; ++i) {
        const struct physics_rigidbody* p_rb = p_rigidbodies[i].p_rigidbody;

        if (p_rb->base.p_collider_ == CX_NULL) {
            continue;
        }

		const struct transform* p_transform =
			cx_world_entity_get_transform_const(p_world, p_rigidbody_pool->p_dense_entities[i]);

        struct cx_material* p_material =
			p_rb->base.b_is_rigidbody_ ? &material_physics_rigidbody : &material_physics_collider;

        switch (p_rb->base.p_collider_->type) {
            case PHYSICS_COLLIDER_TYPE_plane: {
                cx_world_renderer_push_collider_shape_render_command_forward_pass_plane(
                    p_render_draw_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_plane,
                    p_material);
                break;
            }

            case PHYSICS_COLLIDER_TYPE_sphere: {
                cx_world_renderer_push_collider_shape_render_command_forward_pass_sphere(
                    p_render_draw_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_sphere,
                    p_material);
                break;
            }

            case PHYSICS_COLLIDER_TYPE_capsule: {
                cx_world_renderer_push_collider_shape_render_command_forward_pass_capsule(
                    p_render_draw_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_capsule,
                    p_material);
                break;
            }

            case PHYSICS_COLLIDER_TYPE_hull: {
                cx_world_renderer_push_collider_shape_render_command_forward_pass_hull(
                    p_render_draw_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_hull,
                    p_material);
                break;
            }

            default: break;
        }
    }
}

void cx_world_renderer_record_draw_commands_object_id(
	const struct cx_world* p_world,
	struct cx_render_draw_command_buffer* p_render_draw_command_buffer) {

	cx_world_renderer_init();

	if (!cx_asset_ref_is_set(&g_object_id_shader_asset_ref)) {
		cx_asset_cache_find_by_name(CX_ASSET_TYPE_SHADER, "shader_object_id", &g_object_id_shader_asset_ref);
	}

	struct cx_shader* p_shader = cx_asset_cache_acquire(&g_object_id_shader_asset_ref);

	num_picker_pass_object_data = 0;
	num_draw_shader_program_input_set_blocks = 0;

	const struct cx_component_pool* p_static_mesh_pool = cx_world_get_component_pool(p_world, &cmp_type_static_mesh);
	struct cx_cmp_static_mesh* p_static_meshes = (void*)p_static_mesh_pool->p_dense_components;

	for (size_t i = 0; i < p_static_mesh_pool->count; ++i) {
		struct static_mesh* p_static_mesh = cx_asset_cache_acquire(&p_static_meshes[i].asset_ref);

		if (!p_static_mesh->b_loaded_device_meshes) {
			static_mesh_load_device_meshes(p_static_mesh);
		}

		struct cx_world_renderer_object_picker_object_data* p_object_data =
			&picker_pass_object_data[num_picker_pass_object_data++];

		struct cx_gfx_shader_program_input_block* p_input_block =
			&draw_shader_program_input_set_blocks[num_draw_shader_program_input_set_blocks++];

		p_input_block->s_name = "blk_object";
		p_input_block->p_data = p_object_data;
		p_input_block->size = sizeof(*p_object_data);

		const struct transform* p_transform =
			cx_world_entity_get_transform_const(p_world, p_static_mesh_pool->p_dense_entities[i]);

		matrix_copy(p_transform->world_trs_matrix, p_object_data->transform);

		p_object_data->object_id =
			CX_OBJECT_ID_MAKE(CX_OBJECT_ID_CATEGORY_ENTITY, p_static_mesh_pool->p_dense_entities[i]);

		for (size_t j = 0; j < p_static_mesh->num_primitives; ++j) {
			struct cx_render_draw_command draw_command = {
				.pipeline = {
					.p_shader = p_shader,
					.state = {
						.flags =
							CX_RENDER_PIPELINE_FLAG_depth_test_enabled |
							CX_RENDER_PIPELINE_FLAG_depth_writes_enabled,
						.depth_test_func = CX_DEPTH_TEST_FUNC_always,
						.cull_mode = CX_CULL_MODE_back
					}
				},
				.draw_input_set = {
					.p_blocks = p_input_block,
					.num_blocks = 1
				},
				.p_mesh = &p_static_mesh->p_gfx_meshes[j]
			};
			cx_render_draw_command_buffer_push(p_render_draw_command_buffer, &draw_command);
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
                    p_render_draw_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_plane,
                    object_id);
                break;
            }

            case PHYSICS_COLLIDER_TYPE_sphere: {
                cx_world_renderer_push_collider_shape_render_command_picker_pass_sphere(
                    p_render_draw_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_sphere,
                    object_id);
                break;
            }

            case PHYSICS_COLLIDER_TYPE_capsule: {
                cx_world_renderer_push_collider_shape_render_command_picker_pass_capsule(
                    p_render_draw_command_buffer,
                    p_transform,
                    &p_rb->base.p_collider_->shape.as_capsule,
                    object_id);
                break;
            }

            case PHYSICS_COLLIDER_TYPE_hull: {
                cx_world_renderer_push_collider_shape_render_command_picker_pass_hull(
                    p_render_draw_command_buffer,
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
	static int b_done = CX_FALSE;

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

	struct cx_asset_ref material_shader_asset_ref;
	cx_asset_cache_find_by_name(CX_ASSET_TYPE_SHADER, "shader_flat", &material_shader_asset_ref);

	struct cx_render_pipeline_state render_pipeline_state = {
		.flags =
			CX_RENDER_PIPELINE_FLAG_depth_test_enabled |
			CX_RENDER_PIPELINE_FLAG_depth_writes_enabled,
		.depth_test_func = CX_DEPTH_TEST_FUNC_less,
		.cull_mode = CX_CULL_MODE_back
	};

	struct cx_material_block_member_info block_member_info = {
		.s_name = "u_color",
		.type = CX_GFX_SHADER_PROGRAM_VALUE_TYPE_ivec3
	};

	struct cx_material_block_info block_info = {
		.s_name = "blk_material_properties",
		.p_members = &block_member_info,
		.num_members = 1
	};

	struct cx_material_property_info material_property_info = {
		.p_blocks = &block_info,
		.num_blocks = 1
	};

	cx_material_create(
		&material_shader_asset_ref,
		&render_pipeline_state,
		&material_property_info,
		&material_physics_collider);

	cx_material_set_block_member(
		&material_physics_collider,
		"blk_material_properties",
		"u_color",
		CX_VEC(0.875f, 0.627f, 0, 1.0f));

	cx_material_create(
		&material_shader_asset_ref,
		&render_pipeline_state,
		&material_property_info,
		&material_physics_rigidbody);

	cx_material_set_block_member(
		&material_physics_rigidbody,
		"blk_material_properties",
		"u_color",
		CX_VEC(0.875f, 0.412f, 0.729f, 1.0f));

	b_done = CX_TRUE;
}

void cx_world_renderer_push_forward_pass_command(
	struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
	const float* p_trs,
	struct cx_material* p_material,
	const struct cx_gfx_mesh* p_mesh) {

	struct cx_shader* p_pipeline_shader =
		cx_asset_cache_acquire(&p_material->pipeline_shader_asset_ref);

	struct cx_gfx_shader_program_input_block* p_input_block =
		&draw_shader_program_input_set_blocks[num_draw_shader_program_input_set_blocks++];

	float* collider_trs = collider_transforms[num_collider_transforms++];

	p_input_block->s_name = "blk_object";
	p_input_block->p_data = collider_trs;
	p_input_block->size = sizeof(float) * 16;

	matrix_copy(p_trs, collider_trs);

	struct cx_render_draw_command draw_command = {
		.pipeline = {
			.p_shader = p_pipeline_shader,
			.state = p_material->pipeline_state
		},
		.material_input_set = p_material->shader_program_input_set,
		.draw_input_set = {
			.p_blocks = p_input_block,
			.num_blocks = 1
		},
		.p_mesh = p_mesh
	};
	cx_render_draw_command_buffer_push(p_render_draw_command_buffer, &draw_command);
}

void cx_world_renderer_push_object_id_pass_command(
	struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
	const float* p_trs,
	uint32_t object_id,
	const struct cx_gfx_mesh* p_mesh) {

	struct cx_shader* p_shader = cx_asset_cache_acquire(&g_object_id_shader_asset_ref);

    struct cx_world_renderer_object_picker_object_data* p_object_data =
        &picker_pass_object_data[num_picker_pass_object_data++];

	struct cx_gfx_shader_program_input_block* p_input_block =
		&draw_shader_program_input_set_blocks[num_draw_shader_program_input_set_blocks++];

	p_input_block->s_name = "blk_object";
	p_input_block->p_data = p_object_data;
	p_input_block->size = sizeof(*p_object_data);

	matrix_copy(p_trs, p_object_data->transform);
    p_object_data->object_id = object_id;

	struct cx_render_draw_command draw_command = {
		.pipeline = {
			.p_shader = p_shader,
			.state = {
				.flags =
					CX_RENDER_PIPELINE_FLAG_depth_test_enabled |
					CX_RENDER_PIPELINE_FLAG_depth_writes_enabled,
				.depth_test_func = CX_DEPTH_TEST_FUNC_always,
				.cull_mode = CX_CULL_MODE_back
			}
		},
		.draw_input_set = {
			.p_blocks = p_input_block,
			.num_blocks = 1
		},
		.p_mesh = p_mesh
	};
	cx_render_draw_command_buffer_push(p_render_draw_command_buffer, &draw_command);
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
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_plane* p_plane,
    struct cx_material* p_material) {
    
    float collider_trs[16];
    cx_world_renderer_make_entity_collider_trs_plane(p_transform, p_plane, collider_trs);
    
	cx_world_renderer_push_forward_pass_command(
		p_render_draw_command_buffer, collider_trs, p_material, &meshes.plane);
}

void cx_world_renderer_push_collider_shape_render_command_picker_pass_plane(
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_plane* p_plane,
    uint32_t object_id) {
    
	float collider_trs[16];
    cx_world_renderer_make_entity_collider_trs_plane(p_transform, p_plane, collider_trs);

	cx_world_renderer_push_object_id_pass_command(
		p_render_draw_command_buffer, collider_trs, object_id, &meshes.plane);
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
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_sphere* p_sphere,
    struct cx_material* p_material) {

    float collider_trs[16];
    cx_world_renderer_make_entity_collider_trs_sphere(p_transform, p_sphere, collider_trs);
    
	cx_world_renderer_push_forward_pass_command(
		p_render_draw_command_buffer, collider_trs, p_material, &meshes.sphere);
}

void cx_world_renderer_push_collider_shape_render_command_picker_pass_sphere(
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_sphere* p_sphere,
    uint32_t object_id) {
    
	float collider_trs[16];
    cx_world_renderer_make_entity_collider_trs_sphere(p_transform, p_sphere, collider_trs);

	cx_world_renderer_push_object_id_pass_command(
		p_render_draw_command_buffer, collider_trs, object_id, &meshes.sphere);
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
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_capsule* p_capsule,
    struct cx_material* p_material) {

    float collider_cap_p0_trs[16];
    float collider_cap_p1_trs[16];
    float collider_middle_trs[16];
    
    cx_world_renderer_make_entity_collider_trs_capsule(
		p_transform, p_capsule, collider_cap_p0_trs, collider_cap_p1_trs, collider_middle_trs);
    
	cx_world_renderer_push_forward_pass_command(
		p_render_draw_command_buffer, collider_cap_p0_trs, p_material, &meshes.capsule_cap_p0);

	cx_world_renderer_push_forward_pass_command(
		p_render_draw_command_buffer, collider_cap_p1_trs, p_material, &meshes.capsule_cap_p1);

	cx_world_renderer_push_forward_pass_command(
		p_render_draw_command_buffer, collider_middle_trs, p_material, &meshes.capsule_middle);
}

void cx_world_renderer_push_collider_shape_render_command_picker_pass_capsule(
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_capsule* p_capsule,
    uint32_t object_id) {

    float collider_cap_p0_trs[16];
    float collider_cap_p1_trs[16];
    float collider_middle_trs[16];
    
    cx_world_renderer_make_entity_collider_trs_capsule(
		p_transform, p_capsule, collider_cap_p0_trs, collider_cap_p1_trs, collider_middle_trs);

	cx_world_renderer_push_object_id_pass_command(
		p_render_draw_command_buffer, collider_cap_p0_trs, object_id, &meshes.capsule_cap_p0);

	cx_world_renderer_push_object_id_pass_command(
		p_render_draw_command_buffer, collider_cap_p1_trs, object_id, &meshes.capsule_cap_p1);

	cx_world_renderer_push_object_id_pass_command(
		p_render_draw_command_buffer, collider_middle_trs, object_id, &meshes.capsule_middle);
}

void cx_world_renderer_push_collider_shape_render_command_forward_pass_hull(
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_hull* p_hull,
    struct cx_material* p_material) {

    struct cx_gfx_mesh* p_hull_mesh;
    cx_world_renderer_get_physics_hull_mesh(p_hull, &p_hull_mesh);

	cx_world_renderer_push_forward_pass_command(
		p_render_draw_command_buffer, p_transform->world_trs_matrix, p_material, p_hull_mesh);
}

void cx_world_renderer_push_collider_shape_render_command_picker_pass_hull(
    struct cx_render_draw_command_buffer* p_render_draw_command_buffer,
    const struct transform* p_transform,
    const struct physics_hull* p_hull,
    uint32_t object_id) {

    struct cx_gfx_mesh* p_hull_mesh;
    cx_world_renderer_get_physics_hull_mesh(p_hull, &p_hull_mesh);

	cx_world_renderer_push_object_id_pass_command(
		p_render_draw_command_buffer, p_transform->world_trs_matrix, object_id, p_hull_mesh);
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
