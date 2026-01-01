// Gui.h
#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>

class Shader;

struct GuiState
{
    bool      menuOpen; //
    glm::vec3 skyColor;
    float     mouseX;
    float     mouseY;
    GLuint    cursorTexture;
    GLuint    fontTexture;
    bool      smoothShadows;
};

// Init / ressources
void Gui_Init(GuiState& gui);
bool Gui_LoadCursorTexture(GuiState& gui, const char* path);
bool Gui_LoadFontTexture(GuiState& gui, const char* path);
bool Gui_LoadFontTTF(GuiState& gui, const char* path, float pixelHeight);

// Logique du menu Sanctuary
void Gui_Update(GuiState& gui,
    bool menuOpen,
    float mouseX, float mouseY,
    bool mouseClicked,
    int screenW, int screenH);

// Rendu du panneau Sanctuary
void Gui_Draw(const GuiState& gui,
    Shader& guiShader,
    int screenW, int screenH);

// Barre de sélection de matériaux (en bas de l'écran)
void Gui_DrawMaterialBar(const GuiState& gui,
    Shader& guiShader,
    int screenW, int screenH,
    const glm::vec3* materialColors,
    int materialCount,
    int selectedMaterial,
    bool editMode);


// Helpers de dessin réutilisables (Sanctuary style)
void Gui_DrawText(const GuiState& gui,
    Shader& guiShader,
    const std::string& text,
    float x, float y,
    float scale,
    const glm::vec4& color);

void Gui_DrawRoundedRect(Shader& guiShader,
    float x, float y, float w, float h,
    float radius,
    const glm::vec4& color);

void Gui_DrawRoundedRect45Grad(Shader& guiShader,
    float x, float y, float w, float h,
    float radius,
    const glm::vec4& colA,
    const glm::vec4& colB);

void Gui_DrawDotHaloAroundRect(Shader& guiShader,
    float x, float y, float w, float h,
    float step,
    float innerRadius,
    float outerRadius,
    const glm::vec4& baseColor);