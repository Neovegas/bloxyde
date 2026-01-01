#pragma once

#include <vector>
#include <string>
#include <cstdint>
#include <glm/glm.hpp>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "Gui.h"    // pour GuiState
class Shader;
struct VoxelWorld;
struct VoxelObject;

// État du UI pour les prefabs
struct PrefabUIState
{
    bool namePopupOpen = false;      // popup "SAVE PREFAB"
    bool browserOpen = false;      // browser .bxd

    std::string nameBuffer;          // texte tapé pour le nom
    std::vector<std::string> files;  // liste de fichiers .bxd
    int selectedIndex = 0;           // index dans files

    // ============================
    // NEW : état du volume édité
    // ============================

    // Est-ce qu'on a un volume associé à la shape sélectionnée ?
    bool editHasVolume = false;

    // Dimensions de la grille (nx, ny, nz)
    glm::ivec3 editDim = glm::ivec3(0);

    // Voxels : 0 = vide, >0 = matériau
    std::vector<uint8_t> editData;

    // Origine world du voxel (0,0,0) pour ce volume (si tu veux t'en servir)
    glm::vec3 editOriginWorld = glm::vec3(0.0f);

    // Taille d'un voxel en unités monde
    float editVoxelSize = 1.0f;

    // Pour savoir de QUELLE shape vient ce volume (index shape dans le monde)
    int editShapeIndex = -1;
};


void PrefabUI_Init(PrefabUIState& ui);
void PrefabUI_OnChar(PrefabUIState& ui, unsigned int codepoint);

void PrefabUI_Update(PrefabUIState& ui,
    GLFWwindow* window,
    VoxelWorld& world,
    const std::vector<signed char>& objShapeIndices,
    int selectedObject,
    bool inEditMode,
    bool menuOpen);

// Draw → utilise le même style que Gui_Draw / Gui_DrawMaterialBar
void PrefabUI_Draw(const PrefabUIState& ui,
    const GuiState& gui,
    Shader& guiShader,
    int screenW, int screenH);

inline bool PrefabUI_IsCapturingKeyboard(const PrefabUIState& ui)
{
    return ui.namePopupOpen || ui.browserOpen;
}

void PrefabUI_OnFitKey(
    PrefabUIState& ui,
    VoxelWorld& world,
    const std::vector<signed char>& objShapeIndices,
    std::vector<VoxelObject>& objects,    // NEW
    int selectedObject);