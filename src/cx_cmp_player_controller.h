#ifndef CX_CMP_PLAYER_CONTROLLER_H
#define CX_CMP_PLAYER_CONTROLLER_H

#include "cx_component.h"

extern struct cx_component_type cmp_type_player_controller;

struct cx_cmp_player_controller {
    float speed;
};

int cx_cmp_player_controller_serialize(const void* p_cmp, struct cx_stream* p_stream);
int cx_cmp_player_controller_deserialize(struct cx_stream* p_stream, void* p_out_cmp);

#endif
