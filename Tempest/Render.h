#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <glad/glad.h>

struct CameraState;
struct GuiState;
struct VoxelObject;
struct PickingState;
class Shader;

struct RenderParams
{
    float fovY = 60.0f;
    bool showCrosshair = true;
};

// Rendu principal (raytracing)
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
    bool smoothNormals);

// Rendu OBB du selected object (boîte 3D verte)
void Render_OBB(const std::vector<VoxelObject>& objects,
    int selectedObject,
    Shader& obbShader,
    GLuint obbVAO,
    int screenW, int screenH,
    const CameraState& cam,
    float fovY);

// Rendu de la "screen-space bounding box" (coins jaunes)
void Render_SelectionBox(const std::vector<VoxelObject>& objects,
    int selectedObject,
    Shader& guiShader,
    int screenW, int screenH,
    const CameraState& cam,
    float fovY);

// Carré rouge sur la face active (en mode construction)
void Render_ActiveFaceMarker(const std::vector<VoxelObject>& objects,
    const PickingState& pick,
    Shader& guiShader,
    int screenW, int screenH,
    const CameraState& cam,
    float fovY);


void Render_FaceOutline(const std::vector<VoxelObject>& objects,
    const PickingState& pick,
    Shader& lineShader,
    int screenW, int screenH,
    const CameraState& cam,
    float fovY);