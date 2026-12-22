#pragma once

#include "Math/Matrix44.h"
#include "Math/AABB.h"
#include "Math/vec3.h"
#include "Math/vec4.h"

namespace tzw
{
struct RenderViewData
{
    Matrix44 projection;
    Matrix44 cameraTransform;
    Matrix44 viewProjection;
    Matrix44 inverseViewProjection;
    vec3 cameraPosition;
    vec3 cameraDirection;
    vec4 cameraInfo;
    vec3 sunDirection;
    vec3 sunColor;
    float iblIntensity = 1.f;
};

struct PointLightRenderProxy
{
    vec3 position;
    float radius;
    vec3 color;
    AABB bounds;
};
}
