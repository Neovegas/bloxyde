#include "PrefabUI.h"

#include "VoxelWorld.h"
#include "Shader.h"
#include "VoxelObject.h" 

#include <filesystem>
#include <algorithm>
#include <cctype>
#include <fstream>

#include <glm/glm.hpp>

namespace fs = std::filesystem;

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
// Helpers input : key pressed once
// -----------------------------------------------------------------------------
static bool KeyPressedOnce(GLFWwindow* window, int key)
{
    static bool keyWasDown[512] = { false };

    if (key < 0 || key >= 512)
        return false;

    int state = glfwGetKey(window, key);
    bool isDown = (state == GLFW_PRESS);
    bool pressed = isDown && !keyWasDown[key];

    keyWasDown[key] = isDown;
    return pressed;
}

// -----------------------------------------------------------------------------
// Gestion fichiers .bxd
// -----------------------------------------------------------------------------
static void RefreshFileList(PrefabUIState& ui)
{
    ui.files.clear();

    fs::path folder("prefabs");
    if (!fs::exists(folder))
        return;

    for (auto& entry : fs::directory_iterator(folder))
    {
        if (!entry.is_regular_file())
            continue;

        auto p = entry.path();
        if (p.extension() == ".bxd")
            ui.files.push_back(p.filename().string());
    }

    std::sort(ui.files.begin(), ui.files.end());

    if (ui.selectedIndex >= (int)ui.files.size())
        ui.selectedIndex = (int)ui.files.size() - 1;
    if (ui.selectedIndex < 0)
        ui.selectedIndex = 0;
}

static bool SaveCurrentShape(const PrefabUIState& ui,
    VoxelWorld& world,
    const std::vector<signed char>& objShapeIndices,
    int selectedObject)
{
    if (selectedObject < 0 || selectedObject >= (int)objShapeIndices.size())
        return false;

    int shapeIndex = objShapeIndices[selectedObject];
    if (shapeIndex < 0)
        return false;

    fs::create_directories("prefabs");
    fs::path path = fs::path("prefabs") / (ui.nameBuffer + ".bxd");

    return VoxelWorld_SaveShapeAsPrefab(world, shapeIndex, path.string().c_str());
}

static bool LoadIntoCurrentShape(const PrefabUIState& ui,
    VoxelWorld& world,
    const std::vector<signed char>& objShapeIndices,
    int selectedObject)
{
    if (selectedObject < 0 || selectedObject >= (int)objShapeIndices.size())
        return false;
    if (ui.files.empty())
        return false;

    int shapeIndex = objShapeIndices[selectedObject];
    if (shapeIndex < 0)
        return false;

    fs::path path = fs::path("prefabs") / ui.files[ui.selectedIndex];
    return VoxelWorld_LoadShapeFromPrefab(world, shapeIndex, path.string().c_str());
}

// -----------------------------------------------------------------------------
// Update des popups (logique clavier)
// -----------------------------------------------------------------------------
static void UpdateNamePopup(PrefabUIState& ui,
    GLFWwindow* window,
    VoxelWorld& world,
    const std::vector<signed char>& objShapeIndices,
    int selectedObject)
{
    if (KeyPressedOnce(window, GLFW_KEY_ESCAPE))
    {
        ui.namePopupOpen = false;
        ui.nameBuffer.clear();
        return;
    }

    if (KeyPressedOnce(window, GLFW_KEY_BACKSPACE))
    {
        if (!ui.nameBuffer.empty())
            ui.nameBuffer.pop_back();
    }

    bool pressedEnter = KeyPressedOnce(window, GLFW_KEY_ENTER) ||
        KeyPressedOnce(window, GLFW_KEY_KP_ENTER);

    if (pressedEnter)
    {
        if (!ui.nameBuffer.empty() && selectedObject >= 0)
        {
            if (SaveCurrentShape(ui, world, objShapeIndices, selectedObject))
            {
                RefreshFileList(ui);
            }
        }

        ui.namePopupOpen = false;
        ui.nameBuffer.clear();
    }
}

static void UpdateBrowser(PrefabUIState& ui,
    GLFWwindow* window,
    VoxelWorld& world,
    const std::vector<signed char>& objShapeIndices,
    int selectedObject)
{
    if (KeyPressedOnce(window, GLFW_KEY_ESCAPE))
    {
        ui.browserOpen = false;
        return;
    }

    if (KeyPressedOnce(window, GLFW_KEY_UP))
    {
        if (!ui.files.empty())
        {
            ui.selectedIndex =
                (ui.selectedIndex - 1 + (int)ui.files.size()) % (int)ui.files.size();
        }
    }

    if (KeyPressedOnce(window, GLFW_KEY_DOWN))
    {
        if (!ui.files.empty())
        {
            ui.selectedIndex =
                (ui.selectedIndex + 1) % (int)ui.files.size();
        }
    }

    bool pressedEnter = KeyPressedOnce(window, GLFW_KEY_ENTER) ||
        KeyPressedOnce(window, GLFW_KEY_KP_ENTER);

    if (pressedEnter)
    {
        LoadIntoCurrentShape(ui, world, objShapeIndices, selectedObject);
    }
}

// -----------------------------------------------------------------------------
// Draw : on utilise VRAIMENT le style Sanctuary (même TTF, mêmes panels)
// -----------------------------------------------------------------------------
static void DrawNamePopup(const PrefabUIState& ui,
    const GuiState& gui,
    Shader& guiShader,
    int screenW, int screenH)
{
    float W = (float)screenW;
    float H = (float)screenH;

    // Fond sombre semi-transparent
    Gui_DrawRoundedRect(guiShader,
        0.0f, 0.0f, W, H,
        0.0f,
        glm::vec4(0.0f, 0.0f, 0.0f, 0.55f));

    // Panneau style Sanctuary (plus petit que le menu principal)
    float panelW = W * 0.5f;
    float panelH = 160.0f;
    float x = 0.5f * (W - panelW);
    float y = 0.5f * (H - panelH);

    glm::vec4 borderCol = glm::vec4(0.7f, 0.85f, 1.0f, 0.80f);
    glm::vec4 gradA = glm::vec4(0.18f, 0.30f, 0.80f, 0.88f);
    glm::vec4 gradB = glm::vec4(0.05f, 0.10f, 0.32f, 0.75f);

    Gui_DrawRoundedRect(guiShader,
        x - 3.0f, y - 3.0f,
        panelW + 6.0f, panelH + 6.0f,
        18.0f,
        borderCol);

    Gui_DrawRoundedRect45Grad(guiShader,
        x, y, panelW, panelH,
        14.0f,
        gradA, gradB);

    Gui_DrawDotHaloAroundRect(guiShader,
        x, y, panelW, panelH,
        8.0f, 2.0f, 32.0f,
        glm::vec4(0.90f, 0.98f, 1.0f, 0.80f));

    // Titre
    Gui_DrawText(gui, guiShader,
        "Save prefab",
        x + 26.0f, y + 10.0f,
        1.0f,
        glm::vec4(0.96f, 0.99f, 1.0f, 1.0f));

    // Label
    Gui_DrawText(gui, guiShader,
        "name",
        x + 26.0f, y + 42.0f,
        0.8f,
        glm::vec4(0.90f, 0.96f, 1.0f, 1.0f));

    // Champ texte
    float boxY = y + 64.0f;
    float boxH = 30.0f;

    glm::vec4 boxCol = glm::vec4(0.04f, 0.07f, 0.20f, 0.95f);
    Gui_DrawRoundedRect(guiShader,
        x + 20.0f, boxY,
        panelW - 40.0f, boxH,
        10.0f,
        boxCol);

    std::string nameToDraw = ui.nameBuffer.empty()
        ? std::string("...")
        : ui.nameBuffer;

    Gui_DrawText(gui, guiShader,
        nameToDraw,
        x + 30.0f, boxY + 7.0f,
        0.9f,
        glm::vec4(0.96f, 0.99f, 1.0f, 1.0f));

    // Footer
    Gui_DrawText(gui, guiShader,
        "ENTER to save   ESC to cancel",
        x + 26.0f, y + panelH - 26.0f,
        0.7f,
        glm::vec4(0.85f, 0.93f, 1.0f, 1.0f));
}

static void DrawBrowser(const PrefabUIState& ui,
    const GuiState& gui,
    Shader& guiShader,
    int screenW, int screenH)
{
    float W = (float)screenW;
    float H = (float)screenH;

    // Fond sombre
    Gui_DrawRoundedRect(guiShader,
        0.0f, 0.0f, W, H,
        0.0f,
        glm::vec4(0.0f, 0.0f, 0.0f, 0.55f));

    // Panneau principal
    float panelW = W * 0.45f;
    float panelH = H * 0.6f;
    float x = 0.5f * (W - panelW);
    float y = 0.5f * (H - panelH);

    glm::vec4 borderCol = glm::vec4(0.7f, 0.85f, 1.0f, 0.80f);
    glm::vec4 gradA = glm::vec4(0.18f, 0.30f, 0.80f, 0.88f);
    glm::vec4 gradB = glm::vec4(0.05f, 0.10f, 0.32f, 0.75f);

    Gui_DrawRoundedRect(guiShader,
        x - 3.0f, y - 3.0f,
        panelW + 6.0f, panelH + 6.0f,
        18.0f,
        borderCol);

    Gui_DrawRoundedRect45Grad(guiShader,
        x, y, panelW, panelH,
        14.0f,
        gradA, gradB);

    Gui_DrawDotHaloAroundRect(guiShader,
        x, y, panelW, panelH,
        8.0f, 2.0f, 32.0f,
        glm::vec4(0.90f, 0.98f, 1.0f, 0.80f));

    // Titre
    Gui_DrawText(gui, guiShader,
        "Prefabs",
        x + 26.0f, y + 10.0f,
        1.0f,
        glm::vec4(0.96f, 0.99f, 1.0f, 1.0f));

    float listY = y + 48.0f;
    float lineH = 22.0f;
    int   maxVis = (int)((panelH - 90.0f) / lineH);
    if (maxVis < 1) maxVis = 1;

    int count = (int)ui.files.size();
    int first = 0;

    if (ui.selectedIndex >= maxVis)
        first = ui.selectedIndex - maxVis + 1;

    for (int i = 0; i < maxVis && (first + i) < count; ++i)
    {
        int idx = first + i;
        float rowY = listY + i * lineH;
        bool  selected = (idx == ui.selectedIndex);

        // fond de la ligne sélectionnée
        if (selected)
        {
            glm::vec4 selBg = glm::vec4(0.26f, 0.32f, 0.66f, 0.95f);
            Gui_DrawRoundedRect(guiShader,
                x + 18.0f, rowY - 3.0f,
                panelW - 36.0f, lineH,
                8.0f,
                selBg);
        }

        std::string baseName = ui.files[idx];
        size_t dot = baseName.find_last_of('.');
        if (dot != std::string::npos)
            baseName.resize(dot);

        glm::vec4 textCol = selected
            ? glm::vec4(1.0f, 1.0f, 0.85f, 1.0f)
            : glm::vec4(0.93f, 0.97f, 1.0f, 1.0f);

        Gui_DrawText(gui, guiShader,
            baseName,
            x + 26.0f, rowY + 2.0f,
            0.9f,
            textCol);
    }

    std::string footer;
    if (ui.files.empty())
        footer = "no prefabs found";
    else
        footer = "UP/DOWN to select   ENTER to load   ESC to close";

    Gui_DrawText(gui, guiShader,
        footer,
        x + 26.0f, y + panelH - 26.0f,
        0.7f,
        glm::vec4(0.85f, 0.93f, 1.0f, 1.0f));
}



// ----------------------------------------------------------------------------
// Met à jour ui.edit* à partir de l'objet sélectionné et de sa shape
// ----------------------------------------------------------------------------
static void PrefabUI_SyncEditVolumeFromSelection(
    PrefabUIState& ui,
    VoxelWorld& world,
    const std::vector<signed char>& objShapeIndices,
    int selectedObject)
{
    if (selectedObject < 0 || selectedObject >= (int)objShapeIndices.size())
        return;

    int shapeIndex = objShapeIndices[selectedObject];
    if (shapeIndex < 0)
        return;

    // Si on a déjà le volume pour cette shape, ne rien refaire
    if (ui.editHasVolume && ui.editShapeIndex == shapeIndex)
        return;

    glm::ivec3 dim;
    std::vector<uint8_t> data;
    float voxelSize = 1.0f;

    if (!VoxelWorld_GetShapeVolumeForEdit(world, shapeIndex, dim, data, voxelSize))
    {
        // Impossible de récupérer le volume -> on désactive
        ui.editHasVolume = false;
        ui.editShapeIndex = -1;
        ui.editDim = glm::ivec3(0);
        ui.editData.clear();
        return;
    }

    ui.editHasVolume = true;
    ui.editShapeIndex = shapeIndex;
    ui.editDim = dim;
    ui.editData = std::move(data);
    ui.editVoxelSize = voxelSize;
    // Si tu veux vraiment décaler en world, remplis editOriginWorld ici.
    // Sinon tu peux le laisser à (0,0,0) tant que tu ne t'en sers pas ailleurs.
    ui.editOriginWorld = glm::vec3(0.0f);
}


// -----------------------------------------------------------------------------
// Interface publique
// -----------------------------------------------------------------------------
void PrefabUI_Init(PrefabUIState& ui)
{
    ui.namePopupOpen = false;
    ui.browserOpen = false;
    ui.nameBuffer.clear();
    ui.files.clear();
    ui.selectedIndex = 0;

    RefreshFileList(ui);
}

void PrefabUI_OnChar(PrefabUIState& ui, unsigned int codepoint)
{
    if (!ui.namePopupOpen)
        return;

    if (codepoint < 32 || codepoint > 126)
        return;

    char c = (char)codepoint;

    // Filtre quelques caractères interdits pour les noms de fichiers
    if (c == '\\' || c == '/' || c == ':' || c == '*' || c == '?' ||
        c == '"' || c == '<' || c == '>' || c == '|')
        return;

    if (ui.nameBuffer.size() >= 32)
        return;

    ui.nameBuffer.push_back(c);
}

void PrefabUI_Update(PrefabUIState& ui,
    GLFWwindow* window,
    VoxelWorld& world,
    const std::vector<signed char>& objShapeIndices,
    int selectedObject,
    bool inEditMode,
    bool menuOpen)
{
    // Si ton menu principal est ouvert, on ferme les popups prefab
    if (menuOpen)
    {
        ui.namePopupOpen = false;
        ui.browserOpen = false;
        ui.nameBuffer.clear();
        return;
    }

    if (inEditMode && selectedObject >= 0)
    {
        PrefabUI_SyncEditVolumeFromSelection(
            ui, world, objShapeIndices, selectedObject);
    }
    else
    {
        // en dehors du mode édition, on peut vider l'état d'édition
        ui.editHasVolume = false;
        ui.editShapeIndex = -1;
    }

    // Raccourcis R / P uniquement en mode édition
    if (inEditMode && !ui.namePopupOpen)
    {
        // R = save prefab (ouvre popup nom)
        if (KeyPressedOnce(window, GLFW_KEY_R) &&
            selectedObject >= 0)
        {
            ui.namePopupOpen = true;
            ui.nameBuffer.clear();
        }

        // P = browser prefabs
        if (KeyPressedOnce(window, GLFW_KEY_P))
        {
            ui.browserOpen = !ui.browserOpen;
            if (ui.browserOpen)
                RefreshFileList(ui);
        }
    }

    if (ui.namePopupOpen)
        UpdateNamePopup(ui, window, world, objShapeIndices, selectedObject);

    if (ui.browserOpen)
        UpdateBrowser(ui, window, world, objShapeIndices, selectedObject);
}

void PrefabUI_Draw(const PrefabUIState& ui,
    const GuiState& gui,
    Shader& guiShader,
    int screenW, int screenH)
{
    if (!ui.browserOpen && !ui.namePopupOpen)
        return;

    guiShader.use();
    guiShader.setVec2("uResolution", glm::vec2((float)screenW, (float)screenH));
    guiShader.setInt("uTex", 0);
    glActiveTexture(GL_TEXTURE0);

    if (ui.browserOpen)
        DrawBrowser(ui, gui, guiShader, screenW, screenH);

    if (ui.namePopupOpen)
        DrawNamePopup(ui, gui, guiShader, screenW, screenH);
}

// -------------------------------------------------------------------
// Cherche la bbox (en indices) des voxels non vides dans une grille
// -------------------------------------------------------------------
static bool FitVoxelGridToContent(
    const glm::ivec3& dim,
    const std::vector<uint8_t>& data,
    glm::ivec3& outMin,
    glm::ivec3& outMax)
{
    outMin = glm::ivec3(dim.x, dim.y, dim.z);
    outMax = glm::ivec3(-1, -1, -1);

    auto idx = [&](int x, int y, int z) -> size_t
        {
            return size_t(x + y * dim.x + z * dim.x * dim.y);
        };

    for (int z = 0; z < dim.z; ++z)
    {
        for (int y = 0; y < dim.y; ++y)
        {
            for (int x = 0; x < dim.x; ++x)
            {
                uint8_t v = data[idx(x, y, z)];
                if (v == 0u)
                    continue;

                if (x < outMin.x) outMin.x = x;
                if (y < outMin.y) outMin.y = y;
                if (z < outMin.z) outMin.z = z;

                if (x > outMax.x) outMax.x = x;
                if (y > outMax.y) outMax.y = y;
                if (z > outMax.z) outMax.z = z;
            }
        }
    }

    // tout est vide ?
    if (outMax.x < outMin.x ||
        outMax.y < outMin.y ||
        outMax.z < outMin.z)
    {
        return false;
    }

    return true;
}

// -------------------------------------------------------------------
// Coupe la grille aux bornes min/max et décale l'origine world
// pour que la géo ne bouge pas visuellement.
// -------------------------------------------------------------------
// -------------------------------------------------------------------
// Coupe la grille aux bornes min/max et décale l'origine world
// pour que la géo ne bouge pas visuellement.
// -------------------------------------------------------------------
static void ShrinkVoxelGridToContent(
    glm::ivec3& dim,
    std::vector<uint8_t>& data,
    glm::vec3& originWorld,
    float voxelWorldSize)
{
    glm::ivec3 minIdx, maxIdx;
    if (!FitVoxelGridToContent(dim, data, minIdx, maxIdx))
    {
        // tout est vide -> ne rien faire
        return;
    }

    glm::ivec3 newDim = (maxIdx - minIdx) + glm::ivec3(1);

    std::vector<uint8_t> newData;
    newData.resize(newDim.x * newDim.y * newDim.z, 0u);

    auto oldIdx = [&](int x, int y, int z) -> size_t
        {
            return size_t(x + y * dim.x + z * dim.x * dim.y);
        };

    auto newIdx = [&](int x, int y, int z) -> size_t
        {
            return size_t(x + y * newDim.x + z * newDim.x * newDim.y);
        };

    for (int z = minIdx.z; z <= maxIdx.z; ++z)
    {
        for (int y = minIdx.y; y <= maxIdx.y; ++y)
        {
            for (int x = minIdx.x; x <= maxIdx.x; ++x)
            {
                uint8_t v = data[oldIdx(x, y, z)];
                if (v == 0u)
                    continue;

                int nx = x - minIdx.x;
                int ny = y - minIdx.y;
                int nz = z - minIdx.z;

                newData[newIdx(nx, ny, nz)] = v;
            }
        }
    }

    // Décaler l'origine world pour que les cubes restent au même endroit
    glm::vec3 localShift = glm::vec3(minIdx) * voxelWorldSize;
    originWorld += localShift;

    dim = newDim;
    data = std::move(newData);
}
void PrefabUI_OnFitKey(
    PrefabUIState& ui,
    VoxelWorld& world,
    const std::vector<signed char>& objShapeIndices,
    std::vector<VoxelObject>& objects,
    int selectedObject)
{
    std::cout << "[DEBUG] PrefabUI_OnFitKey called\n";

    // 1) Vérifier qu'on a bien un objet sélectionné
    if (selectedObject < 0 || selectedObject >= (int)objShapeIndices.size())
    {
        std::cout << "[DEBUG]   no valid selectedObject -> abort\n";
        return;
    }

    int shapeIndex = objShapeIndices[selectedObject];
    if (shapeIndex < 0)
    {
        std::cout << "[DEBUG]   shapeIndex < 0 for selected object -> abort\n";
        return;
    }

    // 2) Récupérer le volume VOXEL_RES³ de cette shape depuis le VoxelWorld
    glm::ivec3 dim;
    std::vector<std::uint8_t> data;
    float voxelSize = 1.0f;

    if (!VoxelWorld_GetShapeVolumeForEdit(world, shapeIndex, dim, data, voxelSize))
    {
        std::cout << "[DEBUG]   VoxelWorld_GetShapeVolumeForEdit failed\n";
        return;
    }

    std::cout << "[DEBUG]   shapeIndex = " << shapeIndex
        << " dim = (" << dim.x << ", " << dim.y << ", " << dim.z << ")\n";

    // 3) Calculer la bbox des voxels non vides + shrink
    glm::vec3 originWorld(0.0f); // pas utilisé pour l'instant, mais la fonction le demande

    ShrinkVoxelGridToContent(
        dim,
        data,
        originWorld,
        voxelSize);

    std::cout << "[DEBUG]   after shrink, dim = ("
        << dim.x << ", " << dim.y << ", " << dim.z << ")\n";

    // 4) Réinjecter ce volume réduit dans le VoxelWorld
    VoxelWorld_ApplyFittedShapeVolume(world, shapeIndex, dim, data);

    // 5) Mettre à jour le scale d'OBB pour tous les objets qui utilisent cette shape
    glm::vec3 scale = glm::vec3(dim) / float(VOXEL_RES);

    std::cout << "[DEBUG]   obbScale = (" << scale.x << ", " << scale.y << ", " << scale.z << ")\n";

    for (auto& obj : objects)
    {
        if (obj.shapeIndex == shapeIndex)
        {
            obj.obbScale = scale;
        }
    }
}
