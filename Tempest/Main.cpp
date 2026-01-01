#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <iostream>
#include <vector>
#include <ctime>
#include <cstdlib>
#include <algorithm>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Shader.h"
#include "Gui.h"
#include "Camera.h"
#include "Input.h"
#include "VoxelWorld.h"
#include "VoxelObject.h"
#include "Picking.h"
#include "Drag.h"
#include "Render.h"
#include "PrefabUI.h"
#include "TerrainGen.h"

// =======================================================================
// CALLBACKS (redirigent vers nos modules)
// =======================================================================

static CameraState gCamera;
static InputState  gInput;
static PrefabUIState gPrefabUI;


void mouse_pos_callback(GLFWwindow* w, double x, double y)
{
    gInput.mouseX = x;
    gInput.mouseY = y;

    // Mise à jour caméra
    Camera_OnMouseMove(gCamera, x, y, gInput.menuOpen);
}

void scroll_callback(GLFWwindow* w, double xo, double yo)
{
    Input_OnScroll(gInput, xo, yo);
}

void char_callback(GLFWwindow* w, unsigned int codepoint)
{
    PrefabUI_OnChar(gPrefabUI, codepoint);
}

// =======================================================================
// MAIN
// =======================================================================

// Upload d'une shape 64x64x64 dans la texture 3D de shapes.
// (On auto-détecte si les shapes sont packées en X/Y/Z)
static void UploadShape64(GLuint tex3D, int shapeIndex, const signed char* data64)
{
    glBindTexture(GL_TEXTURE_3D, tex3D);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    GLint w = 0, h = 0, d = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_3D, 0, GL_TEXTURE_WIDTH, &w);
    glGetTexLevelParameteriv(GL_TEXTURE_3D, 0, GL_TEXTURE_HEIGHT, &h);
    glGetTexLevelParameteriv(GL_TEXTURE_3D, 0, GL_TEXTURE_DEPTH, &d);

    // Layout le plus courant : (64,64,64*VOXEL_SHAPES)
    if (w == CHUNK_SIZE && h == CHUNK_SIZE && d == CHUNK_SIZE * VOXEL_SHAPES)
    {
        glTexSubImage3D(GL_TEXTURE_3D, 0,
            0, 0, shapeIndex * CHUNK_SIZE,
            CHUNK_SIZE, CHUNK_SIZE, CHUNK_SIZE,
            GL_RED_INTEGER, GL_BYTE,
            data64);
        return;
    }

    // Autres layouts possibles
    if (h == CHUNK_SIZE && d == CHUNK_SIZE && w == CHUNK_SIZE * VOXEL_SHAPES)
    {
        glTexSubImage3D(GL_TEXTURE_3D, 0,
            shapeIndex * CHUNK_SIZE, 0, 0,
            CHUNK_SIZE, CHUNK_SIZE, CHUNK_SIZE,
            GL_RED_INTEGER, GL_BYTE,
            data64);
        return;
    }

    if (w == CHUNK_SIZE && d == CHUNK_SIZE && h == CHUNK_SIZE * VOXEL_SHAPES)
    {
        glTexSubImage3D(GL_TEXTURE_3D, 0,
            0, shapeIndex * CHUNK_SIZE, 0,
            CHUNK_SIZE, CHUNK_SIZE, CHUNK_SIZE,
            GL_RED_INTEGER, GL_BYTE,
            data64);
        return;
    }

    std::cerr << "[UploadShape64] Layout inconnu (" << w << "," << h << "," << d
        << ") - impossible d'uploader la shape." << std::endl;
}

int main()
{
    std::srand(unsigned(std::time(nullptr)));

    // -------------------------------------------------------------
    // Init GLFW
    // -------------------------------------------------------------
    if (!glfwInit())
    {
        std::cerr << "Failed to init GLFW.\n";
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    int winW = 1600;
    int winH = 900;

    GLFWwindow* window = glfwCreateWindow(winW, winH, "Bloxyde", nullptr, nullptr);
    if (!window)
    {
        std::cerr << "Failed to create window.\n"; return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSetCursorPosCallback(window, mouse_pos_callback);
    glfwSetScrollCallback(window, scroll_callback);
    glfwSetCharCallback(window, char_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    // -------------------------------------------------------------
    // Init GLAD
    // -------------------------------------------------------------
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cerr << "Failed to init GLAD.\n"; return -1;
    }

    glViewport(0, 0, winW, winH);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);

    // -------------------------------------------------------------
    // Screen quad
    // -------------------------------------------------------------
    GLuint quadVAO;
    glGenVertexArrays(1, &quadVAO);
    glBindVertexArray(quadVAO);

    // -------------------------------------------------------------
    // OBB lines
    // -------------------------------------------------------------
    float cubeLines[] =
    {
        0,0,0, 1,0,0,  0,0,0, 0,1,0,  0,0,0, 0,0,1,
        1,0,0, 1,1,0,  1,0,0, 1,0,1,
        0,1,0, 1,1,0,  0,1,0, 0,1,1,
        1,1,0, 1,1,1,
        0,0,1, 1,0,1,  0,0,1, 0,1,1,
        1,0,1, 1,1,1,  0,1,1, 1,1,1
    };

    GLuint obbVAO, obbVBO;
    glGenVertexArrays(1, &obbVAO);
    glGenBuffers(1, &obbVBO);
    glBindVertexArray(obbVAO);
    glBindBuffer(GL_ARRAY_BUFFER, obbVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(cubeLines), cubeLines, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glBindVertexArray(0);

    // -------------------------------------------------------------
    // Shaders
    // -------------------------------------------------------------
    Shader rayShader;
    Shader guiShader;
    Shader obbShader;

    if (!rayShader.loadFile("raytracing.glsl")) { std::cerr << "RT shader fail.\n"; return -1; }
    if (!guiShader.loadFile("gui.glsl")) { std::cerr << "GUI shader fail.\n"; return -1; }
    if (!obbShader.loadFile("obb.glsl")) { std::cerr << "OBB shader fail.\n"; return -1; }

    // -------------------------------------------------------------
    // GUI state
    // -------------------------------------------------------------
    GuiState gui;
    Gui_Init(gui);
    Gui_LoadCursorTexture(gui, "cursor.png");
    Gui_LoadFontTTF(gui, "font.ttf", 16.0f);

    // -------------------------------------------------------------
    // Camera / Input
    // -------------------------------------------------------------
    Camera_Init(gCamera);
    Input_Init(gInput);
    PrefabUI_Init(gPrefabUI);


    // -------------------------------------------------------------
    // Palette 256 couleurs
    // -------------------------------------------------------------
    std::vector<uint8_t> palette(256 * 4);
    palette[0] = 0; palette[1] = 0; palette[2] = 0; palette[3] = 0; // air : spec=0

    for (int i = 1; i < 256; i++)
    {
        palette[i * 4 + 0] = uint8_t((i) % 255);
        palette[i * 4 + 1] = uint8_t((i * 13) % 255);
        palette[i * 4 + 2] = uint8_t((i * 83) % 255);
        palette[i * 4 + 3] = 255; // on mettra à jour l'alpha juste après
    }

    glm::vec3 materialColors[256];
    for (int i = 0; i < 256; i++)
    {
        materialColors[i].r = palette[i * 4 + 0] / 255.0f;
        materialColors[i].g = palette[i * 4 + 1] / 255.0f;
        materialColors[i].b = palette[i * 4 + 2] / 255.0f;
    }

    // Utiliser l'alpha comme "specular" (0..1) basé sur la luminosité
    for (int i = 0; i < 256; i++)
    {
        float r = materialColors[i].r;
        float g = materialColors[i].g;
        float b = materialColors[i].b;

        // luminance "perçue"
        float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;

        float spec = lum;          // matériaux clairs -> plus spéculaires
        if (i == 0) spec = 0.0f;   // air: pas de spec
        if (spec < 0.1f) spec = 0.1f; // petit minimum pour voir le highlight
        if (spec > 1.0f) spec = 1.0f;

        palette[i * 4 + 3] = static_cast<uint8_t>(spec * 255.0f);
    }


    GLuint paletteTex;
    glGenTextures(1, &paletteTex);
    glBindTexture(GL_TEXTURE_1D, paletteTex);
    glTexImage1D(GL_TEXTURE_1D, 0, GL_RGBA8, 256, 0, GL_RGBA, GL_UNSIGNED_BYTE, palette.data());
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    // -------------------------------------------------------------
    // Voxel World
    // -------------------------------------------------------------
    VoxelWorld voxelWorld;
    VoxelWorld_Init(voxelWorld);

    // Tu peux garder tes shapes "random/cubes" pour les tests,
    // on va juste écraser une plage de shapes pour le terrain.
    VoxelWorld_GenerateRandom(voxelWorld);
    VoxelWorld_GenerateCubes(voxelWorld);

    // -------------------------------------------------------------
    // Objets voxelisés (on les crée AVANT le worldgen pour pousser le terrain dedans)
    // -------------------------------------------------------------
    std::vector<VoxelObject> objects;
    objects.reserve(MAX_OBJECTS);

    // texture 1D côté GPU a une taille fixe = MAX_OBJECTS
    std::vector<signed char> objShapeIndices(MAX_OBJECTS, 0);

    auto PushObject = [&](const glm::mat4& M, const glm::vec3& posWorld, int shapeIdx)
        {
            int objId = (int)objects.size();
            if (objId >= MAX_OBJECTS) return -1;
            glm::ivec3 cell = glm::ivec3(posWorld);
            objects.emplace_back(M, cell, shapeIdx);
            objShapeIndices[objId] = (signed char)shapeIdx;
            return objId;
        };

    // -------------------------------------------------------------
    // World-gen : plusieurs chunks terrain alignés (grille) + déco non alignée
    //
    // Important échelle:
    // - 1 bloc MC = 1 unité monde (WORLD_SIZE est donc en "blocs")
    // - 16 mini-voxels = 1 bloc MC
    // - 1 chunk (64^3 mini-voxels) = 4 blocs MC => taille monde = 4.0
    // -------------------------------------------------------------
    const float CHUNK_WORLD_SIZE = 4.0f;              // en blocs (unités monde)
    const int   CHUNK_WORLD_CELLS = (int)CHUNK_WORLD_SIZE; // =4

    // Réserve 2 shapes à la fin pour les prefabs (arbres/fleurs)
    const int SHAPE_TREE = VOXEL_SHAPES - 2;
    const int SHAPE_FLOWER = VOXEL_SHAPES - 1;

    // Les shapes terrain seront [0 .. TERRAIN_SHAPES-1]
    const int TERRAIN_SHAPE_FIRST = 0;
    const int TERRAIN_SHAPE_CAP = std::max(0, VOXEL_SHAPES - 2);

    // Demande utilisateur : grille de chunks (32x32x16).
    // ⚠️ On clamp automatiquement si WORLD_SIZE / VOXEL_SHAPES / MAX_OBJECTS ne suffisent pas.
    const int WANT_CHUNKS_X = 32;
    const int WANT_CHUNKS_Z = 32;
    const int WANT_CHUNKS_Y = 16;

    const int MAX_CHUNKS_X = std::max(1, WORLD_SIZE / CHUNK_WORLD_CELLS);
    const int MAX_CHUNKS_Z = std::max(1, WORLD_SIZE / CHUNK_WORLD_CELLS);
    const int MAX_CHUNKS_Y = std::max(1, WORLD_SIZE / CHUNK_WORLD_CELLS);

    int chunksX = std::min(WANT_CHUNKS_X, MAX_CHUNKS_X);
    int chunksZ = std::min(WANT_CHUNKS_Z, MAX_CHUNKS_Z);
    int chunksY = std::min(WANT_CHUNKS_Y, MAX_CHUNKS_Y);

    // Paramètres terrain (en BLOCS MC)
    TerrainParams tp;
    tp.seed = 42;
    tp.baseHeightBlocks = 18.0f;     // monte le terrain, sinon tu restes très bas
    tp.amplitudeBlocks = 8.0f;
    tp.frequency = 0.06f;     // fréquence en "1/bloc" (plus petit = vagues plus larges)
    tp.seaLevelBlocks = 16.0f;
    tp.octaves = 5;

    // 1) Upload prefabs déco (tree/flower) => 2 shapes
    {
        auto treeU8 = MakeTreePrefab();
        auto flowerU8 = MakeFlowerPrefab();

        std::vector<signed char> treeVox(treeU8.size());
        std::vector<signed char> flowerVox(flowerU8.size());

        for (size_t i = 0; i < treeU8.size(); ++i)   treeVox[i] = (signed char)treeU8[i];
        for (size_t i = 0; i < flowerU8.size(); ++i) flowerVox[i] = (signed char)flowerU8[i];

        UploadShape64(voxelWorld.texture3D, SHAPE_TREE, treeVox.data());
        UploadShape64(voxelWorld.texture3D, SHAPE_FLOWER, flowerVox.data());
    }

    // 2) Génération + upload des chunks terrain
    // Chaque chunk unique consomme 1 shape 64^3 dans voxelWorld.texture3D.
    // => Si VOXEL_SHAPES est petit, on ne pourra pas faire une grille énorme.
    const int wantedTotalChunks = chunksX * chunksY * chunksZ;
    const int maxChunksByShapes = TERRAIN_SHAPE_CAP;

    // On garde un peu de marge côté objets pour la déco
    const int maxChunksByObjects = std::max(0, MAX_OBJECTS - 2048);
    const int maxTotalChunks = std::min({ wantedTotalChunks, maxChunksByShapes, maxChunksByObjects });

    if (maxTotalChunks < wantedTotalChunks)
    {
        std::cout
            << "[WorldGen] ATTENTION: demande = " << wantedTotalChunks << " chunks, "
            << "limite shapes=" << maxChunksByShapes << ", limite objects~=" << maxChunksByObjects
            << " => on génère " << maxTotalChunks << " chunks. ";
    }

    // On place la grille à l'origine (0,0,0), alignée sur 4
    const glm::vec3 worldOrigin(0.0f, 0.0f, 0.0f);

    std::vector<signed char> terrainVoxI8;
    terrainVoxI8.resize(CHUNK_SIZE * CHUNK_SIZE * CHUNK_SIZE);

    int terrainChunkCount = 0;
    int terrainShapeIndex = TERRAIN_SHAPE_FIRST;

    for (int cz = 0; cz < chunksZ && terrainChunkCount < maxTotalChunks; ++cz)
        for (int cy = 0; cy < chunksY && terrainChunkCount < maxTotalChunks; ++cy)
            for (int cx = 0; cx < chunksX && terrainChunkCount < maxTotalChunks; ++cx)
            {
                glm::ivec3 chunkCoord(cx, cy, cz);

                // Générer les voxels (CPU)
                VoxelChunk chunk(chunkCoord);
                GenerateTerrainChunk(chunk, tp);

                // Upload dans une shape dédiée
                for (size_t i = 0; i < chunk.vox.size(); ++i)
                    terrainVoxI8[i] = (signed char)chunk.vox[i];

                UploadShape64(voxelWorld.texture3D, terrainShapeIndex, terrainVoxI8.data());

                // Créer l'objet chunk, aligné à la grille monde (1 unité = 1 bloc)
                glm::vec3 chunkPosBlocks = worldOrigin + glm::vec3(cx, cy, cz) * CHUNK_WORLD_SIZE;

                glm::mat4 M(1.0f);
                M = glm::translate(M, chunkPosBlocks);
                M = glm::scale(M, glm::vec3(CHUNK_WORLD_SIZE));

                PushObject(M, chunkPosBlocks, terrainShapeIndex);

                ++terrainChunkCount;
                ++terrainShapeIndex;
            }

    // Si VoxelWorld_UploadShapeInfo() recalcule (fit/obb/etc), on veut qu'il voie nos uploads.
    VoxelWorld_UploadShapeInfo(voxelWorld);

    // 3) Déco (arbres/fleurs) : instances non alignées
    // Spawn en coord "micro-voxels monde", puis conversion en blocs: posBlocks = posMicro / 16.
    const int maxDeco = std::max(0, MAX_OBJECTS - (int)objects.size());
    int decoAdded = 0;

    std::vector<DecoInstance> deco;
    deco.reserve(4096);

    // On spawn sur tous les chunks de surface (SpawnDecorationsForChunk ignore y!=0)
    for (int cz = 0; cz < chunksZ && decoAdded < maxDeco; ++cz)
        for (int cx = 0; cx < chunksX && decoAdded < maxDeco; ++cx)
        {
            SpawnDecorationsForChunk(tp, { cx,0,cz }, deco);

            for (const auto& inst : deco)
            {
                if (decoAdded >= maxDeco) break;

                int shapeIdx = (inst.prefabId == 0) ? SHAPE_TREE : SHAPE_FLOWER;

                // translation du générateur = micro-voxels monde
                glm::vec3 posMicro = glm::vec3(inst.model[3]);
                glm::vec3 posBlocks = posMicro / float(VOXELS_PER_MC_BLOCK);

                // rotation + scale (dimensionless) depuis inst.model
                glm::mat3 RS(inst.model);
                float sx = glm::length(RS[0]);
                float sy = glm::length(RS[1]);
                float sz = glm::length(RS[2]);

                glm::mat3 R(1.0f);
                if (sx > 1e-6f) R[0] = RS[0] / sx;
                if (sy > 1e-6f) R[1] = RS[1] / sy;
                if (sz > 1e-6f) R[2] = RS[2] / sz;
                float sRand = (sx + sy + sz) / 3.0f;

                // baseScale en BLOCS:
                // - tree : mapping "terrain" (64 micro = 4 blocs)
                // - flower : un peu agrandi pour être visible
                float baseScaleBlocks = (shapeIdx == SHAPE_TREE) ? 4.0f : 9.0f;

                glm::mat4 M(1.0f);
                M = glm::translate(M, posBlocks);
                M *= glm::mat4(R);
                M = glm::scale(M, glm::vec3(baseScaleBlocks * sRand));

                PushObject(M, posBlocks, shapeIdx);
                ++decoAdded;
            }

            deco.clear();
        }

    // -------------------------------------------------------------
    // (Optionnel) objets de test (désactivé par défaut)
    // -------------------------------------------------------------
    const int TEST_OBJECTS = 0;
    for (int i = 0; i < TEST_OBJECTS; i++)
    {
        int objId = (int)objects.size();
        if (objId >= MAX_OBJECTS) break;

        int shape = std::rand() % VOXEL_SHAPES;
        objShapeIndices[objId] = (signed char)shape;

        glm::vec3 t = glm::vec3(
            2.f + float(std::rand() % 100) / 100.f * (WORLD_SIZE - 4.f),
            2.f + float(std::rand() % 100) / 100.f * (WORLD_SIZE - 4.f),
            2.f + float(std::rand() % 100) / 100.f * (WORLD_SIZE - 4.f)
        );

        glm::vec3 axis(
            float(std::rand() % 100) / 50.f - 1.f,
            float(std::rand() % 100) / 50.f - 1.f,
            float(std::rand() % 100) / 50.f - 1.f
        );
        if (glm::length(axis) < 0.001f)
            axis = glm::vec3(0, 1, 0);

        axis = glm::normalize(axis);
        float angle = float(std::rand() % 100) / 100.f * 6.2831f;

        glm::mat4 M(1.0f);
        M = glm::translate(M, t);
        M = glm::rotate(M, angle, axis);

        glm::ivec3 cell = glm::ivec3(t);
        objects.emplace_back(M, cell, shape);
    }

    // -------------------------------------------------------------
    // WorldGrid + Matrices
    // -------------------------------------------------------------
        // -------------------------------------------------------------
    std::vector<GLshort> worldGrid(WORLD_SIZE * WORLD_SIZE * WORLD_SIZE * 4, -1);
    RebuildWorldGrid(objects, worldGrid);

    GLuint worldTex;
    glGenTextures(1, &worldTex);
    glBindTexture(GL_TEXTURE_3D, worldTex);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA16I,
        WORLD_SIZE, WORLD_SIZE, WORLD_SIZE,
        0, GL_RGBA_INTEGER, GL_SHORT, worldGrid.data());
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // Matrices texture
    std::vector<glm::vec4> matTexData;
    GLuint objMatrixTex;
    glGenTextures(1, &objMatrixTex);
    RebuildObjectMatricesTexture(objects, matTexData, objMatrixTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // Shape index texture
    GLuint objShapeTex;
    glGenTextures(1, &objShapeTex);
    glBindTexture(GL_TEXTURE_1D, objShapeTex);
    glTexImage1D(GL_TEXTURE_1D, 0, GL_R8I,
        MAX_OBJECTS, 0, GL_RED_INTEGER, GL_BYTE, objShapeIndices.data());
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // -------------------------------------------------------------
    // Picking / Drag states
    // -------------------------------------------------------------
    PickingState pick;
    DragState drag;
    int selectedObject = -1;

    // -------------------------------------------------------------
    // LA BOUCLE DE RENDU
    // -------------------------------------------------------------
    double lastTime = glfwGetTime();
    while (!glfwWindowShouldClose(window))
    {
        double time = glfwGetTime();
        double dt = time - lastTime;
        lastTime = time;

        glfwPollEvents();

        // ---------------------------------------------------------
        // Update boutons souris (état brut)
        // ---------------------------------------------------------
        Input_UpdateMouseButtons(gInput, window);

        // ---------------------------------------------------------
        // Prefab UI : ouvre/ferme les popups (R, P, ESC, Enter...)
        // (on le fait AVANT de décider si on bloque les contrôles)
        // ---------------------------------------------------------
        PrefabUI_Update(
            gPrefabUI,
            window,
            voxelWorld,
            objShapeIndices,
            selectedObject,
            gInput.editMode,
            gInput.menuOpen);

        // Est-ce qu'un popup de prefab est ouvert ?
        bool prefabCapturesKeyboard =
            (gPrefabUI.namePopupOpen || gPrefabUI.browserOpen);

        if (!prefabCapturesKeyboard)
        {
            Input_HandleToggles(gInput, selectedObject);
            Input_ProcessKeyboard(gInput, gCamera, window, dt);

            // --- Touche F : "fit" du volume voxel de la shape de l'objet sélectionné ---
            if (gInput.editMode && !gInput.menuOpen)
            {
                static bool fWasDown = false;
                bool fDown = (glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS);

                if (fDown && !fWasDown)
                {
                    std::cout << "[DEBUG] F pressed (fit request)\n";
                    PrefabUI_OnFitKey(
                        gPrefabUI,
                        voxelWorld,
                        objShapeIndices,
                        objects,          // NEW
                        selectedObject);
                }

                fWasDown = fDown;
            }
        }
        else
        {
            // On neutralise les clics gameplay pendant la saisie / browser
            gInput.leftClicked = false;
            gInput.rightClicked = false;
            gInput.leftDown = false;
            gInput.rightDown = false;
        }

        // ---------------------------------------------------------
        // GUI update (menu)
        // ---------------------------------------------------------
        Gui_Update(gui, gInput.menuOpen,
            float(gInput.mouseX), float(gInput.mouseY),
            gInput.leftClicked,
            winW, winH);

        // ---------------------------------------------------------
        // Picking GPU : on met à jour le "pick" en continu en mode édition
        // -> désactivé si un popup prefab est ouvert
        // ---------------------------------------------------------
        if (!gInput.menuOpen &&
            !prefabCapturesKeyboard &&
            (gInput.leftClicked || gInput.rightClicked || gInput.editMode))
        {
            // 1) Passe picking GPU
            Picking_Execute(
                pick,
                winW, winH,
                rayShader,
                gCamera,
                gui.skyColor,
                gui.smoothShadows,
                selectedObject,
                voxelWorld.texture3D,
                worldTex,
                paletteTex,
                objShapeTex,
                objMatrixTex,
                quadVAO);

            // 2) Lire le pixel au centre de l'écran
            uint32_t enc = 0;
            {
                unsigned char px[4];
                glReadPixels(winW / 2, winH / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
                enc =
                    (uint32_t)px[0] |
                    ((uint32_t)px[1] << 8) |
                    ((uint32_t)px[2] << 16) |
                    ((uint32_t)px[3] << 24);
            }

            // 3) Décodage : met à jour en permanence la face / cellule survolée
            Picking_DecodeHit(pick, enc, objShapeIndices);

            // 4) Drag ou édition UNIQUEMENT quand on clique
            if (gInput.leftClicked || gInput.rightClicked)
            {
                selectedObject = pick.hitObject;

                if (selectedObject >= 0)
                {
                    if (!gInput.editMode && gInput.leftClicked)
                    {
                        Picking_BeginDrag(pick, gCamera, objects);
                        Drag_Begin(drag, pick, gCamera, objects);
                    }

                    if (gInput.editMode)
                    {
                        if (gInput.leftClicked)
                            Picking_ApplyEdit(pick,
                                voxelWorld,
                                objects,
                                objShapeIndices,
                                gInput.currentMaterial,
                                true);

                        if (gInput.rightClicked)
                            Picking_ApplyEdit(pick,
                                voxelWorld,
                                objects,
                                objShapeIndices,
                                gInput.currentMaterial,
                                false);
                    }
                }
            }
        }

        // ---------------------------------------------------------
        // Drag update
        // -> désactivé si un popup prefab est ouvert
        // ---------------------------------------------------------
        if (!prefabCapturesKeyboard &&
            Drag_Update(drag,
                selectedObject,
                pick,
                gCamera,
                objects,
                gInput.menuOpen,
                gInput.editMode,
                gInput.leftDown))
        {
            // Objet déplacé => rebuild world + matrices
            RebuildWorldGrid(objects, worldGrid);
            glBindTexture(GL_TEXTURE_3D, worldTex);
            glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA16I,
                WORLD_SIZE, WORLD_SIZE, WORLD_SIZE,
                0, GL_RGBA_INTEGER, GL_SHORT, worldGrid.data());

            RebuildObjectMatricesTexture(objects, matTexData, objMatrixTex);
        }

        // ---------------------------------------------------------
        // Rendu principal (ray tracing)
        // ---------------------------------------------------------
        RenderParams params;
        params.fovY = 60.f;
        params.showCrosshair = !gInput.menuOpen;

        Render_Main(params,
            gCamera,
            gui,
            rayShader,
            quadVAO,
            winW, winH,
            voxelWorld.texture3D,
            worldTex,
            paletteTex,
            objShapeTex,
            objMatrixTex,
            voxelWorld.shapeInfoTex,
            selectedObject,
            (int)objects.size(),
            gui.smoothShadows);


        // ---------------------------------------------------------
        // Rendu OBB 3D de l'objet sélectionné
        // ---------------------------------------------------------
        Render_OBB(objects,
            selectedObject,
            obbShader,
            obbVAO,
            winW, winH,
            gCamera,
            params.fovY);

        if (gInput.editMode && pick.hitObject >= 0 && pick.hitFaceDir != glm::ivec3(0))
        {
            Render_FaceOutline(objects,
                pick,
                obbShader,
                winW, winH,
                gCamera,
                params.fovY);
        }

        // ---------------------------------------------------------
        // Overlays 2D : SSBB + face active + GUI + barre de matériaux + Prefab UI
        // ---------------------------------------------------------
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        // IMPORTANT : VAO valide pour tous les quads GUI (gl_VertexID only)
        glBindVertexArray(quadVAO);

        if (selectedObject >= 0)
        {
            // Cadre jaune autour de la boîte
            Render_SelectionBox(objects,
                selectedObject,
                guiShader,
                winW, winH,
                gCamera,
                params.fovY);

            // Carré rouge sur la face active en mode construction
            if (gInput.editMode &&
                pick.hitObject >= 0 &&
                pick.hitFaceDir != glm::ivec3(0))
            {
                Render_ActiveFaceMarker(objects,
                    pick,
                    guiShader,
                    winW, winH,
                    gCamera,
                    params.fovY);
            }
        }

        Gui_Draw(gui, guiShader, winW, winH);

        Gui_DrawMaterialBar(gui, guiShader,
            winW, winH,
            materialColors, 256,
            gInput.currentMaterial,
            gInput.editMode);

        // Prefab UI (par-dessus le reste, même style Sanctuary)
        PrefabUI_Draw(gPrefabUI, gui, guiShader, winW, winH);

        glDisable(GL_BLEND);

        glfwSwapBuffers(window);

        // Resize window ?
        int newW, newH;
        glfwGetFramebufferSize(window, &newW, &newH);
        if (newW != winW || newH != winH)
        {
            winW = newW; winH = newH;
            glViewport(0, 0, winW, winH);
        }
    }

    glfwTerminate();
    return 0;
}
