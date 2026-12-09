#pragma once
#include <cmath>
#include <array>

struct Vector2 { float x, y; };
struct Vector3 { float x, y, z; };

// Input data for wallhack: entity snapshot
struct PlayerData {
    Vector3 origin;
    int     health;
    int     team;
    bool    alive;
    int     distance; // для отсечения дальних (не используется в фильтре, но полезно)
};

// world -> screen через view matrix (16 float, row-major)
inline bool WorldToScreen(const Vector3& world, Vector2& out,
                          const float* matrix, int width, int height) {
    const float clipX = matrix[0] * world.x + matrix[1] * world.y + matrix[2]  * world.z + matrix[3];
    const float clipY = matrix[4] * world.x + matrix[5] * world.y + matrix[6]  * world.z + matrix[7];
    const float clipZ = matrix[8] * world.x + matrix[9] * world.y + matrix[10] * world.z + matrix[11];
    const float clipW = matrix[12]* world.x + matrix[13]* world.y + matrix[14] * world.z + matrix[15];

    if (clipW < 0.01f) return false;

    const float ndcX = clipX / clipW;
    const float ndcY = clipY / clipW;

    out.x = (width  * 0.5f) * ndcX + (width  * 0.5f);
    out.y = -(height * 0.5f) * ndcY + (height * 0.5f);
    return true;
}