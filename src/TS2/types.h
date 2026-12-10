#pragma once

struct cVector
{
    float x, y, z;
};

using cSlice = cVector;

struct cQuaternion
{
    float x, y, z, w;
};

struct cRZRect
{
    int minX, minY, maxX, maxY;
};