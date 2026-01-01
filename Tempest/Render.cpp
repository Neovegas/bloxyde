#include "Render.h"
#include "Camera.h"
#include "VoxelObject.h"
#include "VoxelWorld.h"
#include "Gui.h"
#include "Shader.h"
#include "Picking.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

// ================================================================
// Rendu principal raytracing
// ================================================================
void Render_Main(const RenderParams& params,
    const CameraState& cam,
    const GuiState& gui,
    Shader& rayShader,
    GLuint quadVAO,
    int screenW, int screenH,
    GLuint voxelTex,
    GLuint worldTex,
    GLuint paletteTex,
    GLuint objShapeTex,
    GLuint objMatrixTex,
    GLuint shapeInfoTex,
    int selectedObject,
    int objectCount,
    bool smoothNormals)
{
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    glViewport(0, 0, screenW, screenH);
    glClearColor(gui.skyColor.r, gui.skyColor.g, gui.skyColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Basis caméra
    glm::vec3 forward = glm::normalize(cam.front);
    glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0, 1, 0)));
    glm::vec3 up = glm::normalize(glm::cross(right, forward));

    glm::mat4 view = Camera_GetView(cam);
    glm::mat4 proj = glm::perspective(glm::radians(params.fovY),
        float(screenW) / float(screenH),
        0.1f, 1000.0f);

    rayShader.use();
    rayShader.setInt("uPicking", 0);

    // Uniforms caméra + rendu
    rayShader.setVec2("uResolution", { float(screenW), float(screenH) });
    rayShader.setFloat("uAspect", float(screenW) / float(screenH));
    rayShader.setFloat("uFovY", params.fovY);

    rayShader.setVec3("uCameraPos", cam.position);
    rayShader.setVec3("uCameraForward", forward);
    rayShader.setVec3("uCameraRight", right);
    rayShader.setVec3("uCameraUp", up);

    rayShader.setVec3("uSkyColor", gui.skyColor);
    rayShader.setInt("uShowCrosshair", params.showCrosshair ? 1 : 0);
    rayShader.setInt("uSelectedObject", selectedObject);
    rayShader.setInt("uSmoothNormals", smoothNormals ? 1 : 0);

    // Récupère la taille réelle des textures pour le shader
    int voxelRes = 0;
    {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_3D, voxelTex);
        glGetTexLevelParameteriv(GL_TEXTURE_3D, 0, GL_TEXTURE_WIDTH, &voxelRes);
    }

    int worldW = 0, worldH = 0, worldD = 0;
    {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_3D, worldTex);
        glGetTexLevelParameteriv(GL_TEXTURE_3D, 0, GL_TEXTURE_WIDTH, &worldW);
        glGetTexLevelParameteriv(GL_TEXTURE_3D, 0, GL_TEXTURE_HEIGHT, &worldH);
        glGetTexLevelParameteriv(GL_TEXTURE_3D, 0, GL_TEXTURE_DEPTH, &worldD);
    }

    // Uniforms "monde" CRITIQUES pour le raytracer
    rayShader.setInt("uVoxelRes", voxelRes);
    rayShader.setIVec3("uWorldSize", glm::ivec3(worldW, worldH, worldD));
    rayShader.setVec3("uWorldMin", glm::vec3(0.0f));
    rayShader.setVec3("uWorldMax", glm::vec3((float)worldW,
        (float)worldH,
        (float)worldD));
    rayShader.setInt("uObjectCount", objectCount);

    rayShader.setMat4("uView", view);
    rayShader.setMat4("uProj", proj);
    // Mapping des samplers
    rayShader.setInt("uVoxelTex", 0);
    rayShader.setInt("uWorldGrid", 1);
    rayShader.setInt("uPalette", 2);
    rayShader.setInt("uObjShapeIndex", 3);
    rayShader.setInt("uObjMatrices", 4);
    rayShader.setInt("uShapeInfoTex", 5);

    // Bind textures sur les bons units
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_3D, voxelTex);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_3D, worldTex);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_1D, paletteTex);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_1D, objShapeTex);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, objMatrixTex);

    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_1D, shapeInfoTex);

    // Quad plein écran
    glBindVertexArray(quadVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

// ================================================================
// Boîte verte 3D autour de l'objet sélectionné (OBB)
// ================================================================
void Render_OBB(const std::vector<VoxelObject>& objects,
    int selectedObject,
    Shader& obbShader,
    GLuint obbVAO,
    int screenW, int screenH,
    const CameraState& cam,
    float fovY)
{
    if (selectedObject < 0 || selectedObject >= (int)objects.size())
        return;

    const VoxelObject& obj = objects[selectedObject];

    glm::mat4 view = Camera_GetView(cam);
    glm::mat4 proj = glm::perspective(glm::radians(fovY),
        float(screenW) / float(screenH),
        0.1f, 1000.0f);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);


    // NEW : échelle de la boîte (1,1,1 par défaut, fitted après F)
    glm::vec3 scale = obj.obbScale;

    // On scale le cube [0..1]^3 autour de son centre (0.5,0.5,0.5)
    glm::mat4 Tcenter = glm::translate(glm::mat4(1.0f), glm::vec3(0.5f));
    glm::mat4 TcenterInv = glm::translate(glm::mat4(1.0f), glm::vec3(-0.5f));
    glm::mat4 S = glm::scale(glm::mat4(1.0f), scale);

    glm::mat4 model = obj.model * Tcenter * S * TcenterInv;

    obbShader.use();
    obbShader.setMat4("uModel", model);
    obbShader.setMat4("uView", view);
    obbShader.setMat4("uProj", proj);

    // ✅ Boîte verte (si ton obb.glsl a uColor en vec4)
    obbShader.setVec4("uColor", glm::vec4(0.0f, 1.0f, 0.0f, 1.0f));

    glBindVertexArray(obbVAO);
    glDrawArrays(GL_LINES, 0, 24);
}

void Render_FaceOutline(const std::vector<VoxelObject>& objects,
    const PickingState& pick,
    Shader& lineShader,
    int screenW, int screenH,
    const CameraState& cam,
    float fovY)
{
    // Sécurité : rien de sélectionné
    if (pick.hitObject < 0 || pick.hitObject >= (int)objects.size())
        return;
    if (pick.hitFaceDir == glm::ivec3(0))
        return;

    const VoxelObject& obj = objects[pick.hitObject];

    // Matrices caméra
    glm::mat4 view = Camera_GetView(cam);
    glm::mat4 proj = glm::perspective(glm::radians(fovY),
        float(screenW) / float(screenH),
        0.1f, 1000.0f);

    // ---------------------------------------------------------
    // Coordonnées locales de la face dans le volume [0..1]^3
    // (même logique que pour Render_ActiveFaceMarker)
    // ---------------------------------------------------------
    float res = float(VOXEL_RES);

    glm::vec3 cellMin = glm::vec3(pick.hitCell) / res;
    glm::vec3 cellMax = glm::vec3(pick.hitCell + glm::ivec3(1)) / res;

    glm::vec3 v[4];

    // Faces axis-aligned en ESPACE LOCAL OBJET
    if (pick.hitFaceDir.x == 1)
    {
        // +X
        v[0] = { cellMax.x, cellMin.y, cellMin.z };
        v[1] = { cellMax.x, cellMax.y, cellMin.z };
        v[2] = { cellMax.x, cellMax.y, cellMax.z };
        v[3] = { cellMax.x, cellMin.y, cellMax.z };
    }
    else if (pick.hitFaceDir.x == -1)
    {
        // -X
        v[0] = { cellMin.x, cellMin.y, cellMin.z };
        v[1] = { cellMin.x, cellMin.y, cellMax.z };
        v[2] = { cellMin.x, cellMax.y, cellMax.z };
        v[3] = { cellMin.x, cellMax.y, cellMin.z };
    }
    else if (pick.hitFaceDir.y == 1)
    {
        // +Y
        v[0] = { cellMin.x, cellMax.y, cellMin.z };
        v[1] = { cellMax.x, cellMax.y, cellMin.z };
        v[2] = { cellMax.x, cellMax.y, cellMax.z };
        v[3] = { cellMin.x, cellMax.y, cellMax.z };
    }
    else if (pick.hitFaceDir.y == -1)
    {
        // -Y
        v[0] = { cellMin.x, cellMin.y, cellMin.z };
        v[1] = { cellMin.x, cellMin.y, cellMax.z };
        v[2] = { cellMax.x, cellMin.y, cellMax.z };
        v[3] = { cellMax.x, cellMin.y, cellMin.z };
    }
    else if (pick.hitFaceDir.z == 1)
    {
        // +Z
        v[0] = { cellMin.x, cellMin.y, cellMax.z };
        v[1] = { cellMax.x, cellMin.y, cellMax.z };
        v[2] = { cellMax.x, cellMax.y, cellMax.z };
        v[3] = { cellMin.x, cellMax.y, cellMax.z };
    }
    else if (pick.hitFaceDir.z == -1)
    {
        // -Z
        v[0] = { cellMin.x, cellMin.y, cellMin.z };
        v[1] = { cellMin.x, cellMax.y, cellMin.z };
        v[2] = { cellMax.x, cellMax.y, cellMin.z };
        v[3] = { cellMax.x, cellMin.y, cellMin.z };
    }

    // Petit epsilon le long de la normale de la face
    glm::vec3 n = glm::normalize(glm::vec3(pick.hitFaceDir));
    float epsilon = 0.01f; // ajuste à ton goût (0.002f, 0.005f, etc.)

    // On divise par VOXEL_RES parce que v est en [0..1] avec des cellules de taille 1/VOXEL_RES
    for (int i = 0; i < 4; ++i)
        v[i] += n * (epsilon / float(VOXEL_RES));

    // ---------------------------------------------------------
    // Envoi au GPU (VAO/VBO temporaires)
    // ---------------------------------------------------------
    GLuint vao = 0, vbo = 0;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);

    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);

    // ---------------------------------------------------------
    // Draw : même shader que l’OBB
    // -> uModel = obj.model (positions locales)
    // ---------------------------------------------------------
    lineShader.use();
    lineShader.setMat4("uModel", obj.model);
    lineShader.setMat4("uView", view);
    lineShader.setMat4("uProj", proj);
    lineShader.setVec4("uColor", glm::vec4(1.0f, 0.0f, 0.0f, 1.0f)); // rouge

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);   // on ne touche pas au depth buffer
    glLineWidth(2.0f);

    glDrawArrays(GL_LINE_LOOP, 0, 4);

    glDepthMask(GL_TRUE);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDeleteBuffers(1, &vbo);
    glDeleteVertexArrays(1, &vao);
}

// ================================================================
// Screen-Space Bounding Box (coins 2D autour de l'objet sélectionné)
// ================================================================
void Render_SelectionBox(const std::vector<VoxelObject>& objects,
    int selectedObject,
    Shader& guiShader,
    int screenW, int screenH,
    const CameraState& cam,
    float fovY)
{
    if (selectedObject < 0 || selectedObject >= (int)objects.size())
        return;

    const VoxelObject& obj = objects[selectedObject];
    glm::mat4 model = obj.model;

    glm::mat4 view = Camera_GetView(cam);
    glm::mat4 proj = glm::perspective(glm::radians(fovY),
        float(screenW) / float(screenH),
        0.1f, 1000.0f);
    glm::mat4 mvp = proj * view * model;

    glm::vec3 corners[8] =
    {
        glm::vec3(0, 0, 0),
        glm::vec3(1, 0, 0),
        glm::vec3(1, 1, 0),
        glm::vec3(0, 1, 0),
        glm::vec3(0, 0, 1),
        glm::vec3(1, 0, 1),
        glm::vec3(1, 1, 1),
        glm::vec3(0, 1, 1)
    };

    float minX = 1e9f, minY = 1e9f;
    float maxX = -1e9f, maxY = -1e9f;
    bool any = false;

    for (int i = 0; i < 8; ++i)
    {
        glm::vec4 clip = mvp * glm::vec4(corners[i], 1.0f);
        if (clip.w <= 0.0f)
            continue;

        glm::vec3 ndc = glm::vec3(clip) / clip.w;
        if (ndc.z < -1.0f || ndc.z > 1.0f)
            continue;

        float sx = (ndc.x * 0.5f + 0.5f) * (float)screenW;
        float sy = (1.0f - (ndc.y * 0.5f + 0.5f)) * (float)screenH;

        minX = std::min(minX, sx);
        maxX = std::max(maxX, sx);
        minY = std::min(minY, sy);
        maxY = std::max(maxY, sy);
        any = true;
    }

    if (!any)
        return;

    minX = glm::clamp(minX, 0.0f, (float)screenW);
    maxX = glm::clamp(maxX, 0.0f, (float)screenW);
    minY = glm::clamp(minY, 0.0f, (float)screenH);
    maxY = glm::clamp(maxY, 0.0f, (float)screenH);

    float w = maxX - minX;
    float h = maxY - minY;
    if (w <= 2.0f || h <= 2.0f)
        return;

    float cornerFrac = 0.1f;
    float lenX = w * cornerFrac;
    float lenY = h * cornerFrac;
    float thickness = 2.0f;

    guiShader.use();
    guiShader.setVec2("uResolution", glm::vec2((float)screenW, (float)screenH));
    guiShader.setInt("uTex", 0);
    guiShader.setInt("uUseTexture", 0);
    guiShader.setInt("uIsCursor", 0);
    guiShader.setInt("uBgGradientMode", 0);
    guiShader.setInt("uRectGradientMode", 0);
    guiShader.setInt("uDotHaloMode", 0);
    guiShader.setFloat("uCornerRadius", 0.0f);

    glm::vec4 col = glm::vec4(1.0f, 1.0f, 0.4f, 0.9f);
    guiShader.setVec4("uColor", col);

    auto drawRect = [&](float x, float y, float wRect, float hRect)
        {
            guiShader.setVec4("uRect", glm::vec4(x, y, wRect, hRect));
            glDrawArrays(GL_TRIANGLES, 0, 6);
        };

    // Top-left
    drawRect(minX, minY, lenX, thickness);
    drawRect(minX, minY, thickness, lenY);
    // Top-right
    drawRect(maxX - lenX, minY, lenX, thickness);
    drawRect(maxX - thickness, minY, thickness, lenY);
    // Bottom-left
    drawRect(minX, maxY - thickness, lenX, thickness);
    drawRect(minX, maxY - lenY, thickness, lenY);
    // Bottom-right
    drawRect(maxX - lenX, maxY - thickness, lenX, thickness);
    drawRect(maxX - thickness, maxY - lenY, thickness, lenY);
}

// ================================================================
// Carré rouge sur la face active (mode construction)
// ================================================================
void Render_ActiveFaceMarker(const std::vector<VoxelObject>& objects,
    const PickingState& pick,
    Shader& guiShader,
    int screenW, int screenH,
    const CameraState& cam,
    float fovY)
{
    // On ne dessine que si on a une face valide
    if (pick.hitObject < 0 || pick.hitObject >= (int)objects.size())
        return;
    if (pick.hitFaceDir == glm::ivec3(0))
        return;

    const VoxelObject& obj = objects[pick.hitObject];

    // Local space du voxel : [0..1]^3, VOXEL_RES divisions
    float res = float(VOXEL_RES);

    glm::vec3 cellMin = glm::vec3(pick.hitCell) / res;
    glm::vec3 cellMax = glm::vec3(pick.hitCell + glm::ivec3(1)) / res;
    glm::vec3 center = 0.5f * (cellMin + cellMax);
    glm::vec3 faceCenter = center + glm::vec3(pick.hitFaceDir) * (0.5f / res);

    glm::mat4 view = Camera_GetView(cam);
    glm::mat4 proj = glm::perspective(glm::radians(fovY),
        float(screenW) / float(screenH),
        0.1f, 1000.0f);

    glm::vec4 clip = proj * view * obj.model * glm::vec4(faceCenter, 1.0f);
    if (clip.w <= 0.0f)
        return;

    glm::vec3 ndc = glm::vec3(clip) / clip.w;
    if (ndc.z < -1.0f || ndc.z > 1.0f)
        return;

    float sx = (ndc.x * 0.5f + 0.5f) * (float)screenW;
    float sy = (1.0f - (ndc.y * 0.5f + 0.5f)) * (float)screenH;

    // Taille du carré en pixels
    float size = 12.0f;
    float x = sx - size * 0.5f;
    float y = sy - size * 0.5f;

    guiShader.use();
    guiShader.setVec2("uResolution", glm::vec2((float)screenW, (float)screenH));
    guiShader.setInt("uTex", 0);
    guiShader.setInt("uUseTexture", 0);
    guiShader.setInt("uIsCursor", 0);
    guiShader.setInt("uBgGradientMode", 0);
    guiShader.setInt("uRectGradientMode", 0);
    guiShader.setInt("uDotHaloMode", 0);
    guiShader.setFloat("uCornerRadius", 0.0f);

    // Rouge
    guiShader.setVec4("uColor", glm::vec4(1.0f, 0.1f, 0.1f, 1.0f));
    guiShader.setVec4("uRect", glm::vec4(x, y, size, size));

    glDrawArrays(GL_TRIANGLES, 0, 6);
}
