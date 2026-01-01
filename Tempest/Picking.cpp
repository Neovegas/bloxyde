#include "Picking.h"
#include "Camera.h"
#include "VoxelWorld.h"
#include "VoxelObject.h"
#include "Shader.h"

#include <glm/gtc/matrix_transform.hpp>
#include <iostream>

static uint32_t ReadCenterPixel(int W, int H)
{
    unsigned char rgba[4] = { 0,0,0,0 };
    glReadPixels(W / 2, H / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);

    return  (uint32_t)rgba[0]
        | ((uint32_t)rgba[1] << 8)
        | ((uint32_t)rgba[2] << 16)
        | ((uint32_t)rgba[3] << 24);
}

// =====================================================================
// PASS PICKING GPU (COMME TON ANCIEN MAIN)
// =====================================================================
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
    GLuint quadVAO)
{
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    // --- Save current viewport ---
    GLint prevViewport[4];
    glGetIntegerv(GL_VIEWPORT, prevViewport);

    // --- Restrict rendering to 1x1 pixel at screen center ---
    int centerX = screenW / 2;
    int centerY = screenH / 2;
    glViewport(centerX, centerY, 1, 1);

    // Basis caméra
    glm::vec3 forward = glm::normalize(cam.front);
    glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0, 1, 0)));
    glm::vec3 up = glm::normalize(glm::cross(right, forward));

    // Shader picking
    rayShader.use();
    rayShader.setInt("uPicking", 1);
    rayShader.setVec2("uResolution", glm::vec2(screenW, screenH));
    rayShader.setFloat("uAspect", float(screenW) / float(screenH));
    rayShader.setFloat("uFovY", 60.0f);
    rayShader.setVec3("uCameraPos", cam.position);
    rayShader.setVec3("uCameraForward", forward);
    rayShader.setVec3("uCameraRight", right);
    rayShader.setVec3("uCameraUp", up);
    rayShader.setVec3("uSkyColor", skyColor);
    rayShader.setInt("uShowCrosshair", 0);
    rayShader.setInt("uSelectedObject", currentSelectedObject);
    rayShader.setInt("uSmoothNormals", smoothNormals ? 1 : 0);

    // Bind textures
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_3D, voxelTex);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_3D, worldTex);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_1D, paletteTex);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_1D, objShapeTex);
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, objMatrixTex);

    glBindVertexArray(quadVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);   // mais cette fois, seulement 1 pixel est rasterisé

    // Reset picking state par défaut (au cas où aucun hit / décodage invalide)
    pick.hitObject = -1;
    pick.hitCell = glm::ivec3(0);
    pick.hitFaceDir = glm::ivec3(0);

    // --- Restore viewport ---
    glViewport(prevViewport[0], prevViewport[1],
        prevViewport[2], prevViewport[3]);

    glDepthMask(GL_TRUE);
}


// =====================================================================
// DECODE
// =====================================================================
void Picking_DecodeHit(
    PickingState& pick,
    uint32_t enc,
    const std::vector<signed char>& objShapeIndices)
{
    int encObj = int(enc & 1023u);
    int objId = encObj - 1;

    if (objId < 0 || objId >= (int)objShapeIndices.size())
    {
        pick.hitObject = -1;
        pick.hitCell = glm::ivec3(0);
        pick.hitFaceDir = glm::ivec3(0);
        return;
    }

    pick.hitObject = objId;

    pick.hitCell.x = (enc >> 10) & 63u;
    pick.hitCell.y = (enc >> 16) & 63u;
    pick.hitCell.z = (enc >> 22) & 63u;

    int faceId = (enc >> 28) & 7u;

    switch (faceId) {
    case 0: pick.hitFaceDir = { +1,0,0 }; break;
    case 1: pick.hitFaceDir = { -1,0,0 }; break;
    case 2: pick.hitFaceDir = { 0,+1,0 }; break;
    case 3: pick.hitFaceDir = { 0,-1,0 }; break;
    case 4: pick.hitFaceDir = { 0,0,+1 }; break;
    case 5: pick.hitFaceDir = { 0,0,-1 }; break;
    default: pick.hitFaceDir = { 0,0,0 };
    }

    pick.hitShapeIndex = objShapeIndices[objId];
}

// =====================================================================
// DRAG
// =====================================================================
void Picking_BeginDrag(
    PickingState& pick,
    const CameraState& cam,
    const std::vector<VoxelObject>& objects)
{
    if (pick.hitObject < 0 || pick.hitObject >= (int)objects.size())
        return;

    const VoxelObject& obj = objects[pick.hitObject];

    glm::vec3 forward = glm::normalize(cam.front);
    glm::vec3 roLocal = glm::vec3(obj.invModel * glm::vec4(cam.position, 1.0f));
    glm::vec3 rdLocal = glm::normalize(glm::vec3(obj.invModel * glm::vec4(forward, 0.0f)));

    float vox = 1.0f / float(VOXEL_RES);

    glm::vec3 cellMin = glm::vec3(pick.hitCell) * vox;
    glm::vec3 cellMax = glm::vec3(pick.hitCell + glm::ivec3(1)) * vox;

    float planeCoord;
    float rayComp;

    if (pick.hitFaceDir.x != 0)
    {
        planeCoord = pick.hitFaceDir.x > 0 ? cellMax.x : cellMin.x;
        rayComp = rdLocal.x;
    }
    else if (pick.hitFaceDir.y != 0)
    {
        planeCoord = pick.hitFaceDir.y > 0 ? cellMax.y : cellMin.y;
        rayComp = rdLocal.y;
    }
    else
    {
        planeCoord = pick.hitFaceDir.z > 0 ? cellMax.z : cellMin.z;
        rayComp = rdLocal.z;
    }

    float roComp =
        pick.hitFaceDir.x ? roLocal.x :
        pick.hitFaceDir.y ? roLocal.y : roLocal.z;

    float tLocal = (planeCoord - roComp) / rayComp;

    glm::vec3 hitLocal = roLocal + rdLocal * tLocal;
    glm::vec3 hitWorld = glm::vec3(obj.model * glm::vec4(hitLocal, 1.0));

    pick.dragDistance = glm::length(hitWorld - cam.position);
    pick.dragHitOffset = hitWorld - glm::vec3(obj.model[3]);
}

// =====================================================================
// EDIT
// =====================================================================
void Picking_ApplyEdit(PickingState& pick,
    VoxelWorld& world,
    std::vector<VoxelObject>& objects,
    const std::vector<signed char>& objShapeIndices,
    int material,
    bool add)
{
    // Aucun objet sous la souris ?
    if (pick.hitObject < 0)
        return;

    int objIndex = pick.hitObject;
    if (objIndex < 0 || objIndex >= (int)objShapeIndices.size())
        return;

    int shapeIndex = objShapeIndices[objIndex];
    if (shapeIndex < 0 || shapeIndex >= VOXEL_SHAPES)
        return;

    // Cellule du voxel frappé (dans la grille 64³ de la shape)
    glm::ivec3 cell = pick.hitCell;

    // Si on ajoute un bloc, on le place sur la face sélectionnée
    if (add)
    {
        cell += pick.hitFaceDir;
    }

    // Sécurité : reste dans la grille 0..63
    if (cell.x < 0 || cell.y < 0 || cell.z < 0 ||
        cell.x >= VOXEL_RES || cell.y >= VOXEL_RES || cell.z >= VOXEL_RES)
        return;

    if (add)
    {
        // 1) Élargir la bbox de la shape si nécessaire
        bool boundsChanged = VoxelWorld_EnsureCellInBounds(world, shapeIndex, cell);

        if (boundsChanged)
        {
            // 2) Mettre à jour l'OBB (scale) pour tous les objets qui utilisent cette shape
            glm::ivec3 dim = world.shapeDims[shapeIndex];
            glm::vec3 scale = glm::vec3(dim) / float(VOXEL_RES);

            for (auto& obj : objects)
            {
                if (obj.shapeIndex == shapeIndex)
                {
                    obj.obbScale = scale;
                }
            }
        }

        // 3) Poser le voxel
        VoxelWorld_SetVoxel(world, shapeIndex, cell, (std::uint8_t)material);
    }
    else
    {
        // Suppression : on se contente de vider le voxel frappé.
        // (On NE shrink pas automatiquement la bbox, tu peux toujours faire F pour ça.)
        VoxelWorld_SetVoxel(world, shapeIndex, cell, 0u);
    }

    // La mise à jour GPU de world.texture3D se fait comme avant, depuis main,
    // après l'édition (tu as déjà un flag ou un upload périodique).
    VoxelWorld_Upload(world);
}
