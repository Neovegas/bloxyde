#pragma once
#include <cstdint>
#include <vector>
#include <glm/glm.hpp>

constexpr int CHUNK_SIZE = 64;
constexpr int VOXELS_PER_MC_BLOCK = 16; // 64 vox = 4 blocks MC

// Dans ton projet actuel, le material 0 est déjà "air" (palette[0] = alpha 0).
// Donc je décale : 1.. = matériaux terrain.
enum Material : uint8_t
{
    MAT_AIR = 0,
    MAT_GRASS = 1,
    MAT_DIRT = 2,
    MAT_STONE = 3,
    MAT_WATER = 4,

    // optionnel déco
    MAT_WOOD = 5,
    MAT_LEAF = 6,
    MAT_FLOWER = 7,
};

struct TerrainParams
{
    uint32_t seed = 1337;

    // Tout est exprimé en "blocs MC" pour être intuitif
    float baseHeightBlocks = 2.0f;   // hauteur moyenne (en blocs MC)
    float amplitudeBlocks = 1.2f;   // amplitude des vagues (en blocs MC)
    float frequency = 0.18f;  // fréquence du bruit (en "1/bloc")
    int   octaves = 5;

    float seaLevelBlocks = 1.6f;   // niveau eau (en blocs MC)
    int   dirtDepthVox = 6;      // épaisseur de dirt sous l’herbe (en voxels)
};

struct VoxelChunk
{
    glm::ivec3 coord;              // coord chunk (cx, cy, cz)
    std::vector<uint8_t> vox;      // CHUNK_SIZE^3

    VoxelChunk(glm::ivec3 c = { 0,0,0 });

    inline uint8_t& at(int x, int y, int z)
    {
        return vox[x + CHUNK_SIZE * (y + CHUNK_SIZE * z)];
    }
    inline const uint8_t& at(int x, int y, int z) const
    {
        return vox[x + CHUNK_SIZE * (y + CHUNK_SIZE * z)];
    }
};

struct DecoInstance
{
    int prefabId = 0;     // ton "shapeIndex" (ou un id de prefab)
    glm::mat4 model{ 1.0f };
};

// Hauteur surface en voxels monde (Y en micro-voxels)
int  SurfaceHeightVox(int worldVoxX, int worldVoxZ, const TerrainParams& p);

// Remplit un chunk 64^3 avec matériaux + eau
void GenerateTerrainChunk(VoxelChunk& out, const TerrainParams& p);

// Spawn arbres/fleurs (instances non alignées) pour un chunk donné
void SpawnDecorationsForChunk(const TerrainParams& p, const glm::ivec3& chunkCoord, std::vector<DecoInstance>& out);

// Optionnel : fabriquer 2 prefabs voxelisés (64^3) très simples
std::vector<uint8_t> MakeTreePrefab();    // bois + feuilles
std::vector<uint8_t> MakeFlowerPrefab();  // fleur
