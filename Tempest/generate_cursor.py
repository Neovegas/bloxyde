# make_cursor_bspline.py
#
# Génère un curseur "étoile à 4 branches" :
#  - forme définie par une courbe de Bézier cubique (tangentes alignées aux axes)
#  - paramètre de "sharpness" pour régler à quel point les pointes sont aiguës
#  - intérieur blanc, bord noir plus épais, extérieur transparent
#
# Nécessite : pip install pillow

from PIL import Image
import math
import bisect

def bezier_point(t, P0, P1, P2, P3):
    """Évalue un Bézier cubique au paramètre t ∈ [0,1]."""
    u = 1.0 - t
    x = (u*u*u)*P0[0] + 3.0*(u*u)*t*P1[0] + 3.0*u*(t*t)*P2[0] + (t*t*t)*P3[0]
    y = (u*u*u)*P0[1] + 3.0*(u*u)*t*P1[1] + 3.0*u*(t*t)*P2[1] + (t*t*t)*P3[1]
    return x, y

def build_radial_samples(sharpness, num_samples=4096):
    """
    Construit un tableau (theta -> r_boundary(theta)) pour un quadrant.

    sharpness ∈ [0,1] :
      0.0 = pointes très épaisses (formes "molles")
      1.0 = pointes très aiguës, branches fines
    """
    # On mappe sharpness sur un offset des points de contrôle
    #  c petit -> courbe gonflée, c grand -> courbe creusée (branches fines)
    c = 0.2 + 0.6 * float(sharpness)   # c ∈ [0.2, 0.8]

    # Bézier dans le 1er quadrant : P0 en haut, P3 à droite
    P0 = (0.0, 1.0)
    P1 = (0.0, 1.0 - c)   # handle vertical -> tangente verticale en P0
    P2 = (1.0 - c, 0.0)   # handle horizontal -> tangente horizontale en P3
    P3 = (1.0, 0.0)

    pairs = []
    for i in range(num_samples + 1):
        t = i / float(num_samples)
        x, y = bezier_point(t, P0, P1, P2, P3)
        theta = math.atan2(y, x)      # [0, pi/2]
        r     = math.hypot(x, y)
        pairs.append((theta, r))

    # Tri par angle croissant
    pairs.sort(key=lambda p: p[0])
    thetas = [p[0] for p in pairs]
    radii  = [p[1] for p in pairs]
    return thetas, radii

def lookup_radius(theta, thetas, radii):
    """Interpolation linéaire de r_boundary(theta) à partir du tableau trié."""
    i = bisect.bisect_left(thetas, theta)
    if i <= 0:
        return radii[0]
    if i >= len(thetas):
        return radii[-1]

    t0, t1 = thetas[i - 1], thetas[i]
    r0, r1 = radii[i - 1], radii[i]
    if t1 == t0:
        return r0
    k = (theta - t0) / (t1 - t0)
    return r0 + (r1 - r0) * k

def generate_cursor_bspline(
    size=64,
    scale=4,
    sharpness=0.5,
    border_px=3,
    output_path="cursor.png"
):
    """
    Génère l'image de curseur.

    size       : taille finale en pixels (size x size)
    scale      : facteur de sur-échantillonnage (4 => rendu à 256x256 puis downscale)
    sharpness  : [0..1]  0 = branches épaisses ; 1 = très fines / pointes aiguës
    border_px  : épaisseur de la bordure noire en pixels finaux
    output_path: nom du fichier PNG de sortie
    """
    hi_size = size * scale
    center  = (hi_size - 1) / 2.0
    R       = center  # rayon "max" pour la normalisation [-1,1]

    # Pré-calcul des échantillons (theta -> r_boundary)
    thetas, radii = build_radial_samples(sharpness)

    # On veut un bord d'épaisseur 'border_px' en version finale
    hi_border = int(border_px * scale)
    border_radius2 = hi_border * hi_border

    # Masque "inside" haute résolution
    inside = [[False] * hi_size for _ in range(hi_size)]

    for y in range(hi_size):
        for x in range(hi_size):
            # Coordonnées normalisées (0 au centre, +-1 aux bords)
            X = (x + 0.5 - center) / R
            Y = (y + 0.5 - center) / R

            u = abs(X)
            v = abs(Y)

            # En dehors du carré englobant [-1,1]^2 : on peut déjà ignorer
            if u > 1.0 or v > 1.0:
                continue

            if u == 0.0 and v == 0.0:
                inside[y][x] = True
                continue

            theta = math.atan2(v, u)
            r     = math.hypot(u, v)
            r_bnd = lookup_radius(theta, thetas, radii)

            if r <= r_bnd:
                inside[y][x] = True

    # Masque "interior" pour épaissir le bord :
    # un pixel est "interior" s'il reste à l'intérieur pour tout
    # point dans un disque de rayon 'hi_border' autour de lui.
    interior = [[False] * hi_size for _ in range(hi_size)]

    for y in range(hi_size):
        for x in range(hi_size):
            if not inside[y][x]:
                continue

            ok = True
            y0 = max(0, y - hi_border)
            y1 = min(hi_size - 1, y + hi_border)
            x0 = max(0, x - hi_border)
            x1 = min(hi_size - 1, x + hi_border)

            for yy in range(y0, y1 + 1):
                dy  = yy - y
                dy2 = dy * dy
                for xx in range(x0, x1 + 1):
                    dx = xx - x
                    if dx * dx + dy2 > border_radius2:
                        continue
                    if not inside[yy][xx]:
                        ok = False
                        break
                if not ok:
                    break

            if ok:
                interior[y][x] = True

    # Construction de l'image haute résolution RGBA
    img_hi = Image.new("RGBA", (hi_size, hi_size), (0, 0, 0, 0))
    px = img_hi.load()

    for y in range(hi_size):
        for x in range(hi_size):
            if not inside[y][x]:
                continue
            if interior[y][x]:
                # Intérieur : blanc opaque
                px[x, y] = (255, 255, 255, 255)
            else:
                # Bord : noir opaque
                px[x, y] = (0, 0, 0, 255)

    # Downscale vers la taille finale avec anti-alias
    try:
        resample = Image.Resampling.LANCZOS
    except AttributeError:
        resample = Image.LANCZOS

    img = img_hi.resize((size, size), resample=resample)
    img.save(output_path)
    print(f"Saved cursor to {output_path} (size={size}x{size}, sharpness={sharpness}, border={border_px}px)")

if __name__ == "__main__":
    # Exemple : curseur 64x64, branches assez fines, bord épais
    generate_cursor_bspline(
        size=64,
        scale=4,
        sharpness=0.7,  # 0.0 = gras, 1.0 = très aigu
        border_px=4,
        output_path="cursor.png"
    )
