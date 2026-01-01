// Gui.cpp - Sanctuary style GUI, sky presets + smooth shadow, optimisé
#include "Gui.h"
#include "Shader.h"

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

// Si STB est déjà implémenté ailleurs, commente ces lignes.
#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb/stb_truetype.h"

struct GuiRect
{
    float x, y, w, h;
};

// --- état de la police TTF (atlas) ---
static stbtt_bakedchar g_FontChars[96]; // 96 glyphs : ASCII 32..127
static int   g_FontTexW = 0;
static int   g_FontTexH = 0;
static bool  g_FontReady = false;
static float g_FontPixelHeight = 16.0f;

static bool pointInRect(float px, float py, const GuiRect& r)
{
    return (px >= r.x && px <= r.x + r.w &&
        py >= r.y && py <= r.y + r.h);
}

// --- presets de ciel, réutilisés en Update + Draw ---
static const glm::vec3 SKY_PRESETS[3] =
{
    glm::vec3(.353, 0.686, 1), // day
    glm::vec3(1, 0.47, 0), // sunset
    glm::vec3(0.04, 0.08, 0.16)  // night
};

// ---------------------------------------------------------
// Init / textures
// ---------------------------------------------------------
void Gui_Init(GuiState& gui)
{
    gui.menuOpen = false;
    gui.skyColor = SKY_PRESETS[0];
    gui.mouseX = 0.0f;
    gui.mouseY = 0.0f;
    gui.cursorTexture = 0;
    gui.fontTexture = 0;
    gui.smoothShadows = false;
}

bool Gui_LoadFontTTF(GuiState& gui, const char* path, float pixelHeight)
{
    // 1) lire le fichier TTF en mémoire
    FILE* f = nullptr;

#ifdef _MSC_VER
    if (fopen_s(&f, path, "rb") != 0 || !f)
    {
        std::cerr << "Failed to open TTF font: " << path << "\n";
        return false;
    }
#else
    f = std::fopen(path, "rb");
    if (!f)
    {
        std::cerr << "Failed to open TTF font: " << path << "\n";
        return false;
    }
#endif

    std::fseek(f, 0, SEEK_END);
    long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);

    if (size <= 0)
    {
        std::fclose(f);
        std::cerr << "TTF file is empty: " << path << "\n";
        return false;
    }

    std::vector<unsigned char> ttfData(size);
    if (std::fread(ttfData.data(), 1, size, f) != (size_t)size)
    {
        std::fclose(f);
        std::cerr << "Failed to read TTF data: " << path << "\n";
        return false;
    }
    std::fclose(f);

    // 2) générer un atlas de glyphes (niveau de gris)
    g_FontPixelHeight = pixelHeight;
    g_FontTexW = 512;
    g_FontTexH = 512;

    std::vector<unsigned char> bitmap(g_FontTexW * g_FontTexH, 0);

    // 32..127 = 96 glyphes
    int firstChar = 32;
    int charCount = 96;

    int res = stbtt_BakeFontBitmap(
        ttfData.data(),        // ttf data
        0,                     // font index
        pixelHeight,           // pixel height
        bitmap.data(),         // output bitmap
        g_FontTexW,
        g_FontTexH,
        firstChar,             // first char
        charCount,             // num chars
        g_FontChars            // baked output
    );

    if (res <= 0)
    {
        std::cerr << "stbtt_BakeFontBitmap failed for font: " << path << "\n";
        return false;
    }

    // 3) convertir en texture RGBA (alpha = intensité, RGB = blanc)
    std::vector<unsigned char> rgba(g_FontTexW * g_FontTexH * 4);
    for (int i = 0; i < g_FontTexW * g_FontTexH; ++i)
    {
        unsigned char a = bitmap[i];
        rgba[4 * i + 0] = 255;
        rgba[4 * i + 1] = 255;
        rgba[4 * i + 2] = 255;
        rgba[4 * i + 3] = a;
    }

    if (gui.fontTexture == 0)
        glGenTextures(1, &gui.fontTexture);

    glBindTexture(GL_TEXTURE_2D, gui.fontTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,
        g_FontTexW, g_FontTexH,
        0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    g_FontReady = true;
    std::cout << "Loaded TTF font '" << path << "' at " << pixelHeight
        << "px into " << g_FontTexW << "x" << g_FontTexH << " atlas.\n";

    return true;
}

static GLuint loadTextureRGBA(const char* path)
{
    int w, h, n;
    stbi_uc* data = stbi_load(path, &w, &h, &n, 4); // force RGBA
    if (!data)
    {
        std::cerr << "stb_image failed to load: " << path << "\n";
        return 0;
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0,
        GL_RGBA, GL_UNSIGNED_BYTE, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    stbi_image_free(data);

    std::cout << "Loaded texture " << path << " (" << w << "x" << h << ", channels=" << n << ")\n";
    return tex;
}

bool Gui_LoadCursorTexture(GuiState& gui, const char* path)
{
    gui.cursorTexture = loadTextureRGBA(path);
    return gui.cursorTexture != 0;
}

bool Gui_LoadFontTexture(GuiState& gui, const char* path)
{
    gui.fontTexture = loadTextureRGBA(path);
    return gui.fontTexture != 0;
}

// ---------------------------------------------------------
// Texte TTF
// ---------------------------------------------------------
static void DrawTextLine(const GuiState& gui,
    Shader& guiShader,
    const std::string& text,
    float x, float y,
    float scale,
    const glm::vec4& color)
{
    if (!g_FontReady || gui.fontTexture == 0 || text.empty())
        return;

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gui.fontTexture);

    guiShader.setInt("uUseTexture", 1);
    guiShader.setInt("uIsCursor", 2);
    guiShader.setInt("uBgGradientMode", 0);
    guiShader.setInt("uRectGradientMode", 0);
    guiShader.setInt("uDotHaloMode", 0);
    guiShader.setVec4("uColor", color);
    guiShader.setFloat("uCornerRadius", 0.0f);

    float baseline = y + g_FontPixelHeight * scale * 0.8f;

    float penX = 0.0f;
    float penY = 0.0f;

    for (char c : text)
    {
        if (c == '\n')
        {
            penX = 0.0f;
            penY += g_FontPixelHeight * 1.3f;
            continue;
        }

        int ch = (unsigned char)c;
        if (ch < 32 || ch >= 128)
        {
            penX += g_FontPixelHeight * 0.5f;
            continue;
        }

        stbtt_aligned_quad q;
        stbtt_GetBakedQuad(
            g_FontChars,
            g_FontTexW, g_FontTexH,
            ch - 32,
            &penX, &penY,
            &q, 1
        );

        float gx0 = x + q.x0 * scale;
        float gy0 = baseline + q.y0 * scale;
        float gx1 = x + q.x1 * scale;
        float gy1 = baseline + q.y1 * scale;

        float gw = gx1 - gx0;
        float gh = gy1 - gy0;

        guiShader.setVec4("uTexRectUV", glm::vec4(q.s0, q.t0, q.s1, q.t1));
        guiShader.setVec4("uRect", glm::vec4(gx0, gy0, gw, gh));

        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
}

// ---------------------------------------------------------
// Helpers rect
// ---------------------------------------------------------
static void DrawRoundedRect(Shader& guiShader,
    float x, float y, float w, float h,
    float radius,
    const glm::vec4& color)
{
    guiShader.setVec4("uRect", glm::vec4(x, y, w, h));
    guiShader.setVec4("uColor", color);
    guiShader.setFloat("uCornerRadius", radius);
    guiShader.setInt("uUseTexture", 0);
    guiShader.setInt("uIsCursor", 0);
    guiShader.setInt("uBgGradientMode", 0);
    guiShader.setInt("uRectGradientMode", 0);
    guiShader.setInt("uDotHaloMode", 0);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

static void DrawRoundedRect45Grad(Shader& guiShader,
    float x, float y, float w, float h,
    float radius,
    const glm::vec4& colA,
    const glm::vec4& colB)
{
    guiShader.setVec4("uRect", glm::vec4(x, y, w, h));
    guiShader.setFloat("uCornerRadius", radius);
    guiShader.setInt("uUseTexture", 0);
    guiShader.setInt("uIsCursor", 0);
    guiShader.setInt("uBgGradientMode", 0);
    guiShader.setInt("uRectGradientMode", 1);
    guiShader.setInt("uDotHaloMode", 0);
    guiShader.setVec4("uRectGradColorA", colA);
    guiShader.setVec4("uRectGradColorB", colB);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    guiShader.setInt("uRectGradientMode", 0);
}

// Halo de points autour d'un rect : 1 seul draw, motif dans le shader
static void DrawDotHaloAroundRect(Shader& guiShader,
    float x, float y, float w, float h,
    float step,
    float innerRadius,
    float outerRadius,
    const glm::vec4& baseColor)
{
    guiShader.setInt("uUseTexture", 0);
    guiShader.setInt("uIsCursor", 0);
    guiShader.setInt("uBgGradientMode", 0);
    guiShader.setInt("uRectGradientMode", 0);

    float bx = x - outerRadius;
    float by = y - outerRadius;
    float bw = w + 2.0f * outerRadius;
    float bh = h + 2.0f * outerRadius;

    guiShader.setVec4("uRect", glm::vec4(bx, by, bw, bh));
    guiShader.setVec4("uColor", baseColor);
    guiShader.setFloat("uCornerRadius", 0.0f);

    guiShader.setInt("uDotHaloMode", 1);
    guiShader.setVec4("uHaloInnerRect", glm::vec4(x, y, w, h));
    guiShader.setFloat("uHaloInnerRadius", innerRadius);
    guiShader.setFloat("uHaloOuterRadius", outerRadius);
    guiShader.setFloat("uHaloStep", step);
    guiShader.setFloat("uHaloDotRadius", 0.1f);

    glDrawArrays(GL_TRIANGLES, 0, 6);

    guiShader.setInt("uDotHaloMode", 0);
}

// Gradient de fond plein écran (UN seul quad, vertical)
static void DrawBackgroundGradient(Shader& guiShader,
    int screenW, int screenH)
{
    guiShader.setVec4("uRect", glm::vec4(0.0f, 0.0f,
        (float)screenW, (float)screenH));
    guiShader.setFloat("uCornerRadius", 0.0f);
    guiShader.setInt("uUseTexture", 0);
    guiShader.setInt("uIsCursor", 0);
    guiShader.setInt("uRectGradientMode", 0);
    guiShader.setInt("uDotHaloMode", 0);

    glm::vec4 topCol = glm::vec4(0.35f, 0.45f, 0.85f, 0.22f);
    glm::vec4 bottomCol = glm::vec4(0.03f, 0.06f, 0.18f, 0.10f);

    guiShader.setInt("uBgGradientMode", 1);
    guiShader.setVec4("uBgTopColor", topCol);
    guiShader.setVec4("uBgBottomColor", bottomCol);

    glDrawArrays(GL_TRIANGLES, 0, 6);

    guiShader.setInt("uBgGradientMode", 0);
}

// ---------------------------------------------------------
// Bouton Sanctuary pour options (sky preset + smooth shadow)
// ---------------------------------------------------------
static void DrawOptionButton(const GuiState& gui,
    Shader& guiShader,
    const std::string& label,
    const std::string& subLabel,
    const GuiRect& rect,
    bool active,
    bool showColorChip,
    const glm::vec3& chipColor)
{
    bool hovered = pointInRect(gui.mouseX, gui.mouseY, rect);

    glm::vec4 frameCol = glm::vec4(0.75f, 0.85f, 1.0f, 0.55f);
    glm::vec4 innerCol = glm::vec4(0.12f, 0.18f, 0.35f, 0.70f);

    if (active)
        innerCol = glm::vec4(0.18f, 0.25f, 0.50f, 0.85f);
    if (hovered)
        innerCol = glm::vec4(0.24f, 0.34f, 0.66f, 0.95f);

    float radius = 10.0f;

    // Frame
    DrawRoundedRect(guiShader,
        rect.x - 2.0f, rect.y - 2.0f,
        rect.w + 4.0f, rect.h + 4.0f,
        radius + 3.0f,
        frameCol);

    // Intérieur
    DrawRoundedRect(guiShader,
        rect.x, rect.y, rect.w, rect.h,
        radius,
        innerCol);

    float chipSize = rect.h - 12.0f;
    float textX = rect.x + 10.0f;

    if (showColorChip)
    {
        float chipX = rect.x + 8.0f;
        float chipY = rect.y + (rect.h - chipSize) * 0.5f;

        DrawRoundedRect(guiShader,
            chipX, chipY,
            chipSize, chipSize,
            4.0f,
            glm::vec4(chipColor, 1.0f));

        textX = chipX + chipSize + 8.0f;
    }

    float textY = rect.y + 8.0f;

    glm::vec4 labelCol = glm::vec4(0.95f, 0.98f, 1.0f, 1.0f);
    glm::vec4 subCol = glm::vec4(0.7f, 0.85f, 1.0f, 1.0f);

    DrawTextLine(gui, guiShader, label, textX, textY, 1.0f, labelCol);
    if (!subLabel.empty())
    {
        DrawTextLine(gui, guiShader, subLabel,
            textX, textY + 13.0f,
            0.75f, subCol);
    }
}

// ---------------------------------------------------------
// Gui_Update : clics / options (panneau central)
// ---------------------------------------------------------
void Gui_Update(GuiState& gui,
    bool menuOpen,
    float mouseX, float mouseY,
    bool mouseClicked,
    int screenW, int screenH)
{
    gui.menuOpen = menuOpen;
    gui.mouseX = mouseX;
    gui.mouseY = mouseY;

    if (!menuOpen || !mouseClicked)
        return;

    float panelW = screenW * 0.55f;
    float panelH = screenH * 0.55f;
    float panelX = 0.5f * (screenW - panelW);
    float panelY = 0.5f * (screenH - panelH);

    float midW = panelW * 0.82f;
    float midX = panelX + (panelW - midW) * 0.5f;
    float midY = panelY + 80.0f;

    float btnW = midW * 0.92f;
    float btnH = 38.0f;
    float btnX = midX + (midW - btnW) * 0.5f;
    float btnGap = 14.0f;

    GuiRect skyRects[3];
    for (int i = 0; i < 3; ++i)
    {
        float y = midY + (float)i * (btnH + btnGap);
        skyRects[i] = GuiRect{ btnX, y, btnW, btnH };
    }

    float toggleY = midY + 3.0f * (btnH + btnGap) + 10.0f;
    GuiRect toggleRect{ btnX, toggleY, btnW, btnH };

    // Clic sur un preset
    for (int i = 0; i < 3; ++i)
    {
        if (pointInRect(mouseX, mouseY, skyRects[i]))
        {
            gui.skyColor = SKY_PRESETS[i];
            return;
        }
    }

    // Clic sur Smooth shadow
    if (pointInRect(mouseX, mouseY, toggleRect))
    {
        gui.smoothShadows = !gui.smoothShadows;
        std::cout << "Smooth shadow: " << (gui.smoothShadows ? "ON" : "OFF") << "\n";
        return;
    }
}

// ---------------------------------------------------------
// Gui_Draw : panneau Sanctuary centré
// ---------------------------------------------------------
void Gui_Draw(const GuiState& gui,
    Shader& guiShader,
    int screenW, int screenH)
{
    if (!gui.menuOpen)
        return;

    guiShader.use();
    guiShader.setVec2("uResolution", glm::vec2((float)screenW, (float)screenH));
    guiShader.setInt("uTex", 0);

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glActiveTexture(GL_TEXTURE0);

    // Fond gradient
    DrawBackgroundGradient(guiShader, screenW, screenH);

    // Panneau principal
    float panelW = screenW * 0.55f;
    float panelH = screenH * 0.55f;
    float panelX = 0.5f * (screenW - panelW);
    float panelY = 0.5f * (screenH - panelH);

    float borderThickness = 3.0f;
    float outerRadius = 22.0f;
    float innerRadius = 18.0f;

    glm::vec4 panelBorder = glm::vec4(0.7f, 0.85f, 1.0f, 0.75f);
    glm::vec4 panelGradA = glm::vec4(0.18f, 0.30f, 0.80f, 0.72f);
    glm::vec4 panelGradB = glm::vec4(0.05f, 0.10f, 0.32f, 0.55f);

    // Bord
    DrawRoundedRect(guiShader,
        panelX - borderThickness,
        panelY - borderThickness,
        panelW + 2.0f * borderThickness,
        panelH + 2.0f * borderThickness,
        outerRadius,
        panelBorder);

    // Intérieur avec gradient 45°
    DrawRoundedRect45Grad(guiShader,
        panelX, panelY, panelW, panelH,
        innerRadius,
        panelGradA, panelGradB);

    // Halo de points à l’extérieur
    DrawDotHaloAroundRect(guiShader,
        panelX, panelY, panelW, panelH,
        8.0f, 2.0f, 36.0f,
        glm::vec4(0.90f, 0.98f, 1.0f, 0.80f));

    // Titre
    DrawTextLine(gui, guiShader,
        "Bloxyde Settings",
        panelX + 40.0f, panelY + 10.0f,
        1.2f,
        glm::vec4(0.96f, 0.99f, 1.0f, 1.0f));

    // Colonne centrale
    float midW = panelW * 0.82f;
    float midX = panelX + (panelW - midW) * 0.5f;
    float midY = panelY + 80.0f;

    // Top bar
    float midTopBarH = 36.0f;
    glm::vec4 midTopColA = glm::vec4(0.14f, 0.20f, 0.48f, 0.78f);
    glm::vec4 midTopColB = glm::vec4(0.09f, 0.13f, 0.34f, 0.70f);
    DrawRoundedRect45Grad(guiShader,
        midX, panelY + 42.0f,
        midW, midTopBarH,
        14.0f,
        midTopColA, midTopColB);

    DrawTextLine(gui, guiShader,
        "world settings",
        midX + 12.0f, panelY + 50.0f,
        0.9f,
        glm::vec4(0.94f, 0.98f, 1.0f, 1.0f));

    // Boutons
    float btnW = midW * 0.92f;
    float btnH = 38.0f;
    float btnX = midX + (midW - btnW) * 0.5f;
    float btnGap = 14.0f;

    GuiRect skyRects[3];
    for (int i = 0; i < 3; ++i)
    {
        float y = midY + (float)i * (btnH + btnGap);
        skyRects[i] = GuiRect{ btnX, y, btnW, btnH };
    }

    float toggleY = midY + 3.0f * (btnH + btnGap) + 10.0f;
    GuiRect toggleRect{ btnX, toggleY, btnW, btnH };

    const char* skyLabel[3] = {
        "Day Light",
        "Sun Set",
        "Night Sky"
    };
    const char* skySub[3] = {
        "clear blue color",
        "orange fading sun light",
        "night ambient light"
    };

    for (int i = 0; i < 3; ++i)
    {
        bool active = glm::length(gui.skyColor - SKY_PRESETS[i]) < 0.001f;
        DrawOptionButton(gui, guiShader,
            skyLabel[i],
            skySub[i],
            skyRects[i],
            active,
            true,
            SKY_PRESETS[i]);
    }

    std::string smoothTitle = "Smooth shadow";
    std::string smoothSub = gui.smoothShadows ? "state: [ON]  // soften voxel normals"
        : "state: [OFF] // sharp voxel faces";
    DrawOptionButton(gui, guiShader,
        smoothTitle,
        smoothSub,
        toggleRect,
        gui.smoothShadows,
        false,
        glm::vec3(0.0f));

    // Curseur custom
    if (gui.cursorTexture != 0)
    {
        float cursorW = 28.0f;
        float cursorH = 28.0f;
        float cx = gui.mouseX - cursorW * 0.5f;
        float cy = gui.mouseY - cursorH * 0.5f;

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, gui.cursorTexture);

        guiShader.setInt("uUseTexture", 1);
        guiShader.setInt("uIsCursor", 1);
        guiShader.setInt("uBgGradientMode", 0);
        guiShader.setInt("uRectGradientMode", 0);
        guiShader.setInt("uDotHaloMode", 0);
        guiShader.setVec4("uRect", glm::vec4(cx, cy, cursorW, cursorH));
        guiShader.setVec4("uTexRectUV", glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));
        guiShader.setVec4("uColor", glm::vec4(1.0f));
        guiShader.setFloat("uCornerRadius", 0.0f);

        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    glDisable(GL_BLEND);
}

// ---------------------------------------------------------
// Barre de matériaux en bas de l'écran (mode édition)
// ---------------------------------------------------------
void Gui_DrawMaterialBar(const GuiState& gui,
    Shader& guiShader,
    int screenW, int screenH,
    const glm::vec3* materialColors,
    int materialCount,
    int selectedMaterial,
    bool editMode)
{
    if (!editMode)
        return;
    if (materialCount <= 1 || !materialColors)
        return;

    guiShader.use();
    guiShader.setVec2("uResolution", glm::vec2((float)screenW, (float)screenH));
    guiShader.setInt("uTex", 0);

    // Bandeau de fond
    float barW = screenW * 0.6f;
    float barH = 80.0f;
    float barX = 0.5f * (screenW - barW);
    float barY = (float)screenH - barH - 24.0f;

    glm::vec4 barBg = glm::vec4(0.03f, 0.05f, 0.16f, 0.90f);
    DrawRoundedRect(guiShader, barX, barY, barW, barH, 20.0f, barBg);

    // Petit titre
    DrawTextLine(gui, guiShader,
        "edit mode  // scroll to change material, LMB add / RMB erase",
        barX + 16.0f, barY + 8.0f,
        0.7f,
        glm::vec4(0.85f, 0.95f, 1.0f, 1.0f));

    // On ne veut pas utiliser le matériau 0 (air)
    int maxUsable = materialCount - 1;
    if (maxUsable <= 0)
        return;

    auto wrapMat = [maxUsable](int m) -> int
        {
            // matériaux 1..maxUsable
            int n = maxUsable;
            int k = (m - 1) % n;
            if (k < 0) k += n;
            return k + 1;
        };

    int centerMat = selectedMaterial;
    if (centerMat < 1)          centerMat = 1;
    if (centerMat > maxUsable)  centerMat = maxUsable;

    // 9 slots : -4 .. +4 autour du centre
    const int slots = 9;
    float baseSize = barH * 0.45f;

    for (int j = 0; j < slots; ++j)
    {
        int offset = j - 4;
        bool center = (offset == 0);
        float scale = center ? 1.4f : 0.9f;

        int matIndex = wrapMat(centerMat + offset);

        glm::vec3 col = materialColors[matIndex];

        float slotSize = baseSize * scale;

        float cx = barX + ((float)j + 0.5f) / (float)slots * barW;
        float cy = barY + barH * 0.55f;

        float sx = cx - slotSize * 0.5f;
        float sy = cy - slotSize * 0.5f;
        float radius = slotSize * 0.30f;

        // Cadre du slot central
        if (center)
        {
            glm::vec4 frameCol = glm::vec4(0.95f, 0.98f, 1.0f, 0.95f);
            DrawRoundedRect(guiShader,
                sx - 4.0f, sy - 4.0f,
                slotSize + 8.0f, slotSize + 8.0f,
                radius + 4.0f,
                frameCol);
        }

        glm::vec4 chipCol = glm::vec4(col, center ? 1.0f : 0.8f);
        DrawRoundedRect(guiShader,
            sx, sy,
            slotSize, slotSize,
            radius,
            chipCol);

        // Petit numéro de matériau
        std::string idText = std::to_string(matIndex);
        float textScale = center ? 0.9f : 0.7f;
        glm::vec4 textCol = glm::vec4(0.95f, 0.98f, 1.0f, 1.0f);

        DrawTextLine(gui, guiShader,
            idText,
            sx + 4.0f,
            sy + slotSize + 4.0f,
            textScale,
            textCol);
    }
}




// -----------------------------------------------------------------------------
// Helpers publics pour réutiliser le style Sanctuary depuis d'autres modules
// -----------------------------------------------------------------------------
void Gui_DrawText(const GuiState& gui,
    Shader& guiShader,
    const std::string& text,
    float x, float y,
    float scale,
    const glm::vec4& color)
{
    DrawTextLine(gui, guiShader, text, x, y, scale, color);
}

void Gui_DrawRoundedRect(Shader& guiShader,
    float x, float y, float w, float h,
    float radius,
    const glm::vec4& color)
{
    DrawRoundedRect(guiShader, x, y, w, h, radius, color);
}

void Gui_DrawRoundedRect45Grad(Shader& guiShader,
    float x, float y, float w, float h,
    float radius,
    const glm::vec4& colA,
    const glm::vec4& colB)
{
    DrawRoundedRect45Grad(guiShader, x, y, w, h, radius, colA, colB);
}

void Gui_DrawDotHaloAroundRect(Shader& guiShader,
    float x, float y, float w, float h,
    float step,
    float innerRadius,
    float outerRadius,
    const glm::vec4& baseColor)
{
    DrawDotHaloAroundRect(guiShader, x, y, w, h, step, innerRadius, outerRadius, baseColor);
}
