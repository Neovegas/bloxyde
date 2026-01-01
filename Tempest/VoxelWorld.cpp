#pragma once
#include "VoxelWorld.h"
#include <glm/glm.hpp>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <cstdint>
#include <vector>
#include <iostream>
#include <cstring> // memcpy

static float rand01()
{
    return std::rand() / float(RAND_MAX);
}

void VoxelWorld_Init(VoxelWorld& world)
{
    // data = toutes les shapes à la suite
    world.data.resize(VOXELS_PER_SHAPE * VOXEL_SHAPES, 0);

    for (int s = 0; s < VOXEL_SHAPES; ++s)
    {
        world.shapeDims[s] = glm::ivec3(VOXEL_RES); // default full 64³
        world.shapeOffsets[s] = glm::ivec3(0);         // starts at (0,0,0)
    }

    glGenTextures(1, &world.texture3D);
    glBindTexture(GL_TEXTURE_3D, world.texture3D);

    glTexImage3D(GL_TEXTURE_3D, 0, GL_R8UI,
        VOXEL_RES, VOXEL_RES, VOXEL_DEPTH,
        0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, world.data.data());

    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
}

void VoxelWorld_SetVoxel(VoxelWorld& world,
    int shapeIndex,
    const glm::ivec3& cell,
    std::uint8_t mat)
{
    if (shapeIndex < 0 || shapeIndex >= VOXEL_SHAPES)
        return;

    if (cell.x < 0 || cell.x >= VOXEL_RES ||
        cell.y < 0 || cell.y >= VOXEL_RES ||
        cell.z < 0 || cell.z >= VOXEL_RES)
        return;

    const int base = shapeIndex * VOXELS_PER_SHAPE;

    const int index = base
        + cell.x
        + cell.y * VOXEL_RES
        + cell.z * VOXEL_RES * VOXEL_RES;

    world.data[index] = mat;
}

void VoxelWorld_Upload(const VoxelWorld& world)
{
    glBindTexture(GL_TEXTURE_3D, world.texture3D);

    glTexSubImage3D(GL_TEXTURE_3D, 0,
        0, 0, 0,
        VOXEL_RES, VOXEL_RES, VOXEL_DEPTH,
        GL_RED_INTEGER, GL_UNSIGNED_BYTE, world.data.data());
}

void VoxelWorld_GenerateRandom(VoxelWorld& world)
{
    std::srand(unsigned(std::time(nullptr)));

    for (int shape = 0; shape < VOXEL_SHAPES; ++shape)
    {
        std::uint8_t mat = 1 + (std::rand() % 255);

        const int base = shape * VOXELS_PER_SHAPE;

        float radius = (0.18f + 0.12f * rand01()) * VOXEL_RES;
        float radius2 = radius * radius;

        float margin = radius + 1.0f;
        float minC = margin;
        float maxC = VOXEL_RES - margin;

        if (maxC <= minC)
            minC = maxC = VOXEL_RES * 0.5f;

        float cx = minC + rand01() * (maxC - minC);
        float cy = minC + rand01() * (maxC - minC);
        float cz = minC + rand01() * (maxC - minC);

        for (int z = 0; z < VOXEL_RES; ++z)
            for (int y = 0; y < VOXEL_RES; ++y)
                for (int x = 0; x < VOXEL_RES; ++x)
                {
                    int idx = base + x + y * VOXEL_RES + z * VOXEL_RES * VOXEL_RES;

                    float dx = x - cx;
                    float dy = y - cy;
                    float dz = z - cz;
                    float d2 = dx * dx + dy * dy + dz * dz;

                    if (d2 <= radius2 && rand01() < 0.9f)
                        world.data[idx] = mat;
                    else
                        world.data[idx] = 0;
                }
    }

    VoxelWorld_Upload(world);
}

// ============================================================================
//  Prefabs .bxd : save / load d'une SHAPE dans world.data
// ============================================================================

bool VoxelWorld_SaveShapeAsPrefab(VoxelWorld& world,
    int shapeIndex,
    const char* filepath)
{
    // Sécurité index
    if (shapeIndex < 0 || shapeIndex >= VOXEL_SHAPES)
    {
        std::cerr << "SavePrefab: shapeIndex invalide = " << shapeIndex << "\n";
        return false;
    }

    const int voxelCount = VOXELS_PER_SHAPE;
    const int base = shapeIndex * voxelCount;

    if ((int)world.data.size() < base + voxelCount)
    {
        std::cerr << "SavePrefab: world.data trop petit pour shapeIndex="
            << shapeIndex << "\n";
        return false;
    }

    const std::uint8_t* src = world.data.data() + base;

    struct Header
    {
        std::uint32_t magic;     // 'BXD1'
        std::uint32_t version;   // 1
        std::uint32_t voxelRes;  // VOXEL_RES
    };

    Header h;
    h.magic = 0x31445842u; // 'B' 'X' 'D' '1'
    h.version = 1;
    h.voxelRes = VOXEL_RES;

    std::ofstream out(filepath, std::ios::binary);
    if (!out)
    {
        std::cerr << "SavePrefab: impossible d'ouvrir " << filepath << " en écriture\n";
        return false;
    }

    out.write(reinterpret_cast<const char*>(&h), sizeof(h));
    out.write(reinterpret_cast<const char*>(src),
        voxelCount * sizeof(std::uint8_t));

    std::cerr << "SavePrefab: OK -> " << filepath
        << " (shapeIndex=" << shapeIndex << ")\n";

    return (bool)out;
}

bool VoxelWorld_LoadShapeFromPrefab(VoxelWorld& world,
    int shapeIndex,
    const char* filepath)
{
    if (shapeIndex < 0 || shapeIndex >= VOXEL_SHAPES)
    {
        std::cerr << "LoadPrefab: shapeIndex invalide = " << shapeIndex << "\n";
        return false;
    }

    const int voxelCount = VOXELS_PER_SHAPE;
    const int base = shapeIndex * voxelCount;

    if ((int)world.data.size() < base + voxelCount)
    {
        std::cerr << "LoadPrefab: world.data trop petit pour shapeIndex="
            << shapeIndex << "\n";
        return false;
    }

    std::uint8_t* dst = world.data.data() + base;

    struct Header
    {
        std::uint32_t magic;
        std::uint32_t version;
        std::uint32_t voxelRes;
    };

    std::ifstream in(filepath, std::ios::binary);
    if (!in)
    {
        std::cerr << "LoadPrefab: impossible d'ouvrir "
            << filepath << " en lecture\n";
        return false;
    }

    Header h{};
    if (!in.read(reinterpret_cast<char*>(&h), sizeof(h)))
    {
        std::cerr << "LoadPrefab: lecture header échouée\n";
        return false;
    }

    if (h.magic != 0x31445842u || h.voxelRes != VOXEL_RES)
    {
        std::cerr << "LoadPrefab: format incompatible (magic/res)\n";
        return false;
    }

    std::vector<std::uint8_t> tmp(voxelCount);
    if (!in.read(reinterpret_cast<char*>(tmp.data()), tmp.size()))
    {
        std::cerr << "LoadPrefab: lecture voxels échouée\n";
        return false;
    }

    std::memcpy(dst, tmp.data(), tmp.size());

    // Upload de toutes les shapes (simple, sûr)
    VoxelWorld_Upload(world);

    std::cerr << "LoadPrefab: OK <- " << filepath
        << " (shapeIndex=" << shapeIndex << ")\n";

    return true;
}


// ============================================================================
//  Shapes "cubes" pour le monde
// ============================================================================

// relativeSize = entre 0 et 1 (1 = cube qui remplit tout le volume)
void VoxelWorld_MakeCube(VoxelWorld& world,
    int shapeIndex,
    float relativeSize,
    std::uint8_t mat)
{
    if (shapeIndex < 0 || shapeIndex >= VOXEL_SHAPES)
        return;

    if (relativeSize <= 0.0f)
        return;
    if (relativeSize > 1.0f)
        relativeSize = 1.0f;

    const int base = shapeIndex * VOXELS_PER_SHAPE;

    // On commence par vider la shape
    std::fill(world.data.begin() + base,
        world.data.begin() + base + VOXELS_PER_SHAPE,
        0u);

    // Taille du cube en voxels
    float voxSizeF = relativeSize * float(VOXEL_RES);
    if (voxSizeF < 1.0f) voxSizeF = 1.0f;
    int voxSize = int(voxSizeF);

    if (voxSize > VOXEL_RES)
        voxSize = VOXEL_RES;

    // On centre le cube dans le volume [0..VOXEL_RES[
    int start = (VOXEL_RES - voxSize) / 2;
    int end = start + voxSize; // exclusif

    for (int z = start; z < end; ++z)
        for (int y = start; y < end; ++y)
            for (int x = start; x < end; ++x)
            {
                int idx = base
                    + x
                    + y * VOXEL_RES
                    + z * VOXEL_RES * VOXEL_RES;

                world.data[idx] = mat;
            }
}

void VoxelWorld_GenerateCubes(VoxelWorld& world)
{
    // On remplit toutes les shapes avec des cubes de tailles différentes
    // + couleurs random dans la palette [1..255]
    for (int shape = 0; shape < VOXEL_SHAPES; ++shape)
    {
        // taille entre 0.3 et 1.0
        float t = (VOXEL_SHAPES > 1)
            ? float(shape) / float(VOXEL_SHAPES - 1)
            : 0.0f;

        float relativeSize = 0.30f + 0.70f * t; // 0.30 -> 1.0

        std::uint8_t mat = 1u + std::uint8_t(std::rand() % 255);

        VoxelWorld_MakeCube(world, shape, relativeSize, mat);
    }

    // Upload dans la 3D texture
    VoxelWorld_Upload(world);
}


bool VoxelWorld_GetShapeVolumeForEdit(
    VoxelWorld& world,
    int shapeIndex,
    glm::ivec3& outDim,
    std::vector<std::uint8_t>& outData,
    float& outVoxelWorldSize)
{
    if (shapeIndex < 0 || shapeIndex >= VOXEL_SHAPES)
    {
        std::cerr << "[VoxelWorld] GetShapeVolumeForEdit: invalid shapeIndex = "
            << shapeIndex << "\n";
        return false;
    }

    const int voxelCount = VOXELS_PER_SHAPE;
    const int base = shapeIndex * voxelCount;

    if ((int)world.data.size() < base + voxelCount)
    {
        std::cerr << "[VoxelWorld] GetShapeVolumeForEdit: world.data too small\n";
        return false;
    }

    // Grille complète VOXEL_RES³
    outDim = glm::ivec3(VOXEL_RES, VOXEL_RES, VOXEL_RES);
    outData.resize(voxelCount);

    std::memcpy(
        outData.data(),
        world.data.data() + base,
        voxelCount * sizeof(std::uint8_t));

    // Pour l'instant : 1 unité monde = 1 voxel (tu pourras ajuster plus tard)
    outVoxelWorldSize = 1.0f;

    return true;
}



void VoxelWorld_ApplyFittedShapeVolume(
    VoxelWorld& world,
    int shapeIndex,
    const glm::ivec3& newDim,
    const std::vector<std::uint8_t>& newData)
{
    // ... (checks shapeIndex, data size, etc.)

    const int voxelCount = VOXELS_PER_SHAPE;
    const int base = shapeIndex * voxelCount;

    // Clear full 64³ block
    std::fill(world.data.begin() + base,
        world.data.begin() + base + voxelCount,
        std::uint8_t(0));

    // Clamp dims to 64 just in case
    glm::ivec3 dimClamped = newDim;
    dimClamped.x = std::min(dimClamped.x, VOXEL_RES);
    dimClamped.y = std::min(dimClamped.y, VOXEL_RES);
    dimClamped.z = std::min(dimClamped.z, VOXEL_RES);

    // Center the fitted volume into the 64³ region
    int startX = (VOXEL_RES - dimClamped.x) / 2;
    int startY = (VOXEL_RES - dimClamped.y) / 2;
    int startZ = (VOXEL_RES - dimClamped.z) / 2;
    if (startX < 0) startX = 0;
    if (startY < 0) startY = 0;
    if (startZ < 0) startZ = 0;

    auto dstIndex = [&](int x, int y, int z) -> int
        {
            return base
                + x
                + y * VOXEL_RES
                + z * VOXEL_RES * VOXEL_RES;
        };

    auto srcIndex = [&](int x, int y, int z) -> std::size_t
        {
            return (std::size_t)x
                + (std::size_t)y * (std::size_t)newDim.x
                + (std::size_t)z * (std::size_t)newDim.x * (std::size_t)newDim.y;
        };

    for (int z = 0; z < dimClamped.z; ++z)
    {
        for (int y = 0; y < dimClamped.y; ++y)
        {
            for (int x = 0; x < dimClamped.x; ++x)
            {
                std::uint8_t v = newData[srcIndex(x, y, z)];
                if (v == 0u) continue;

                int dx = startX + x;
                int dy = startY + y;
                int dz = startZ + z;

                world.data[dstIndex(dx, dy, dz)] = v;
            }
        }
    }

    // NEW: store fitted dim + offset for this shape
    world.shapeDims[shapeIndex] = dimClamped;
    world.shapeOffsets[shapeIndex] = glm::ivec3(startX, startY, startZ);

    // Re-upload voxel 3D texture
    VoxelWorld_Upload(world);
    VoxelWorld_UploadShapeInfo(world);  // NEW

}


void VoxelWorld_UploadShapeInfo(VoxelWorld& world)
{
    if (world.shapeInfoTex == 0)
        glGenTextures(1, &world.shapeInfoTex);

    std::vector<glm::vec4> info;
    info.resize(VOXEL_SHAPES * 2); // 2 texels per shape: dim, offset

    for (int s = 0; s < VOXEL_SHAPES; ++s)
    {
        glm::ivec3 d = world.shapeDims[s];
        glm::ivec3 o = world.shapeOffsets[s];

        info[s * 2 + 0] = glm::vec4((float)d.x, (float)d.y, (float)d.z, 0.0f);
        info[s * 2 + 1] = glm::vec4((float)o.x, (float)o.y, (float)o.z, 0.0f);
    }

    glBindTexture(GL_TEXTURE_1D, world.shapeInfoTex);
    glTexImage1D(GL_TEXTURE_1D, 0, GL_RGBA32F,
        VOXEL_SHAPES * 2, 0,
        GL_RGBA, GL_FLOAT, info.data());

    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}


bool VoxelWorld_EnsureCellInBounds(
    VoxelWorld& world,
    int shapeIndex,
    const glm::ivec3& cellLocal)
{
    if (shapeIndex < 0 || shapeIndex >= VOXEL_SHAPES)
        return false;

    // On ne gère que les cellules valides dans la grille 64³
    if (cellLocal.x < 0 || cellLocal.y < 0 || cellLocal.z < 0 ||
        cellLocal.x >= VOXEL_RES || cellLocal.y >= VOXEL_RES || cellLocal.z >= VOXEL_RES)
        return false;

    // Récupère dim/offset actuels de la shape
    glm::ivec3 dim = world.shapeDims[shapeIndex];
    glm::ivec3 offset = world.shapeOffsets[shapeIndex];

    // Si la shape n'a jamais été "fittée", on considère la grille complète
    if (dim.x <= 0 || dim.y <= 0 || dim.z <= 0)
    {
        dim = glm::ivec3(VOXEL_RES);
        offset = glm::ivec3(0);
    }

    glm::ivec3 minCell = offset;
    glm::ivec3 maxCell = offset + dim - glm::ivec3(1);

    bool changed = false;

    // Étend la bbox pour inclure la nouvelle cellule
    if (cellLocal.x < minCell.x) { minCell.x = cellLocal.x; changed = true; }
    if (cellLocal.y < minCell.y) { minCell.y = cellLocal.y; changed = true; }
    if (cellLocal.z < minCell.z) { minCell.z = cellLocal.z; changed = true; }

    if (cellLocal.x > maxCell.x) { maxCell.x = cellLocal.x; changed = true; }
    if (cellLocal.y > maxCell.y) { maxCell.y = cellLocal.y; changed = true; }
    if (cellLocal.z > maxCell.z) { maxCell.z = cellLocal.z; changed = true; }

    if (!changed)
        return false; // la cellule était déjà dans la bbox, rien à faire

    glm::ivec3 newDim = maxCell - minCell + glm::ivec3(1);

    // Comme min/max sont dans [0..63], newDim est forcément <= 64 -> pas de clamp nécessaire
    world.shapeDims[shapeIndex] = newDim;
    world.shapeOffsets[shapeIndex] = minCell;

    // On met à jour la texture 1D uShapeInfoTex (dims + offsets pour le GPU)
    VoxelWorld_UploadShapeInfo(world);

    return true;
}
