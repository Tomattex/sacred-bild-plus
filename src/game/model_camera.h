#pragma once
#include "game/quad_batch.h"
#include "game/resolution.h"

#include <ddraw.h>
#include <d3d.h>

#include <cmath>

// From the 3D models' space (x to the right, y into the screen, z up, the ground at 0) to the screen: the view and the projection the
// models were drawn with.
struct ModelCamera
{
    float m[4][2];              // what x, y, z and 1 add to the screen's x and y

    explicit ModelCamera(IDirect3DDevice7* device)
    {
        D3DMATRIX view, projection;
        device->GetTransform(D3DTRANSFORMSTATE_VIEW, &view);
        device->GetTransform(D3DTRANSFORMSTATE_PROJECTION, &projection);
        const float* v = &view._11;
        const float* p = &projection._11;
        const float half[2] = {Resolution::width() / 2.0f, -Resolution::height() / 2.0f};
        for (int row = 0; row < 4; ++row)
        {
            for (int axis = 0; axis < 2; ++axis)
            {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k)
                {
                    sum += v[row * 4 + k] * p[k * 4 + axis];
                }
                m[row][axis] = sum * half[axis] + (row == 3 ? std::fabs(half[axis]) : 0.0f);
            }
        }
    }
    QuadBatch::Point operator()(float x, float y, float z) const
    {
        return {x * m[0][0] + y * m[1][0] + z * m[2][0] + m[3][0], x * m[0][1] + y * m[1][1] + z * m[2][1] + m[3][1]};
    }
};
