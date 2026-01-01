#type vertex
#version 330 core

// Fullscreen quad via gl_VertexID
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
    vUV = pos * 0.5 + 0.5;  // 0..1 across the screen
    gl_Position = vec4(pos, 0.0, 1.0);
}

#type fragment
#version 330 core

in vec2 vUV;
out vec4 FragColor;

uniform vec2  uResolution;

// Rect config
uniform vec4  uRect;          // x, y, w, h (in pixels)
uniform float uCornerRadius;
uniform vec4  uColor;

// Texture config
uniform sampler2D uTex;
uniform int   uUseTexture;    // 0 = no texture, 1 = use
uniform int   uIsCursor;      // 0 = rect, 1 = image/cursor, 2 = glyph
uniform vec4  uTexRectUV;     // sub-rect in the texture (for glyphs / sprites)

// Background gradient (full screen, vertical)
uniform int   uBgGradientMode;   // 0 = off, 1 = vertical bg gradient
uniform vec4  uBgTopColor;
uniform vec4  uBgBottomColor;

// Rect gradient (inside uRect, 45 degrees)
uniform int   uRectGradientMode; // 0 = off, 1 = 45° diag in uRect
uniform vec4  uRectGradColorA;
uniform vec4  uRectGradColorB;

// Dot halo mode (optimised, 1 draw)
uniform int   uDotHaloMode;      // 0 = normal, 1 = halo around inner rect
uniform vec4  uHaloInnerRect;    // x,y,w,h = panel rect
uniform float uHaloInnerRadius;
uniform float uHaloOuterRadius;
uniform float uHaloStep;         // spacing entre points
uniform float uHaloDotRadius;    // taille relative des points dans chaque cellule

float roundedBoxMask(vec2 p, vec2 size, float radius)
{
    // p : coords in [0,w]x[0,h] relative to rect origin
    // size : (w, h)
    vec2 q = p - size * 0.5;
    vec2 b = size * 0.5 - vec2(radius);
    vec2 d = abs(q) - b;
    float outside = length(max(d, 0.0)) - radius;
    return outside;
}

void main()
{
    // y inversé car tu travailles en coords "origine en haut" côté C++
    vec2 fragCoord = vec2(gl_FragCoord.x, uResolution.y - gl_FragCoord.y);

    // Background mode: ignore rects, just vertical gradient
    if (uBgGradientMode == 1)
    {
        float t = fragCoord.y / uResolution.y;
        vec4 col = mix(uBgTopColor, uBgBottomColor, t);
        FragColor = col;
        return;
    }

    // Clip against rect (bounding box pour rect ou halo)
    vec2 p = fragCoord - uRect.xy;
    if (p.x < 0.0 || p.y < 0.0 || p.x > uRect.z || p.y > uRect.w)
        discard;

 // --- Halo de points optimisé (lignes verticales + horizontales → carrés) ---
if (uDotHaloMode == 1)
{
    vec2 innerMin = uHaloInnerRect.xy;
    vec2 innerMax = innerMin + uHaloInnerRect.zw;

    // distance à la boîte intérieure
    float dx = 0.0;
    if (fragCoord.x < innerMin.x)          dx = innerMin.x - fragCoord.x;
    else if (fragCoord.x > innerMax.x)     dx = fragCoord.x - innerMax.x;

    float dy = 0.0;
    if (fragCoord.y < innerMin.y)          dy = innerMin.y - fragCoord.y;
    else if (fragCoord.y > innerMax.y)     dy = fragCoord.y - innerMax.y;

    float dist = length(vec2(dx, dy));
    if (dist < uHaloInnerRadius || dist > uHaloOuterRadius)
        discard;

    // Motif 1D vertical (lignes)
    float localX = (fragCoord.x - innerMin.x) / uHaloStep;
    float fx = fract(localX);                      // 0..1 dans la cellule
    float dxLine = abs(fx - 0.5) * uHaloStep;      // dist en pixels à la ligne la plus proche

    // Motif 1D horizontal (lignes)
    float localY = (fragCoord.y - innerMin.y) / uHaloStep;
    float fy = fract(localY);
    float dyLine = abs(fy - 0.5) * uHaloStep;      // dist en pixels à la ligne la plus proche

    // demi-épaisseur d'une ligne (niveau de "grosseur" du point)
    float lineHalfWidth = uHaloDotRadius * uHaloStep;

    float vMask = dxLine < lineHalfWidth ? 1.0 : 0.0;
    float hMask = dyLine < lineHalfWidth ? 1.0 : 0.0;

    // intersection → petits carrés
    float mask = vMask * hMask;
    if (mask <= 0.0)
        discard;

    // fade radial depuis le bord du panneau
    float t = 1.0 - (dist - uHaloInnerRadius) / (uHaloOuterRadius - uHaloInnerRadius);
    t = clamp(t, 0.0, 1.0);

    vec4 col = uColor;
    col.a *= t * mask;

    if (col.a <= 0.001)
        discard;

    FragColor = col;
    return;
}


    // --- Cas normal (rects, boutons, texte, curseur) ---

    // Rounded corners
    if (uCornerRadius > 0.0)
    {
        float dist = roundedBoxMask(p, uRect.zw, uCornerRadius);
        if (dist > 0.0) discard;
    }

    // Base color or 45° gradient inside rect
    vec4 baseColor = uColor;
    if (uRectGradientMode == 1)
    {
        vec2 uvRect = p / uRect.zw;
        // 45° diagonal: (x increasing, y decreasing)
        float t = clamp( (uvRect.x + (1.0 - uvRect.y)) * 0.5, 0.0, 1.0 );
        baseColor = mix(uRectGradColorA, uRectGradColorB, t);
    }

    if (uUseTexture == 1)
    {
        // Map local rect coords -> [0,1] inside uTexRectUV
        vec2 uvRect = p / uRect.zw;
        vec2 atlasUV = mix(uTexRectUV.xy, uTexRectUV.zw, uvRect);
        vec4 texel = texture(uTex, atlasUV);

        vec4 col = texel * baseColor;
        if (col.a <= 0.001)
            discard;

        FragColor = col;
    }
    else
    {
        if (baseColor.a <= 0.001)
            discard;
        FragColor = baseColor;
    }
}
