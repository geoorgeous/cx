#include "cx_cmp_player_controller.h"
#include "cx_stream_serialization.h"
#include "cx_macro.h"

struct cx_component_type cmp_type_player_controller = {
	.s_name = "player_controller",
	.f_serialize = cx_cmp_player_controller_serialize,
	.f_deserialize = cx_cmp_player_controller_deserialize,
	.size = sizeof(struct cx_cmp_player_controller),
	.alignment = CX_ALIGNOF(struct cx_cmp_player_controller)
};

int cx_cmp_player_controller_serialize(const void* p_cmp, struct cx_stream* p_stream) {
    const struct cx_cmp_player_controller* p_cmp_player_controller = p_cmp;
    cx_stream_serialize_float32(p_stream, p_cmp_player_controller->speed);
    return CX_TRUE;
}

int cx_cmp_player_controller_deserialize(struct cx_stream* p_stream, void* p_out_cmp) {
    struct cx_cmp_player_controller* p_cmp_player_controller = p_out_cmp;
    cx_stream_deserialize_float32(p_stream, &p_cmp_player_controller->speed);
    return CX_TRUE;
}
