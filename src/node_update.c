#include "actor_lists.h"

/* guess: the caller at 0x80079AC0 passes a game object with its pose at 8. */
typedef struct PosedObject {
    int id;
    int unk4;
    Pose pose;
} PosedObject;

extern float sqrtf(float value);

/*
 * scaled gets base stretched along two axes to fit the slope; placed gets a
 * frame made of right, forward and up at position, raised by height.
 */
void func_80011A60(const Vec3 position, float height, const Vec3 up, const Vec3 forward,
                   const Mat4 base, Node *scaled, Node *placed)
{
    float scaleX, scaleY;
    Mat4 m;
    int i;
    Vec3 right;

    if (scaled != 0) {
        scaleX = up[0] / up[2];
        scaleX = sqrtf(scaleX * scaleX + 1.0f);
        scaleY = 1.0f / forward[1];
        m[0][0] = base[0][0]; m[0][1] = base[0][1]; m[0][2] = base[0][2]; m[0][3] = base[0][3];
        m[1][0] = base[1][0]; m[1][1] = base[1][1]; m[1][2] = base[1][2]; m[1][3] = base[1][3];
        m[2][0] = base[2][0]; m[2][1] = base[2][1]; m[2][2] = base[2][2]; m[2][3] = base[2][3];
        m[3][0] = base[3][0]; m[3][1] = base[3][1]; m[3][2] = base[3][2]; m[3][3] = base[3][3];
        m[3][0] = 0.0f;
        m[3][1] = 0.0f;
        m[3][2] = 0.0f;
        for (i = 0; i < 3; i++) {
            m[i][0] *= scaleX;
            m[i][1] *= scaleY;
        }
        func_80011378(scaled, m);
    }
    if (placed != 0) {
        vec3Cross(right, forward, up);
        m[0][0] = right[0];
        m[0][1] = right[1];
        m[0][2] = right[2];
        m[1][0] = forward[0];
        m[1][1] = forward[1];
        m[1][2] = forward[2];
        m[2][0] = up[0];
        m[2][1] = up[1];
        m[2][2] = up[2];
        m[0][3] = 0.0f;
        m[1][3] = 0.0f;
        m[2][3] = 0.0f;
        m[3][3] = 1.0f;
        m[3][0] = position[0];
        m[3][1] = position[1];
        m[3][2] = position[2] + height;
        func_80011378(placed, m);
    }
}

void func_80011C74(const Vec3 position, const Vec3 up, const Vec3 forward,
                   const Mat4 base, Node *scaled, Node *placed)
{
    func_80011A60(position, 0.5f, up, forward, base, scaled, placed);
}

void func_80011CC0(Node *node, const PosedObject *object, float z)
{
    float scaleX, scaleY;
    Mat4 m;
    Pose pose;

    if (node != 0) {
        pose.position[0] = object->pose.position[0];
        pose.position[1] = object->pose.position[1];
        pose.position[2] = object->pose.position[2];
        pose.angles[0] = object->pose.angles[0];
        pose.angles[1] = object->pose.angles[1];
        pose.angles[2] = object->pose.angles[2];
        pose.position[2] = z + 0.3;
        func_80010B54(m, &pose);
        scaleX = scaleY = 1.2f;
        func_80010FB4(m, scaleX, scaleY, 1.0f, m);
        func_80011378(node, m);
    }
}
