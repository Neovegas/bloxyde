#type vertex
#version 330 core

const vec2 verts[6] = vec2[](
    vec2(-1.0, -1.0),
    vec2( 1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0,  1.0)
);

out vec2 vUV;

void main()
{
    vec2 pos = verts[gl_VertexID];
    vUV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}

#type fragment
#version 330 core

out vec4 FragColor;
in vec2 vUV;

// Camera
uniform vec2  uResolution;
uniform vec3  uCameraPos;
uniform vec3  uCameraForward;
uniform vec3  uCameraRight;
uniform vec3  uCameraUp;
uniform float uFovY;
uniform float uAspect;

// World / voxel
uniform int   uVoxelRes;    // 64
uniform ivec3 uWorldSize;   // 32³
uniform vec3  uWorldMin;
uniform vec3  uWorldMax;
uniform int   uObjectCount; // 1024

// Ciel + viseur
uniform vec3 uSkyColor;
uniform int  uShowCrosshair;   // 0 = off, 1 = on

// Picking / sélection
uniform int  uPicking;         // 0 = rendu normal, 1 = encode ID + depth
uniform int  uSelectedObject;  // ID objet sélectionné, -1 sinon

// Smooth normals toggle (smooth shadow)
uniform int  uSmoothNormals;   // 0 = normales facette, 1 = normales lissées


// Matrices pour calculer gl_FragDepth
uniform mat4 uView;
uniform mat4 uProj;

// Constantes internes
const int   MAX_OBJECTS         = 1024;
const float EPS_RAY             = 1e-4;
const int   MAT_ROWS_PER_OBJECT = 8; // 4 colonnes modèle + 4 inverse
const int   VOXEL_SHAPES        = 32;

// Textures
uniform isampler3D uWorldGrid;      // ivec4 d'indices d'objets (ou -1)
uniform usampler3D uVoxelTex;       // voxels packés sur Z : profondeur = uVoxelRes * VOXEL_SHAPES
uniform sampler1D  uPalette;        // palette 256 couleurs
uniform isampler1D uObjShapeIndex;  // objet -> shapeIndex
uniform sampler2D  uObjMatrices;    // colonnes de matrices (1 x (MAX_OBJECTS*8))
uniform sampler1D  uShapeInfoTex;   // 2 texels par shape : dim, offset

// ---------------------------------------------------------
// Utilitaires ray / AABB
// ---------------------------------------------------------
bool intersectAABB(vec3 ro, vec3 rd, vec3 bmin, vec3 bmax, out float tNear, out float tFar)
{
    vec3 invDir = 1.0 / rd;

    vec3 t0s = (bmin - ro) * invDir;
    vec3 t1s = (bmax - ro) * invDir;

    vec3 tsmaller = min(t0s, t1s);
    vec3 tbigger  = max(t0s, t1s);

    tNear = max(max(tsmaller.x, tsmaller.y), max(tsmaller.z, 0.0));
    tFar  = min(min(tbigger.x, tbigger.y), tbigger.z);

    return tFar >= tNear;
}

// ---------------------------------------------------------
// DDA générique 3D
// ---------------------------------------------------------
void initDDA(vec3 pos, vec3 dir,
             out ivec3 cell, out ivec3 step,
             out vec3 tMax, out vec3 tDelta)
{
    cell = ivec3(floor(pos));

    for (int i = 0; i < 3; ++i)
    {
        float d = dir[i];
        if (d > 0.0)
        {
            step[i] = 1;
            float nextBoundary = float(cell[i]) + 1.0;
            tMax[i]   = (nextBoundary - pos[i]) / d;
            tDelta[i] = 1.0 / d;
        }
        else if (d < 0.0)
        {
            step[i] = -1;
            float nextBoundary = float(cell[i]);
            tMax[i]   = (nextBoundary - pos[i]) / d;
            tDelta[i] = -1.0 / d;
        }
        else
        {
            step[i]  = 0;
            tMax[i]  = 1e30;
            tDelta[i]= 1e30;
        }
    }
}

// ---------------------------------------------------------
// Accès aux matrices dans la texture 2D
// ---------------------------------------------------------
void getObjectMatrices(int objIndex, out mat4 model, out mat4 invModel)
{
    int base = objIndex * MAT_ROWS_PER_OBJECT;

    for (int c = 0; c < 4; ++c)
    {
        vec4 colM = texelFetch(uObjMatrices, ivec2(0, base + c), 0);
        model[c] = colM;
    }
    for (int c = 0; c < 4; ++c)
    {
        vec4 colI = texelFetch(uObjMatrices, ivec2(0, base + 4 + c), 0);
        invModel[c] = colI;
    }
}
// ---------------------------------------------------------
// Infos de shape : dim (taille active) + offset (dans la grille 64³)
// stockées dans uShapeInfoTex : 2 texels par shape
//  - texel 2*s + 0 : (dim.x, dim.y, dim.z, _)
//  - texel 2*s + 1 : (off.x, off.y, off.z, _)
// ---------------------------------------------------------
void GetShapeInfo(int shapeIndex, out ivec3 dim, out ivec3 offset)
{
    shapeIndex = clamp(shapeIndex, 0, VOXEL_SHAPES - 1);

    vec4 d = texelFetch(uShapeInfoTex, shapeIndex * 2 + 0, 0);
    vec4 o = texelFetch(uShapeInfoTex, shapeIndex * 2 + 1, 0);

    dim    = ivec3(d.xyz + 0.5);
    offset = ivec3(o.xyz + 0.5);

    // Fallback : si la texture n'a pas été initialisée,
    // on revient à la grille complète 64³.
    if (dim.x <= 0 || dim.y <= 0 || dim.z <= 0)
    {
        dim    = ivec3(uVoxelRes);
        offset = ivec3(0);
    }
}

// ---------------------------------------------------------
// Helpers pour normales lissées dans le voxel grid
// ---------------------------------------------------------
bool voxelSolid(ivec3 cell, int shapeIndex)
{
    if (cell.x < 0 || cell.y < 0 || cell.z < 0 ||
        cell.x >= uVoxelRes || cell.y >= uVoxelRes || cell.z >= uVoxelRes)
        return false;

    int zOffset = shapeIndex * uVoxelRes;
    ivec3 tc = ivec3(cell.x, cell.y, cell.z + zOffset);
    uint m = texelFetch(uVoxelTex, tc, 0).r;
    return (m != 0u);
}

vec3 computeSmoothNormal(ivec3 cell, int shapeIndex)
{
    // Normale basée sur l'environnement 3x3x3 autour du voxel
    // On considère chaque voxel voisin comme un "point".
    // - si le voisin est vide => il "tire" la normale dans sa direction
    // - si le voisin est plein => il "pousse" dans la direction opposée
    //
    // Résultat : la normale pointe naturellement vers le côté le plus vide.

    vec3 acc = vec3(0.0);

    for (int dz = -1; dz <= 1; ++dz)
    for (int dy = -1; dy <= 1; ++dy)
    for (int dx = -1; dx <= 1; ++dx)
    {
        // on ignore le voxel central (forcément plein)
        if (dx == 0 && dy == 0 && dz == 0)
            continue;

        ivec3 ncell = cell + ivec3(dx, dy, dz);
        bool solid = voxelSolid(ncell, shapeIndex);

        // vide => +1, plein => -1
        float w = solid ? -1.0 : 1.0;

        vec3 dir = vec3(dx, dy, dz);

        // Si tu veux, tu peux pondérer par 1/length(dir) pour
        // atténuer les diagonales, mais pour l'instant on garde simple :
        acc += dir * w;
    }

    if (dot(acc, acc) < 1e-6)
        return vec3(0.0);

    return normalize(acc);
}

// ---------------------------------------------------------
// Voxel DDA
// ---------------------------------------------------------
// ---------------------------------------------------------
// Marche dans le volume voxel (DDA dans la grille 64³ locale)
// -> renvoie tHit, materialId, normale locale pour le shading
//    + la cellule voxel frappée et la normale de face "discrète"
// ---------------------------------------------------------
bool traceVoxels(vec3 roLocal, vec3 rdLocal,
                 float tEnter, float tExit,
                 int shapeIndex,
                 out float tHit,
                 out uint  materialId,
                 out vec3  normalLocal,
                 out ivec3 hitCell,
                 out vec3  faceNormalLocal)
{
    float t0 = max(tEnter, 0.0);
    t0 += EPS_RAY;

    float maxTravel = tExit - t0;
    if (maxTravel <= 0.0)
        return false;

    float vRes = float(uVoxelRes);

    // Point d'entrée dans l'OBB local
    vec3 posLocalEntry = roLocal + rdLocal * t0;
    posLocalEntry += rdLocal * EPS_RAY;

    // Coordonnées voxel (un voxel = 1 unité)
    vec3 pos = posLocalEntry * vRes;
    vec3 dir = rdLocal * vRes;

    ivec3 cell;
    ivec3 step;
    vec3  tMax, tDelta;
    initDDA(pos, dir, cell, step, tMax, tDelta);

    float t = 0.0;
    vec3  currNormal = vec3(0.0);

    const int MAX_VOXEL_STEPS = 512;

    for (int iter = 0; iter < MAX_VOXEL_STEPS && t <= maxTravel + EPS_RAY; ++iter)
    {
        // Sorti du volume 64³ ?
        if (cell.x < 0 || cell.y < 0 || cell.z < 0 ||
            cell.x >= uVoxelRes || cell.y >= uVoxelRes || cell.z >= uVoxelRes)
            break;

        // Accès à la forme (shapeIndex empilé sur Z)
        int zOffset = shapeIndex * uVoxelRes;
        ivec3 texCoord = ivec3(cell.x, cell.y, cell.z + zOffset);

        uint m = texelFetch(uVoxelTex, texCoord, 0).r;
        if (m != 0u)
        {
            materialId = m;
            tHit       = t0 + t;
            hitCell    = cell;

            // -------------------------------------------------
            // Normale de face "discrète" (pour édition / shading flat)
            // -------------------------------------------------
            vec3 faceN = currNormal;

            if (length(faceN) < 0.5)
            {
                // Cas typique : on frappe un voxel plein dès l'entrée de l'OBB,
                // avant tout step DDA -> currNormal == 0.
                //
                // Au lieu de deviner la normale à partir du rayon,
                // on inspecte le voisinage voxel (computeSmoothNormal)
                // puis on quantifie sur les axes X/Y/Z.

                vec3 smoothN = computeSmoothNormal(cell, shapeIndex);

                if (dot(smoothN, smoothN) > 1e-6)
                {
                    vec3 a = abs(smoothN);
                    if (a.x > a.y && a.x > a.z)
                        faceN = vec3(sign(smoothN.x), 0.0, 0.0);
                    else if (a.y > a.x && a.y > a.z)
                        faceN = vec3(0.0, sign(smoothN.y), 0.0);
                    else
                        faceN = vec3(0.0, 0.0, sign(smoothN.z));
                }
                else
                {
                    // Fallback ultime : cas vraiment dégénéré
                    vec3 a = abs(rdLocal);
                    if (a.x > a.y && a.x > a.z)
                        faceN = vec3(-sign(rdLocal.x), 0.0, 0.0);
                    else if (a.y > a.x && a.y > a.z)
                        faceN = vec3(0.0, -sign(rdLocal.y), 0.0);
                    else
                        faceN = vec3(0.0, 0.0, -sign(rdLocal.z));
                }
            }

            faceNormalLocal = faceN;

            // -------------------------------------------------
            // Normale pour le shading (lissée ou non)
            // -------------------------------------------------
            if (uSmoothNormals == 1)
            {
                vec3 smoothN = computeSmoothNormal(cell, shapeIndex);
                if (dot(smoothN, smoothN) > 1e-6)
                    normalLocal = smoothN;
                else
                    normalLocal = faceN;
            }
            else
            {
                normalLocal = faceN;
            }

            // Fallback si jamais ça reste nul (sécurité)
            if (length(normalLocal) < 0.5)
            {
                vec3 smoothN = computeSmoothNormal(cell, shapeIndex);
                if (dot(smoothN, smoothN) > 1e-6)
                {
                    normalLocal = normalize(smoothN);
                }
                else
                {
                    vec3 a = abs(rdLocal);
                    if (a.x > a.y && a.x > a.z)
                        normalLocal = vec3(-sign(rdLocal.x), 0.0, 0.0);
                    else if (a.y > a.x && a.y > a.z)
                        normalLocal = vec3(0.0, -sign(rdLocal.y), 0.0);
                    else
                        normalLocal = vec3(0.0, 0.0, -sign(rdLocal.z));
                }
            }

            return true;
        }

        // Step DDA + normale facette pour la prochaine cellule
        if (tMax.x < tMax.y)
        {
            if (tMax.x < tMax.z)
            {
                t = tMax.x;
                tMax.x += tDelta.x;
                cell.x += step.x;
                currNormal = vec3(-float(step.x), 0.0, 0.0);
            }
            else
            {
                t = tMax.z;
                tMax.z += tDelta.z;
                cell.z += step.z;
                currNormal = vec3(0.0, 0.0, -float(step.z));
            }
        }
        else
        {
            if (tMax.y < tMax.z)
            {
                t = tMax.y;
                tMax.y += tDelta.y;
                cell.y += step.y;
                currNormal = vec3(0.0, -float(step.y), 0.0);
            }
            else
            {
                t = tMax.z;
                tMax.z += tDelta.z;
                cell.z += step.z;
                currNormal = vec3(0.0, 0.0, -float(step.z));
            }
        }
    }

    return false;
}

// ---------------------------------------------------------
// Raytrace d'un objet
// ---------------------------------------------------------
// ---------------------------------------------------------
// Raytrace d'un objet voxelisé
// ---------------------------------------------------------
bool traceObject(vec3 roWorld, vec3 rdWorld, int objIndex,
                 out float tHit,
                 out uint  materialId,
                 out vec3  normalWorld,
                 out ivec3 hitCellLocal,
                 out vec3  faceNormalLocal)
{
    if (objIndex < 0 || objIndex >= uObjectCount)
        return false;

    mat4 model, invModel;
    getObjectMatrices(objIndex, model, invModel);

    // Ray in local space
    vec3 roLocal = (invModel * vec4(roWorld, 1.0)).xyz;
    vec3 rdLocal = (invModel * vec4(rdWorld, 0.0)).xyz;

    // Shape index for this object
    int shapeIndex = texelFetch(uObjShapeIndex, objIndex, 0).r;

    // Per-shape active region inside the 64³ block
    ivec3 shapeDim, shapeOffset;
    GetShapeInfo(shapeIndex, shapeDim, shapeOffset);

    // Tighter local AABB in [0..1]³ that encloses only the active voxels
    vec3 bmin = vec3(shapeOffset) / float(uVoxelRes);
    vec3 bmax = vec3(shapeOffset + shapeDim) / float(uVoxelRes);

    float tEnter, tExit;
    if (!intersectAABB(roLocal, rdLocal, bmin, bmax, tEnter, tExit))
        return false;

    if (tExit < 0.0)
        return false;

    vec3 normalLocal;
    if (!traceVoxels(roLocal, rdLocal, tEnter, tExit,
                     shapeIndex,
                     tHit, materialId,
                     normalLocal,
                     hitCellLocal,
                     faceNormalLocal))
        return false;

    // Ici on NE touche plus à normalLocal :
    // traceVoxels a déjà appliqué uSmoothNormals (flat ou smooth).

    vec3 nWorld = (model * vec4(normalLocal, 0.0)).xyz;
    normalWorld = normalize(nWorld);

    return true;
}
// ---------------------------------------------------------
// Marche Amanatides & Woo dans la grille monde
// -> renvoie aussi l'ID de l'objet + cellule voxel locale + face
// ---------------------------------------------------------
bool traceWorld(vec3 ro, vec3 rd,
                out float tHit,
                out uint  matHit,
                out vec3  hitNormal,
                out int   hitObjectId,
                out ivec3 hitCellLocal,
                out vec3  hitFaceLocal)
{
    float tEnter, tExit;
    if (!intersectAABB(ro, rd, uWorldMin, uWorldMax, tEnter, tExit))
        return false;

    float t0 = max(tEnter, 0.0) + EPS_RAY;
    float maxTravel = tExit - t0;
    if (maxTravel <= 0.0)
        return false;

    vec3 posEntry = ro + rd * t0;
    vec3 pos      = posEntry - uWorldMin;

    ivec3 cell;
    ivec3 step;
    vec3  tMax, tDelta;
    initDDA(pos, rd, cell, step, tMax, tDelta);

    float t        = 0.0;
    bool  hit      = false;
    float bestT    = 1e30;
    uint  bestMat  = 0u;
    vec3  bestNorm = vec3(0.0);
    int   bestObj  = -1;
    ivec3 bestCell = ivec3(0);
    vec3  bestFace = vec3(0.0);

    const int MAX_WORLD_STEPS = 1024;

    for (int iter = 0; iter < MAX_WORLD_STEPS && t <= maxTravel + EPS_RAY; ++iter)
    {
        if (cell.x < 0 || cell.y < 0 || cell.z < 0 ||
            cell.x >= uWorldSize.x || cell.y >= uWorldSize.y || cell.z >= uWorldSize.z)
            break;

        ivec4 objIndices = texelFetch(uWorldGrid, cell, 0);

        for (int k = 0; k < 4; ++k)
        {
            int idx = objIndices[k];
            if (idx < 0 || idx >= uObjectCount)
                continue;

            float oT;
            uint  oMat;
            vec3  oNorm;
            ivec3 oCell;
            vec3  oFace;
            if (traceObject(ro, rd, idx,
                            oT, oMat, oNorm,
                            oCell, oFace))
            {
                if (oT >= 0.0 && oT < bestT)
                {
                    bestT    = oT;
                    bestMat  = oMat;
                    bestNorm = oNorm;
                    bestObj  = idx;
                    bestCell = oCell;
                    bestFace = oFace;
                    hit      = true;
                }
            }
        }

        if (hit && bestT <= t0 + t)
            break;

        // world DDA
        if (tMax.x < tMax.y)
        {
            if (tMax.x < tMax.z)
            {
                t = tMax.x;
                tMax.x += tDelta.x;
                cell.x += step.x;
            }
            else
            {
                t = tMax.z;
                tMax.z += tDelta.z;
                cell.z += step.z;
            }
        }
        else
        {
            if (tMax.y < tMax.z)
            {
                t = tMax.y;
                tMax.y += tDelta.y;
                cell.y += step.y;
            }
            else
            {
                t = tMax.z;
                tMax.z += tDelta.z;
                cell.z += step.z;
            }
        }
    }

    if (hit)
    {
        tHit        = bestT;
        matHit      = bestMat;
        hitNormal   = bestNorm;
        hitObjectId = bestObj;
        hitCellLocal = bestCell;
        hitFaceLocal = bestFace;
        return true;
    }
    return false;
}

// ---------------------------------------------------------
// Viseur
// ---------------------------------------------------------
void applyCrosshair(inout vec3 color)
{
    if (uShowCrosshair == 0)
        return;

    vec2 center = uResolution * 0.5;
    vec2 p = gl_FragCoord.xy;

    float halfLen   = 10.0;
    float thickness = 1.0;

    bool onVertical   = abs(p.x - center.x) <= thickness && abs(p.y - center.y) <= halfLen;
    bool onHorizontal = abs(p.y - center.y) <= thickness && abs(p.x - center.x) <= halfLen;

    if (onVertical || onHorizontal)
    {
        color = vec3(1.0) - color;
    }
}

// ---------------------------------------------------------
// Encodage ID + distance (t) pour le picking
// ---------------------------------------------------------
const float MAX_PICK_DIST = 100.0; // même valeur en C++
// ---------------------------------------------------------
// Encodage pour le picking :
//  - 10 bits : objId+1   (0..1023, 0 = aucun)
//  -  6 bits : voxel x   (0..63)
//  -  6 bits : voxel y   (0..63)
//  -  6 bits : voxel z   (0..63)
//  -  3 bits : faceId    (0..5 → ±X,±Y,±Z)
//  -  1 bit  : inutilisé
// ---------------------------------------------------------
uint packPickingData(int objId, ivec3 cell, vec3 faceN)
{
    // objId : -1 = rien → 0
    int encObj = objId + 1;
    if (encObj < 0) encObj = 0;
    encObj = clamp(encObj, 0, 1023); // 10 bits

    ivec3 c = clamp(cell, ivec3(0), ivec3(uVoxelRes - 1));

    // Face ID
    int faceId = 0;
    vec3 a = abs(faceN);
    if (a.x > a.y && a.x > a.z)
        faceId = (faceN.x > 0.0) ? 0 : 1; // +X / -X
    else if (a.y > a.x && a.y > a.z)
        faceId = (faceN.y > 0.0) ? 2 : 3; // +Y / -Y
    else
        faceId = (faceN.z > 0.0) ? 4 : 5; // +Z / -Z

    uint enc = 0u;
    enc |= (uint(encObj) & 1023u);              // bits 0..9
    enc |= (uint(c.x)   & 63u)   << 10;         // bits 10..15
    enc |= (uint(c.y)   & 63u)   << 16;         // bits 16..21
    enc |= (uint(c.z)   & 63u)   << 22;         // bits 22..27
    enc |= (uint(faceId) & 7u)   << 28;         // bits 28..30

    return enc;
}

vec4 encodePicking(int objId, ivec3 cell, vec3 faceN)
{
    uint enc = packPickingData(objId, cell, faceN);
    float r = float( enc        & 255u) / 255.0;
    float g = float((enc >> 8)  & 255u) / 255.0;
    float b = float((enc >> 16) & 255u) / 255.0;
    float a = float((enc >> 24) & 255u) / 255.0;
    return vec4(r, g, b, a);
}
void main()
{
    vec2 pixel = gl_FragCoord.xy;
    vec2 uv = (pixel / uResolution) * 2.0 - 1.0;

    float tanHalf = tan(radians(uFovY) * 0.5);
    vec3 rd = normalize(
        uCameraForward +
        uv.x * uCameraRight * tanHalf * uAspect +
        uv.y * uCameraUp    * tanHalf
    );
    vec3 ro = uCameraPos;

    float t;
    uint  material;
    vec3  hitNormal;
    int   hitObjectId;
    ivec3 hitCellLocal;
    vec3  hitFaceLocal;

    if (traceWorld(ro, rd, t, material,
                   hitNormal, hitObjectId,
                   hitCellLocal, hitFaceLocal))
    {
        // Profondeur : proj(view(p))
        vec3 worldPos = ro + rd * t;
        vec4 clipPos  = uProj * uView * vec4(worldPos, 1.0);
        float w = clipPos.w;
        if (w != 0.0)
        {
            float ndcDepth = clipPos.z / w;          // -1..1
            float depth    = ndcDepth * 0.5 + 0.5;   // 0..1
            gl_FragDepth   = clamp(depth, 0.0, 1.0);
        }
        else
        {
            gl_FragDepth = 1.0;
        }

        // Mode picking → on encode tout dans RGBA
        if (uPicking == 1)
        {
            FragColor = encodePicking(hitObjectId, hitCellLocal, hitFaceLocal);
            return;
        }

   // Shading standard + specular
    vec4 c = texelFetch(uPalette, int(material), 0);
    vec3 baseColor   = c.rgb;
    float specFactor = c.a;     // 0..1 from palette alpha

    vec3 L = normalize(vec3(0.6, 1.0, 0.3)); // light direction
    vec3 N = normalize(hitNormal);

    // Diffuse
    float ndotlRaw = dot(N, L);
    float ndotl    = max(ndotlRaw, 0.0);
    float ambient  = 0.2;
    float diffuse  = ndotl;
    float lighting = ambient + (1.0 - ambient) * diffuse;

    // View & half vector for Blinn-Phong
    vec3 V = normalize(-rd);           // ray points from camera to scene
    vec3 H = normalize(L + V);

    // Specular only if the light is in front of the surface
    float shininess = 32.0;
    float specTerm  = pow(max(dot(N, H), 0.0), shininess);

    // Mask specular when ndotlRaw <= 0 (back-facing relative to light)
    specTerm *= step(0.0, ndotlRaw);

    float specular = specFactor * specTerm;

    // Final color
    vec3 color = baseColor * lighting + specular * vec3(1.0);

        bool isSelected = (uSelectedObject >= 0 && hitObjectId == uSelectedObject);
        if (isSelected)
        {
            vec3 highlightColor = vec3(1.0, 1.0, 1.0);
            color = mix(color, highlightColor, 0.);
        }

        // Sky dépendant de l'élévation déjà appliqué dans la version précédente
        applyCrosshair(color);
        FragColor = vec4(color, 1.0);
    }
    else
    {
        gl_FragDepth = 1.0;

        if (uPicking == 1)
        {
            // Aucun hit : tout à 0 → objId = -1
            FragColor = encodePicking(-1, ivec3(0), vec3(0.0));
            return;
        }

        // Sky gradient basé sur rd.y (ta version courbée)
        float h = rd.y * 0.5 + 0.5;
        h = clamp(h, 0.0, 1.0);
        h = smoothstep(0.0, 1.0, h);
        float bend = 0.7;
        h = pow(h, bend);

        vec3 bottom = uSkyColor * 0.3;
        vec3 top    = uSkyColor * 1.3;
        vec3 color  = mix(bottom, top, h);

        applyCrosshair(color);
        FragColor = vec4(color, 1.0);
    }
}