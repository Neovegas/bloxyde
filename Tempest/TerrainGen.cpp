#include "TerrainGen.h"
#include <cmath>
#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>

// ------------------------------------------------------------
// Hash / RNG déterministe
// ------------------------------------------------------------
static inline uint32_t hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static inline uint32_t hash2(uint32_t x, uint32_t y, uint32_t seed)
{
    return hash32(hash32(x) ^ hash32(y) ^ seed);
}

static inline uint32_t hash3(int x, int y, int z, uint32_t seed)
{
    return hash32(uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u ^ uint32_t(z) * 83492791u ^ seed);
}

static inline float rand01(uint32_t& state)
{
    state = hash32(state);
    // 24 bits mantisse-ish
    return (state & 0x00FFFFFFu) / float(0x01000000u);
}

static inline float smoothstep01(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

// ------------------------------------------------------------
// Value noise 2D continu (0..1), + fBm (-1..1 environ)
// ------------------------------------------------------------
static float valueNoise2D(float x, float y, uint32_t seed)
{
    int xi = (int)std::floor(x);
    int yi = (int)std::floor(y);

    float xf = x - xi;
    float yf = y - yi;

    float u = smoothstep01(xf);
    float v = smoothstep01(yf);

    auto h = [&](int ix, int iy) -> float
        {
            uint32_t r = hash2((uint32_t)ix, (uint32_t)iy, seed);
            return (r & 0x00FFFFFFu) / float(0x01000000u); // 0..1
        };

    float a = h(xi, yi);
    float b = h(xi + 1, yi);
    float c = h(xi, yi + 1);
    float d = h(xi + 1, yi + 1);

    float ab = lerp(a, b, u);
    float cd = lerp(c, d, u);
    return lerp(ab, cd, v);
}

static float fbm2D(float x, float y, uint32_t seed, int octaves)
{
    float sum = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    float norm = 0.0f;

    for (int i = 0; i < octaves; ++i)
    {
        float n = valueNoise2D(x * freq, y * freq, seed + 1013u * i);
        n = n * 2.0f - 1.0f; // -> [-1,1]
        sum += n * amp;
        norm += amp;

        amp *= 0.5f;
        freq *= 2.0f;
    }
    return (norm > 0.0f) ? (sum / norm) : 0.0f; // ~[-1,1]
}

// ------------------------------------------------------------
// API
// ------------------------------------------------------------
VoxelChunk::VoxelChunk(glm::ivec3 c) : coord(c)
{
    vox.resize(CHUNK_SIZE * CHUNK_SIZE * CHUNK_SIZE, MAT_AIR);
}

int SurfaceHeightVox(int worldVoxX, int worldVoxZ, const TerrainParams& p)
{
    // coords monde en "blocs MC" (float continu)
    float xBlocks = worldVoxX / float(VOXELS_PER_MC_BLOCK);
    float zBlocks = worldVoxZ / float(VOXELS_PER_MC_BLOCK);

    float n = fbm2D(xBlocks * p.frequency, zBlocks * p.frequency, p.seed, p.octaves); // [-1,1]
    float hBlocks = p.baseHeightBlocks + p.amplitudeBlocks * n;

    int hVox = (int)std::floor(hBlocks * float(VOXELS_PER_MC_BLOCK));
    return hVox;
}

void GenerateTerrainChunk(VoxelChunk& out, const TerrainParams& p)
{
    const int baseX = out.coord.x * CHUNK_SIZE;
    const int baseY = out.coord.y * CHUNK_SIZE;
    const int baseZ = out.coord.z * CHUNK_SIZE;

    const int seaVox = (int)std::floor(p.seaLevelBlocks * float(VOXELS_PER_MC_BLOCK));

    for (int z = 0; z < CHUNK_SIZE; ++z)
        for (int x = 0; x < CHUNK_SIZE; ++x)
        {
            int wx = baseX + x;
            int wz = baseZ + z;

            int surfaceY = SurfaceHeightVox(wx, wz, p);

            for (int y = 0; y < CHUNK_SIZE; ++y)
            {
                int wy = baseY + y;

                uint8_t mat = MAT_AIR;

                if (wy <= surfaceY)
                {
                    int depth = surfaceY - wy;

                    // top layer
                    if (wy == surfaceY && surfaceY >= seaVox)
                        mat = MAT_GRASS;
                    else if (depth <= p.dirtDepthVox)
                        mat = MAT_DIRT;
                    else
                        mat = MAT_STONE;
                }
                else
                {
                    // eau entre surface+1 et sea level
                    if (wy <= seaVox && wy > surfaceY)
                        mat = MAT_WATER;
                }

                out.at(x, y, z) = mat;
            }
        }
}

void SpawnDecorationsForChunk(const TerrainParams& p, const glm::ivec3& chunkCoord, std::vector<DecoInstance>& out)
{
    // Simple : on ne spawn que sur les chunks de surface (typiquement cy=0 au début)
    // (si tu empiles des chunks en Y, on peut aussi faire "si chunk contient la surface")
    if (chunkCoord.y != 0) return;

    const int baseX = chunkCoord.x * CHUNK_SIZE;
    const int baseY = chunkCoord.y * CHUNK_SIZE;
    const int baseZ = chunkCoord.z * CHUNK_SIZE;

    const int seaVox = (int)std::floor(p.seaLevelBlocks * float(VOXELS_PER_MC_BLOCK));

    uint32_t rng = hash3(chunkCoord.x, chunkCoord.y, chunkCoord.z, p.seed);

    const int attempts = 10; // densité globale (à ajuster)
    for (int i = 0; i < attempts; ++i)
    {
        // position sub-voxel (non alignée)
        float lx = rand01(rng) * (CHUNK_SIZE - 1);
        float lz = rand01(rng) * (CHUNK_SIZE - 1);

        int wx = baseX + (int)std::floor(lx);
        int wz = baseZ + (int)std::floor(lz);

        int surfaceY = SurfaceHeightVox(wx, wz, p);

        // surface doit tomber dans ce chunk Y
        if (surfaceY < baseY || surfaceY >= baseY + CHUNK_SIZE - 2)
            continue;

        // pas d’arbres sous l’eau
        if (surfaceY < seaVox) continue;

        // petit test de pente (évite les pentes trop raides)
        int hX = SurfaceHeightVox(wx + 1, wz, p);
        int hZ = SurfaceHeightVox(wx, wz + 1, p);
        int slope = std::abs(hX - surfaceY) + std::abs(hZ - surfaceY);
        if (slope > 5) continue;

        float r = rand01(rng);

        int prefab = -1;
        // Probabilités (à ajuster)
        if (r < 0.08f) prefab = 0;         // arbre (prefabId 0)
        else if (r < 0.22f) prefab = 1;    // fleur (prefabId 1)
        else continue;

        // Transform non aligné : position float + rotation libre
        float fx = (baseX + lx) + (rand01(rng) - 0.5f) * 0.6f;
        float fz = (baseZ + lz) + (rand01(rng) - 0.5f) * 0.6f;
        float fy = float(surfaceY + 1); // posé sur la surface

        float yaw = rand01(rng) * 6.2831853f;
        float tiltX = (rand01(rng) - 0.5f) * 0.25f;
        float tiltZ = (rand01(rng) - 0.5f) * 0.25f;

        glm::mat4 M(1.0f);
        M = glm::translate(M, glm::vec3(fx, fy, fz));
        M = glm::rotate(M, yaw, glm::vec3(0, 1, 0));
        M = glm::rotate(M, tiltX, glm::vec3(1, 0, 0));
        M = glm::rotate(M, tiltZ, glm::vec3(0, 0, 1));

        // petite variation d’échelle (optionnel)
        float s = 0.9f + rand01(rng) * 0.3f;
        M = glm::scale(M, glm::vec3(s));

        DecoInstance inst;
        inst.prefabId = prefab;
        inst.model = M;
        out.push_back(inst);
    }
}

// ------------------------------------------------------------
// Prefabs voxelisés ultra simples (64^3)
// ------------------------------------------------------------
static inline int vidx(int x, int y, int z)
{
    return x + CHUNK_SIZE * (y + CHUNK_SIZE * z);
}

std::vector<uint8_t> MakeTreePrefab()
{
    std::vector<uint8_t> v(CHUNK_SIZE * CHUNK_SIZE * CHUNK_SIZE, MAT_AIR);

    const int cx = CHUNK_SIZE / 2;
    const int cz = CHUNK_SIZE / 2;

    // tronc
    int trunkH = 28;
    int r = 2;
    for (int y = 0; y < trunkH; ++y)
        for (int z = -r; z <= r; ++z)
            for (int x = -r; x <= r; ++x)
            {
                if (x * x + z * z <= r * r)
                {
                    int X = cx + x;
                    int Z = cz + z;
                    if (X >= 0 && X < CHUNK_SIZE && Z >= 0 && Z < CHUNK_SIZE)
                        v[vidx(X, y, Z)] = MAT_WOOD;
                }
            }

    // feuilles (sphère)
    glm::vec3 c{ static_cast<float>(cx), static_cast<float>(trunkH), static_cast<float>(cz) };
    float leafR = 10.5f;
    float leafR2 = leafR * leafR;

    for (int y = trunkH - 6; y < trunkH + 10; ++y)
        for (int z = 0; z < CHUNK_SIZE; ++z)
            for (int x = 0; x < CHUNK_SIZE; ++x)
            {
                glm::vec3 p{ static_cast<float>(x), static_cast<float>(y), static_cast<float>(z) };
                glm::vec3 d = p - c;
                if (glm::dot(d, d) <= leafR2)
                {
                    int id = vidx(x, y, z);
                    if (v[id] == MAT_AIR) v[id] = MAT_LEAF;
                }
            }

    return v;
}

std::vector<uint8_t> MakeFlowerPrefab()
{
    std::vector<uint8_t> v(CHUNK_SIZE * CHUNK_SIZE * CHUNK_SIZE, MAT_AIR);

    int cx = CHUNK_SIZE / 2;
    int cz = CHUNK_SIZE / 2;

    // petite tige + "corolle" cross
    for (int y = 0; y < 6; ++y)
        v[vidx(cx, y, cz)] = MAT_FLOWER;

    int y = 6;
    v[vidx(cx, y, cz)] = MAT_FLOWER;
    v[vidx(cx + 1, y, cz)] = MAT_FLOWER;
    v[vidx(cx - 1, y, cz)] = MAT_FLOWER;
    v[vidx(cx, y, cz + 1)] = MAT_FLOWER;
    v[vidx(cx, y, cz - 1)] = MAT_FLOWER;

    return v;
}
