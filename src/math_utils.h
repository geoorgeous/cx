#ifndef MATH_UTILS_H
#define MATH_UTILS_H

#include <float.h>
#include <math.h>

#define FLT_CMP(A, B) (fabsf(A - B) < FLT_EPSILON)
#define FLT_ISZERO(A) (fabsf(A) < FLT_EPSILON)
#define DBL_CMP(A, B) (fabs(A - B) < DBL_EPSILON)
#define DBL_ISZERO(A) (fabs(A) < DBL_EPSILON)

#define CX_MIN(A, B) (((A) < (B)) ? (A) : (B))
#define CX_MAX(A, B) (((A) > (B)) ? (A) : (B))

#define CX_MATH_PI       3.14159265358979323846f
#define CX_MATH_PI_DBL   3.14159265358979323846
#define CX_MATH_TAU      6.28318530717958647692f
#define CX_MATH_TAU_DBL  6.28318530717958647692

#define CX_MATH_MIN(A, B) ((A) > (B) ? (B) : (A))
#define CX_MATH_MAX(A, B) ((A) < (B) ? (B) : (A))

#include <stdint.h>

int ray_plane_intersection(const float* p_ray_origin, const float* p_ray_dir, const float* p_plane_norm, float plane_offset, float* p_result);

void compute_compliment_axes(const float* p_forward, float* p_side, float* p_up);

float randf(void);

float segment_point_dist_sq(const float* p_p0, const float* p_p1, const float* p_q);

int signf(float x);

float clampf(const float x, const float min, const float max);

uint32_t next_pow2_uint32(uint32_t x);

#endif
