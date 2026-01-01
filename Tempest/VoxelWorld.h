#pragma once
#pragma once
#include <vector>
#include <cstdint>
#include <glm/glm.hpp>
#include <glad/glad.h>

constexpr int VOXEL_RES = 64;
constexpr int VOXEL_SHAPES = 32;
constexpr int VOXELS_PER_SHAPE = VOXEL_RES * VOXEL_RES * VOXEL_RES;
constexpr int VOXEL_DEPTH = VOXEL_RES * VOXEL_SHAPES;

struct VoxelWorld
{
    std::vector<std::uint8_t> data;   // voxelData (64x64x64 per shape stacked in Z)
    GLuint texture3D = 0;             // voxelTex GPU

    // NEW: per-shape fitted dimensions / offsets
    glm::ivec3 shapeDims[VOXEL_SHAPES];    // e.g. (64,64,64) or fitted (20,12,8)
    glm::ivec3 shapeOffsets[VOXEL_SHAPES]; // where the fitted block lives in 0..63

    // NEW: GPU texture for shape info
    GLuint shapeInfoTex = 0;
};

// Création du voxel world + texture
void VoxelWorld_Init(VoxelWorld& world);

// Accès / modification
void VoxelWorld_SetVoxel(VoxelWorld& world,
    int shapeIndex,
    const glm::ivec3& cell,
    std::uint8_t mat);

// Upload vers GPU (appelé après modifications)
void VoxelWorld_Upload(const VoxelWorld& world);

// Génération aléatoire (même logique que ton Main.cpp)
void VoxelWorld_GenerateRandom(VoxelWorld& world);

bool VoxelWorld_SaveShapeAsPrefab(VoxelWorld& world,
    int shapeIndex,
    const char* filepath);

bool VoxelWorld_LoadShapeFromPrefab(VoxelWorld& world,
    int shapeIndex,
    const char* filepath);

void VoxelWorld_MakeCube(VoxelWorld& world,
    int shapeIndex,
    float relativeSize,
    std::uint8_t mat);

void VoxelWorld_GenerateCubes(VoxelWorld& world);


// -----------------------------------------------------------------------------
// API à implémenter dans VoxelWorld.[h/cpp] (on s'en occupera après)
// -----------------------------------------------------------------------------
bool VoxelWorld_SaveShapeAsPrefab(VoxelWorld& world,
    int shapeIndex,
    const char* filepath);
bool VoxelWorld_LoadShapeFromPrefab(VoxelWorld& world,
    int shapeIndex,
    const char* filepath);

// -----------------------------------------------------------------------------
// NEW : API pour récupérer / réécrire le volume de la shape
// (à implémenter dans VoxelWorld.[h/cpp] selon TA représentation réelle)
// -----------------------------------------------------------------------------
bool VoxelWorld_GetShapeVolumeForEdit(
    VoxelWorld& world,
    int shapeIndex,
    glm::ivec3& outDim,
    std::vector<std::uint8_t>& outData,
    float& outVoxelWorldSize);

void VoxelWorld_ApplyFittedShapeVolume(
    VoxelWorld& world,
    int shapeIndex,
    const glm::ivec3& newDim,
    const std::vector<std::uint8_t>& newData);


void VoxelWorld_UploadShapeInfo(VoxelWorld& world);


bool VoxelWorld_EnsureCellInBounds(
    VoxelWorld& world,
    int shapeIndex,
    const glm::ivec3& cellLocal);