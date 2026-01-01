#include "VoxelObject.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <limits>

VoxelObject::VoxelObject()
    : model(1.0f)
    , invModel(1.0f)
    , cell(0)
    , shapeIndex(0)
    , obbScale(1.0f)          // NEW
{
}

VoxelObject::VoxelObject(const glm::mat4& m, const glm::ivec3& c, int shape)
    : model(m)
    , invModel(glm::inverse(m))
    , cell(c)
    , shapeIndex(shape)
    , obbScale(1.0f)          // NEW
{
}

// ---------------------------------------------------------
// WorldGrid = voxel occupancy grid (for raytracer)
// ---------------------------------------------------------
void RebuildWorldGrid(const std::vector<VoxelObject>& objects,
    std::vector<GLshort>& worldGrid)
{
    std::fill(worldGrid.begin(), worldGrid.end(), (GLshort)-1);

    auto idx = [](int x, int y, int z)
        {
            return (x + y * WORLD_SIZE + z * WORLD_SIZE * WORLD_SIZE) * 4;
        };

    glm::vec3 corners[8] = {
        {0,0,0},{1,0,0},
        {0,1,0},{1,1,0},
        {0,0,1},{1,0,1},
        {0,1,1},{1,1,1}
    };

    for (int i = 0; i < (int)objects.size(); ++i)
    {
        const glm::mat4& M = objects[i].model;

        float inf = std::numeric_limits<float>::infinity();
        glm::vec3 bmin(inf), bmax(-inf);

        for (int c = 0; c < 8; ++c)
        {
            glm::vec3 p = glm::vec3(M * glm::vec4(corners[c], 1.0f));
            bmin = glm::min(bmin, p);
            bmax = glm::max(bmax, p);
        }

        glm::ivec3 minCell = glm::ivec3(glm::floor(bmin));
        glm::ivec3 maxCell = glm::ivec3(glm::ceil(bmax)) - glm::ivec3(1);

        minCell = glm::clamp(minCell, glm::ivec3(0), glm::ivec3(WORLD_SIZE - 1));
        maxCell = glm::clamp(maxCell, glm::ivec3(0), glm::ivec3(WORLD_SIZE - 1));

        for (int z = minCell.z; z <= maxCell.z; ++z)
            for (int y = minCell.y; y <= maxCell.y; ++y)
                for (int x = minCell.x; x <= maxCell.x; ++x)
                {
                    int id = idx(x, y, z);
                    for (int slot = 0; slot < MAX_CELL_OBJS; ++slot)
                    {
                        if (worldGrid[id + slot] == -1)
                        {
                            worldGrid[id + slot] = (GLshort)i;
                            break;
                        }
                    }
                }
    }
}

// ---------------------------------------------------------
// Object Matrix Texture
// ---------------------------------------------------------
void RebuildObjectMatricesTexture(const std::vector<VoxelObject>& objects,
    std::vector<glm::vec4>& matTexData,
    GLuint textureID)
{
    constexpr int MAT_ROWS_PER_OBJ = 8;
    constexpr int TEX_W = 1;
    constexpr int TEX_H = MAX_OBJECTS * MAT_ROWS_PER_OBJ;

    if ((int)matTexData.size() != TEX_W * TEX_H)
        matTexData.resize(TEX_W * TEX_H);

    for (int i = 0; i < MAX_OBJECTS; ++i)
    {
        glm::mat4 M(1.0f);
        glm::mat4 invM(1.0f);

        if (i < (int)objects.size())
        {
            M = objects[i].model;
            invM = objects[i].invModel;
        }

        int base = i * MAT_ROWS_PER_OBJ;

        matTexData[base + 0] = glm::vec4(M[0]);
        matTexData[base + 1] = glm::vec4(M[1]);
        matTexData[base + 2] = glm::vec4(M[2]);
        matTexData[base + 3] = glm::vec4(M[3]);

        matTexData[base + 4] = glm::vec4(invM[0]);
        matTexData[base + 5] = glm::vec4(invM[1]);
        matTexData[base + 6] = glm::vec4(invM[2]);
        matTexData[base + 7] = glm::vec4(invM[3]);
    }

    glBindTexture(GL_TEXTURE_2D, textureID);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F,
        TEX_W, TEX_H,
        0, GL_RGBA, GL_FLOAT,
        reinterpret_cast<const float*>(matTexData.data()));
}
