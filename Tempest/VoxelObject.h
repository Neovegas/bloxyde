#pragma once
#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <glad/glad.h>
#include <cstdint>

constexpr int WORLD_SIZE = 64;
constexpr int MAX_OBJECTS = 4096;
constexpr int MAX_CELL_OBJS = 8;

// --- Objet voxelisé ---
// --- Objet voxelisé ---
struct VoxelObject
{
    glm::mat4 model;
    glm::mat4 invModel;
    glm::ivec3 cell;
    int shapeIndex;

    // NEW : échelle de la boîte verte par objet (1,1,1 = cube complet)
    glm::vec3 obbScale;

    VoxelObject();
    VoxelObject(const glm::mat4& m, const glm::ivec3& c, int shape);
};

// Grille de monde (texture 3D RGBA16I)
void RebuildWorldGrid(const std::vector<VoxelObject>& objects,
    std::vector<GLshort>& worldGrid);

// Texture 2D des matrices objets (8 rows par objet)
void RebuildObjectMatricesTexture(const std::vector<VoxelObject>& objects,
    std::vector<glm::vec4>& matTexData,
    GLuint textureID);
