#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <cstdint>
#include <glad/glad.h>
#include "VoxelObject.h"

// Picking state utilisé comme avant
struct PickingState
{
    int hitObject = -1;
    int hitShapeIndex = -1;

    glm::ivec3 hitCell = glm::ivec3(0);
    glm::ivec3 hitFaceDir = glm::ivec3(0);

    float dragDistance = 0.0f;
    glm::vec3 dragHitOffset = glm::vec3(0.0f);
};

class Shader;
struct CameraState;
struct VoxelObject;
struct VoxelWorld;

// Lance un rendu GPU (uPicking=1) et écrit les données dans PickingState
void Picking_Execute(
    PickingState& pick,
    int screenW, int screenH,
    Shader& rayShader,
    const CameraState& cam,
    const glm::vec3& skyColor,
    bool smoothNormals,
    int currentSelectedObject,
    GLuint voxelTex,
    GLuint worldTex,
    GLuint paletteTex,
    GLuint objShapeTex,
    GLuint objMatrixTex,
    GLuint quadVAO);

// Décode l’encodage RGBA → infos picking
void Picking_DecodeHit(
    PickingState& pick,
    uint32_t enc,
    const std::vector<signed char>& objShapeIndices);

// Prépare les infos de drag
void Picking_BeginDrag(
    PickingState& pick,
    const CameraState& cam,
    const std::vector<VoxelObject>& objects);

// Edition voxel (add/remove)
void Picking_ApplyEdit(PickingState& pick,
    VoxelWorld& world,
    std::vector<VoxelObject>& objects,
    const std::vector<signed char>& objShapeIndices,
    int material,
    bool add);

