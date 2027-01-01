#ifndef CX_RUNTIME_H
#define CX_RUNTIME_H

#include "cx_world.h"
#include "physics.h"

struct cx_world_blueprint;

struct cx_runtime {
    const struct cx_world_blueprint* p_world_blueprint;
    struct cx_world world;
    struct physics_world physics_world;
};

void cx_runtime_init(struct cx_runtime* p_runtime, const struct cx_world_blueprint* p_world_blueprint);
void cx_runtime_shutdown(struct cx_runtime* p_runtime);
void cx_runtime_update(struct cx_runtime* p_runtime, double dt_seconds);

#endif
