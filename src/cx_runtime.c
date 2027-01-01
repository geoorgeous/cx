#include "cx_cmp_camera.h"
#include "cx_cmp_player_controller.h"
#include "cx_cmp_static_mesh.h"
#include "cx_cmp_rigidbody.h"
#include "cx_macro.h"
#include "cx_runtime.h"
#include "cx_world_blueprint.h"
#include "input.h"

void cx_runtime_init(struct cx_runtime* p_runtime, const struct cx_world_blueprint* p_world_blueprint) {
	*p_runtime = (struct cx_runtime) {
        .p_world_blueprint = p_world_blueprint
    };

    struct cx_component_pool_def world_component_pool_defs[] = {
        { &cmp_type_camera,            4 },
        { &cmp_type_player_controller, 4 },
		{ &cmp_type_static_mesh,       CX_WORLD_MAX_ENTITIES },
		{ &cmp_type_rigidbody,         512 }
	};

	cx_world_init(&p_runtime->world, world_component_pool_defs, CX_ARRAY_LEN(world_component_pool_defs));
    cx_world_instantiate_blueprint(&p_runtime->world, &p_runtime->p_world_blueprint->root);

	physics_world_init(&p_runtime->physics_world);
	physics_world_add_solver(&p_runtime->physics_world, physics_collision_solver_impulse);
	physics_world_add_solver(&p_runtime->physics_world, physics_collision_solver_smooth_positions);
}

void cx_runtime_shutdown(struct cx_runtime* p_runtime) {
    cx_world_free(&p_runtime->world);
    physics_world_destroy(&p_runtime->physics_world);
    *p_runtime = (struct cx_runtime){0};
}

void cx_runtime_update(struct cx_runtime* p_runtime, double dt_seconds) {
	const struct cx_component_pool* p_player_controller_pool =
        cx_world_get_component_pool(&p_runtime->world, &cmp_type_player_controller);
	const struct cx_cmp_player_controller* p_player_controllers = (void*)p_player_controller_pool->p_dense_components;

	for (size_t i = 0; i < p_player_controller_pool->count; ++i) {
        const struct cx_cmp_player_controller* p_player_controller = &p_player_controllers[i];
        const struct transform* p_transform =
            cx_world_entity_get_transform_const(&p_runtime->world, p_player_controller_pool->p_dense_entities[i]);

        // todo: move transform relative to local axes
    }

	cx_world_compute_transforms(&p_runtime->world);

    physics_world_step(&p_runtime->physics_world, (float)dt_seconds);
}
