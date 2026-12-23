#include <cmath>
#include "engine/base/Coordinate.h"
#include "engine/math/cmath.h"

static float s_aspectRatio = 4.0f / 3.0f;

static float s_ddcWidthScale = 0.8f;

static float s_ddcHeightScale = 0.6f;

static float s_aspectCompensation = 1.0f;

void CoordinateSetAspectRatio(float aspect) {
    s_aspectRatio = aspect;
    s_aspectCompensation = aspect * 0.75f;
    float scale = 1.0f / CMath::sqrt_(aspect * aspect + 1.0f);
    s_ddcHeightScale = scale;
    s_ddcWidthScale = aspect * scale;
}

float CoordinateGetAspectRatio() {
    return s_aspectRatio;
}

float CoordinateGetAspectCompensation() {
    return s_aspectCompensation;
}

void NDCToDDC(float ndcx, float ndcy, float* ddcx, float* ddcy) {
    if (ddcx) {
        *ddcx = s_ddcWidthScale * ndcx;
    }

    if (ddcy) {
        *ddcy = s_ddcHeightScale * ndcy;
    }
}

void DDCToNDC(float ddcx, float ddcy, float* ndcx, float* ndcy) {
    if (ndcx) {
        *ndcx = ddcx / s_ddcWidthScale;
    }

    if (ndcy) {
        *ndcy = ddcy / s_ddcHeightScale;
    }
}

float DDCToNDCWidth(float ddcx) {
    return ddcx / s_ddcWidthScale;
}

float DDCToNDCHeight(float ddcy) {
    return ddcy / s_ddcHeightScale;
}

float NDCToDDCWidth(float ndcx) {
    return s_ddcWidthScale * ndcx;
}

float NDCToDDCHeight(float ndcy) {
    return s_ddcHeightScale * ndcy;
}
