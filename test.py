import math
import random
import numpy as np
import pygame

# ============================================================
# Config
# ============================================================
GRID_W, GRID_H = 40, 26      # world grid size in *cells*
CELL = 28                    # screen pixels per world cell (for drawing)
MARGIN = 24
W = GRID_W * CELL + 2 * MARGIN
H = GRID_H * CELL + 2 * MARGIN

# Colors
BG = (18, 18, 22)
GRID_COL = (60, 60, 72)
TEXT = (215, 215, 225)
RAY_COL = (255, 220, 80)
ORIGIN_COL = (120, 200, 255)
WORLD_STEP_VERT = (255, 110, 110)   # vertical borders crossed in world DDA
WORLD_STEP_HORZ = (110, 180, 255)   # horizontal borders crossed in world DDA
HIT_COL = (110, 255, 140)
CAND_COL = (220, 220, 220)          # candidate (uncommitted) hit marker

AABB_CELL_FILL_ALPHA = 70
OBJ_COLORS = [
    (255,120,120),
    (120,255,160),
    (120,200,255),
    (255,200,120),
    (200,120,255),
    (160,255,255),
]

# Random object generation
BITMAP_COUNT = 3
BITMAP_W_RANGE = (8, 13)         # bitmap width in pixels (local pixel grid)
BITMAP_H_RANGE = (6, 11)         # bitmap height in pixels
PIXEL_DENSITY = 0.35             # probability a bitmap pixel is opaque
PIXEL_SIZE_RANGE = (0.8, 1.8)    # world *cells* per bitmap pixel
ROT_RANGE = (-math.pi*0.8, math.pi*0.8)

# Viz / stepping
STEP_INTERVAL_MS = 140
LINE_THICK = 2
BORDER_MARK_THICK = 5
EPS = 1e-9

# ============================================================
# Pygame init
# ============================================================
pygame.init()
pygame.display.set_caption("World DDA + OBB Bitmap DDA (NumPy vectors) with Closest-Candidate Hit")
screen = pygame.display.set_mode((W, H))
font = pygame.font.SysFont("consolas", 16)

# ------------------------------------------------------------
# Small helpers for vector / drawing conversions
# ------------------------------------------------------------
def v2(x, y):
    """Create a float64 NumPy 2D vector."""
    return np.array([x, y], dtype=np.float64)

def as_tuple(vec):
    """Convert a (2,) numpy vector to a Python tuple of floats (for Pygame)."""
    return (float(vec[0]), float(vec[1]))

def world_to_screen(wx, wy):
    """World grid units -> screen pixels."""
    return (MARGIN + wx * CELL, MARGIN + wy * CELL)

def wv_to_screen(vec):
    """World vector to screen (tuple)."""
    return world_to_screen(vec[0], vec[1])

def draw_grid(surface):
    for gx in range(GRID_W + 1):
        x = MARGIN + gx * CELL
        pygame.draw.line(surface, GRID_COL, (x, MARGIN), (x, MARGIN + GRID_H * CELL), 1)
    for gy in range(GRID_H + 1):
        y = MARGIN + gy * CELL
        pygame.draw.line(surface, GRID_COL, (MARGIN, y), (MARGIN + GRID_W * CELL, y), 1)

# ============================================================
# Amanatides & Woo (2D DDA on a unit grid), NumPy version
# ============================================================
class DDA2D:
    """
    Generic 2D DDA that walks a unit grid with a ray:
       p(t) = o + t * d
    o, d are (2,) numpy arrays. The param t here is the same 't' you pass in
    (we don't normalize d), so DDA times are directly comparable across spaces
    where we transform both o and d consistently.
    """
    def __init__(self, origin: np.ndarray, direction: np.ndarray):
        self.o = origin.astype(np.float64)
        self.d = direction.astype(np.float64)

        self.x0, self.y0 = self.o
        self.dx, self.dy = self.d

        # Current integer cell indices
        self.ix = int(np.floor(self.x0))
        self.iy = int(np.floor(self.y0))

        # Step signs along each axis
        self.stepx = 0 if abs(self.dx) < EPS else (1 if self.dx > 0.0 else -1)
        self.stepy = 0 if abs(self.dy) < EPS else (1 if self.dy > 0.0 else -1)

        # Parametric distance to cross one cell along each axis
        self.tDeltaX = math.inf if abs(self.dx) < EPS else abs(1.0 / self.dx)
        self.tDeltaY = math.inf if abs(self.dy) < EPS else abs(1.0 / self.dy)

        # Distance to the first grid step along each axis
        if self.dx > 0:
            self.tMaxX = ((self.ix + 1) - self.x0) / self.dx
        elif self.dx < 0:
            self.tMaxX = (self.x0 - self.ix) / (-self.dx)
        else:
            self.tMaxX = math.inf

        if self.dy > 0:
            self.tMaxY = ((self.iy + 1) - self.y0) / self.dy
        elif self.dy < 0:
            self.tMaxY = (self.y0 - self.iy) / (-self.dy)
        else:
            self.tMaxY = math.inf

        self.t = 0.0
        self.last_point = self.o.copy()  # (2,) numpy vector

    def step(self):
        """
        Advance to the next grid boundary, returning diagnostics.
        The returned 't' is the param at the boundary intersection.
        """
        crossed_vertical = self.tMaxX < self.tMaxY
        if crossed_vertical:
            t_next = self.tMaxX
            self.tMaxX += self.tDeltaX
            border_type = 'vertical'
            border_x = self.ix + (1 if self.stepx > 0 else 0)
            border_y = None
            self.ix += self.stepx
        else:
            t_next = self.tMaxY
            self.tMaxY += self.tDeltaY
            border_type = 'horizontal'
            border_x = None
            border_y = self.iy + (1 if self.stepy > 0 else 0)
            self.iy += self.stepy

        hit_point = self.o + self.d * t_next  # (2,) numpy vector

        info = {
            "from_point": self.last_point.copy(),
            "hit_point": hit_point.copy(),
            "t": t_next,
            "ix": self.ix,
            "iy": self.iy,
            "border_type": border_type,
            "border_x": border_x,
            "border_y": border_y
        }

        self.last_point = hit_point
        self.t = t_next
        return info

# ============================================================
# Bitmap object: OBB transform + local boolean pixel grid
# ============================================================
class BitmapOBB:
    """
    A bitmap (boolean pixels) placed in the world by:
      - center (cx,cy) in world units,
      - rotation (angle, radians),
      - pixel size ps (world cells per bitmap pixel),
    yielding an oriented bounding box (OBB). We keep a local pixel grid
    [0..w] x [0..h] aligned with the OBB axes.
    """
    def __init__(self, w, h, pixels, center, angle, pixel_size, color):
        self.w = int(w)
        self.h = int(h)
        self.pixels = pixels                 # [h][w] bool
        self.c = np.array(center, dtype=np.float64)  # center (2,)
        self.angle = float(angle)
        self.ps = float(pixel_size)          # world cells per bitmap pixel
        self.color = color

        # Rotation matrix R (world <- local), and its transpose for inverse
        c, s = math.cos(self.angle), math.sin(self.angle)
        self.R = np.array([[ c, -s],
                           [ s,  c]], dtype=np.float64)
        self.RT = self.R.T  # inverse since R is orthonormal

        # Precompute AABB in world space
        self.aabb_min, self.aabb_max = self.compute_aabb()

    # ------------- transforms -------------
    def _local_centered(self, lp: np.ndarray) -> np.ndarray:
        """Local pixel coords (top-left origin) -> centered local coords (0,0 at center)."""
        return (lp - v2(self.w, self.h) * 0.5) * self.ps

    def local_to_world(self, lx, ly) -> np.ndarray:
        """Local pixel coords -> world coords (2,)."""
        p_local = v2(lx, ly)
        pc = self._local_centered(p_local)      # centered, scaled
        return self.c + self.R @ pc

    def world_to_local(self, wx, wy) -> np.ndarray:
        """World coords -> local pixel coords (top-left origin)."""
        w = v2(wx, wy)
        pc = self.RT @ (w - self.c)             # rotate by -angle
        lp = pc / self.ps + v2(self.w, self.h) * 0.5
        return lp

    def dir_world_to_local(self, dx, dy) -> np.ndarray:
        """World ray direction -> local pixel-space direction."""
        d = v2(dx, dy)
        return self.RT @ d / self.ps

    # ------------- bounds -------------
    def compute_aabb(self):
        """Compute world AABB by transforming the four OBB corners."""
        corners = [v2(0,0), v2(self.w,0), v2(self.w,self.h), v2(0,self.h)]
        pts = [self.local_to_world(p[0], p[1]) for p in corners]
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        return (min(xs), min(ys)), (max(xs), max(ys))

    def aabb_cells(self):
        """Return integer world-cell range covered by the AABB (inclusive)."""
        (minx, miny), (maxx, maxy) = self.aabb_min, self.aabb_max
        ix0 = max(0, int(np.floor(minx)))
        iy0 = max(0, int(np.floor(miny)))
        ix1 = min(GRID_W - 1, int(np.floor(maxx - EPS)))
        iy1 = min(GRID_H - 1, int(np.floor(maxy - EPS)))
        return ix0, iy0, ix1, iy1

    # ------------- ray query in local pixel grid -------------
    def ray_hit_pixel(self, o_world: np.ndarray, d_world: np.ndarray, t_best=float('inf')):
        """
        Intersect the ray (in *world* units) with this bitmap's local axis-aligned
        rectangle [0..w] x [0..h] (in pixel units). Then run a 2D DDA over the
        local pixel grid to find the first opaque pixel.

        IMPORTANT: We transform BOTH origin and direction to local pixel space:
          - rotate by -angle (R^T)
          - scale by 1/ps
        This keeps the DDA 't' values numerically identical to world 't'.

        Returns: (hit:bool, t_world, (ix, iy) pixel, local_hit:(2,), world_hit:(2,))
        """
        # Ray to local pixel space
        lp = self.world_to_local(o_world[0], o_world[1])
        ld = self.dir_world_to_local(d_world[0], d_world[1])
        lx, ly = lp
        ldx, ldy = ld

        # --- slab test vs local rectangle [0,w]x[0,h] (still in world 't' units) ---
        def slab(p, d, lo, hi):
            if abs(d) < EPS:
                if p < lo or p > hi:
                    return (1.0, 0.0)  # empty interval
                return (-math.inf, math.inf)
            t1 = (lo - p) / d
            t2 = (hi - p) / d
            return (min(t1, t2), max(t1, t2))

        tx1, tx2 = slab(lx, ldx, 0.0, self.w)
        ty1, ty2 = slab(ly, ldy, 0.0, self.h)
        t_enter = max(tx1, ty1)
        t_exit  = min(tx2, ty2)

        # Reject if no overlap or intersection is fully behind the origin
        if t_enter > t_exit or t_exit < 0.0:
            return (False, None, None, None, None)

        # Early-out: even the rectangle entry cannot beat current best
        if t_enter >= t_best:
            return (False, None, None, None, None)

        # Start walking at max(0, t_enter). If origin is inside, t_enter < 0.
        t0 = max(t_enter, 0.0)
        start = v2(lx + ldx * t0, ly + ldy * t0)

        # Nudge away from exact borders to avoid undefined cell membership
        start[0] = min(max(start[0], 0.0 + 1e-7), self.w - 1e-7)
        start[1] = min(max(start[1], 0.0 + 1e-7), self.h - 1e-7)

        # Local DDA on the pixel grid (unit cells)
        dda = DDA2D(start, ld)

        # Check starting cell first
        if 0 <= dda.ix < self.w and 0 <= dda.iy < self.h:
            if self.pixels[dda.iy][dda.ix]:
                lhit = start.copy()
                wh = self.local_to_world(lhit[0], lhit[1])
                return (True, t0, (dda.ix, dda.iy), lhit, wh)

        # Walk until we leave the local rectangle or hit an opaque pixel
        max_steps = (self.w + self.h) * 4 + 100
        for _ in range(max_steps):
            info = dda.step()
            if not (0 <= dda.ix < self.w and 0 <= dda.iy < self.h):
                break
            if self.pixels[dda.iy][dda.ix]:
                lhit = info["hit_point"]
                wh = self.local_to_world(lhit[0], lhit[1])
                return (True, info["t"], (dda.ix, dda.iy), lhit, wh)

        return (False, None, None, None, None)

    # ------------- drawing -------------
    def draw_pixels(self, surface):
        """Draw each opaque pixel as a rotated quad in world space."""
        for j in range(self.h):
            for i in range(self.w):
                if not self.pixels[j][i]:
                    continue
                corners = [v2(i, j), v2(i+1, j), v2(i+1, j+1), v2(i, j+1)]
                pts = [wv_to_screen(self.local_to_world(p[0], p[1])) for p in corners]
                pygame.draw.polygon(surface, self.color, pts, 0)

    def draw_obb_outline(self, surface):
        corners = [v2(0,0), v2(self.w,0), v2(self.w,self.h), v2(0,self.h)]
        pts = [wv_to_screen(self.local_to_world(p[0], p[1])) for p in corners]
        pygame.draw.polygon(surface, self.color, pts, 2)

    def draw_aabb_outline(self, surface):
        (minx, miny), (maxx, maxy) = self.aabb_min, self.aabb_max
        x1, y1 = world_to_screen(minx, miny)
        x2, y2 = world_to_screen(maxx, maxy)
        rect = pygame.Rect(min(x1, x2), min(y1, y2), abs(x2 - x1), abs(y2 - y1))
        pygame.draw.rect(surface, self.color, rect, 1)

# ============================================================
# Scene: world DDA + candidate selection logic
# ============================================================
class Scene:
    def __init__(self):
        # World state
        self.objects = []
        self.cell_map = {}               # (ix,iy) -> [object_ids whose AABB touches the cell]
        self.origin = v2(5.5, 5.5)       # (2,) numpy
        self.direction = v2(1.0, 0.7)    # (2,) numpy

        # DDA state
        self.dda = None
        self.world_steps = []            # list of world DDA steps (for drawing)
        self.tested_ids = set()          # avoid re-testing same object multiple times

        # Result state
        self.ray_hit = None              # final committed hit dict
        self.best_candidate = None       # uncommitted closest hit dict

        # UI state
        self.autoplay = False
        self.dragging_right = False
        self.show_pixels = True
        self.show_aabb_cells = True
        self.show_candidate = True

        self.reset_scene()

    # ------------- scene setup -------------
    def reset_scene(self):
        self.objects = self.make_random_objects()
        self.build_cell_map_from_aabbs()
        self.reset_ray_state()

    def reset_ray_state(self):
        # Clamp origin inside world
        self.origin[0] = min(max(self.origin[0], 0.001), GRID_W - 0.001)
        self.origin[1] = min(max(self.origin[1], 0.001), GRID_H - 0.001)
        if np.linalg.norm(self.direction) < EPS:
            self.direction = v2(1e-6, 0.0)

        self.dda = DDA2D(self.origin, self.direction)
        self.world_steps = []
        self.ray_hit = None
        self.best_candidate = None
        self.tested_ids = set()

    def make_random_objects(self):
        objs = []
        for k in range(BITMAP_COUNT):
            w = random.randint(*BITMAP_W_RANGE)
            h = random.randint(*BITMAP_H_RANGE)

            # Random bitmap (ensure at least one opaque pixel)
            pixels = [[(random.random() < PIXEL_DENSITY) for _ in range(w)] for _ in range(h)]
            if not any(any(row) for row in pixels):
                pixels[random.randrange(h)][random.randrange(w)] = True

            ps = random.uniform(*PIXEL_SIZE_RANGE)
            total_w = w * ps
            total_h = h * ps
            cx = random.uniform(3 + total_w * 0.5, GRID_W - 3 - total_w * 0.5)
            cy = random.uniform(3 + total_h * 0.5, GRID_H - 3 - total_h * 0.5)
            ang = random.uniform(*ROT_RANGE)
            color = OBJ_COLORS[k % len(OBJ_COLORS)]

            objs.append(BitmapOBB(w, h, pixels, (cx, cy), ang, ps, color))
        return objs

    def build_cell_map_from_aabbs(self):
        self.cell_map = {}
        for oid, obj in enumerate(self.objects):
            ix0, iy0, ix1, iy1 = obj.aabb_cells()
            for y in range(iy0, iy1 + 1):
                for x in range(ix0, ix1 + 1):
                    self.cell_map.setdefault((x, y), []).append(oid)

    # ------------- interaction -------------
    def set_origin_from_mouse(self, mx, my):
        gx = (mx - MARGIN) / CELL
        gy = (my - MARGIN) / CELL
        self.origin = v2(
            min(max(gx, 0.001), GRID_W - 0.001),
            min(max(gy, 0.001), GRID_H - 0.001)
        )
        self.reset_ray_state()

    def set_direction_from_mouse(self, mx, my):
        gx = (mx - MARGIN) / CELL
        gy = (my - MARGIN) / CELL
        d = v2(gx, gy) - self.origin
        if np.linalg.norm(d) < EPS:
            d = v2(1e-6, 0.0)
        self.direction = d
        self.reset_ray_state()

    # ------------- core stepping w/ closest-candidate logic -------------
    def step_world(self):
        # If already committed a final hit, nothing to do
        if self.ray_hit is not None:
            return

        # If we've marched past the candidate time, we can safely commit it
        if self.best_candidate is not None and self.dda.t >= self.best_candidate["t"] - 1e-9:
            self.ray_hit = self.best_candidate
            return

        # Advance one world grid boundary
        info = self.dda.step()
        self.world_steps.append(info)

        ix, iy = info["ix"], info["iy"]

        # If outside world, finalize any candidate and stop
        if not (0 <= ix < GRID_W and 0 <= iy < GRID_H):
            if self.best_candidate is not None:
                self.ray_hit = self.best_candidate
            return

        # Query objects whose AABB touches this world cell
        t_best = self.best_candidate["t"] if self.best_candidate else float('inf')
        for oid in self.cell_map.get((ix, iy), []):
            if oid in self.tested_ids:
                continue
            self.tested_ids.add(oid)

            hit, t, pix_ij, lhit, whit = self.objects[oid].ray_hit_pixel(
                self.origin, self.direction, t_best=t_best
            )
            if hit and t < t_best:
                self.best_candidate = {
                    "object_id": oid,
                    "t": t,
                    "pixel": pix_ij,
                    "world_hit": whit,      # (2,) numpy
                    "local_hit": lhit       # (2,) numpy
                }
                t_best = t  # tighten bound

        # If our world param has now passed the candidate, commit it
        if self.best_candidate is not None and self.dda.t >= self.best_candidate["t"] - 1e-9:
            self.ray_hit = self.best_candidate

    # ------------- drawing -------------
    def draw(self, surface):
        surface.fill(BG)
        draw_grid(surface)

        # Draw AABB-covered cells with translucent fills
        if self.show_aabb_cells:
            for (x, y), ids in self.cell_map.items():
                rect = pygame.Rect(MARGIN + x*CELL + 1, MARGIN + y*CELL + 1, CELL - 1, CELL - 1)
                for oid in ids:
                    col = self.objects[oid].color + (AABB_CELL_FILL_ALPHA,)
                    s = pygame.Surface((rect.w, rect.h), pygame.SRCALPHA)
                    s.fill(col)
                    screen.blit(s, (rect.x, rect.y))

        # Draw objects (pixels + outlines)
        for obj in self.objects:
            if self.show_pixels:
                obj.draw_pixels(surface)
            obj.draw_obb_outline(surface)
            obj.draw_aabb_outline(surface)

        # Draw world DDA path + border marks
        for st in self.world_steps:
            p0 = wv_to_screen(st["from_point"])
            p1 = wv_to_screen(st["hit_point"])
            pygame.draw.line(surface, RAY_COL, p0, p1, LINE_THICK)
            if st["border_type"] == "vertical":
                bx = st["border_x"]
                x_px, y_px = world_to_screen(bx, st["iy"])
                pygame.draw.line(surface, WORLD_STEP_VERT, (x_px, y_px), (x_px, y_px + CELL), BORDER_MARK_THICK)
            else:
                x_px, y_px = world_to_screen(st["ix"], st["border_y"])
                pygame.draw.line(surface, WORLD_STEP_HORZ, (x_px, y_px), (x_px + CELL, y_px), BORDER_MARK_THICK)

        # Ray from origin to last point (or to hit)
        last_point = self.dda.last_point if self.ray_hit is None else self.ray_hit["world_hit"]
        pygame.draw.circle(surface, ORIGIN_COL, world_to_screen(self.origin[0], self.origin[1]), 5)
        pygame.draw.line(surface, RAY_COL,
                         world_to_screen(self.origin[0], self.origin[1]),
                         world_to_screen(last_point[0], last_point[1]),
                         LINE_THICK)

        # Uncommitted candidate marker (optional)
        if self.best_candidate is not None and self.ray_hit is None and self.show_candidate:
            hc = self.best_candidate["world_hit"]
            pygame.draw.circle(surface, CAND_COL, world_to_screen(hc[0], hc[1]), 5, 1)

        # Committed hit marker
        if self.ray_hit is not None:
            hh = self.ray_hit["world_hit"]
            pygame.draw.circle(surface, HIT_COL, world_to_screen(hh[0], hh[1]), 6)

        # HUD
        hud = [
            "Left: set origin | Right drag+release: set direction",
            "N: step | Space: autoplay | R: regenerate | V: pixels | A: AABB-cells | C: candidate",
            f"Origin=({self.origin[0]:.2f},{self.origin[1]:.2f})  Dir=({self.direction[0]:.2f},{self.direction[1]:.2f})",
            f"World steps: {len(self.world_steps)}  t_world={self.dda.t:.4f}",
        ]
        if self.best_candidate is not None and self.ray_hit is None:
            hud.append(f"Best candidate: obj#{self.best_candidate['object_id']} t={self.best_candidate['t']:.4f} pixel={self.best_candidate['pixel']}")
        if self.ray_hit is not None:
            hud.append(f"HIT → obj#{self.ray_hit['object_id']} pixel={self.ray_hit['pixel']}  t={self.ray_hit['t']:.4f}")

        y = 6
        for s in hud:
            screen.blit(font.render(s, True, TEXT), (8, y))
            y += 18

# ============================================================
# Main
# ============================================================
def main():
    clock = pygame.time.Clock()
    scene = Scene()
    AUTOSTEP = pygame.USEREVENT + 1
    pygame.time.set_timer(AUTOSTEP, STEP_INTERVAL_MS)

    running = True
    while running:
        for event in pygame.event.get():
            if event.type == pygame.QUIT:
                running = False

            elif event.type == pygame.KEYDOWN:
                if event.key == pygame.K_ESCAPE:
                    running = False
                elif event.key == pygame.K_n:
                    scene.step_world()
                elif event.key == pygame.K_SPACE:
                    scene.autoplay = not scene.autoplay
                elif event.key == pygame.K_r:
                    scene.reset_scene()
                elif event.key == pygame.K_v:
                    scene.show_pixels = not scene.show_pixels
                elif event.key == pygame.K_a:
                    scene.show_aabb_cells = not scene.show_aabb_cells
                elif event.key == pygame.K_c:
                    scene.show_candidate = not scene.show_candidate

            elif event.type == pygame.MOUSEBUTTONDOWN:
                if event.button == 1:
                    scene.set_origin_from_mouse(*event.pos)
                elif event.button == 3:
                    scene.dragging_right = True

            elif event.type == pygame.MOUSEBUTTONUP:
                if event.button == 3 and scene.dragging_right:
                    scene.dragging_right = False
                    scene.set_direction_from_mouse(*event.pos)

            elif event.type == AUTOSTEP and scene.autoplay:
                scene.step_world()

        # Direction preview while dragging (drawn *before* scene.draw)
        if scene.dragging_right:
            mx, my = pygame.mouse.get_pos()
            gx = (mx - MARGIN) / CELL
            gy = (my - MARGIN) / CELL
            o = world_to_screen(scene.origin[0], scene.origin[1])
            p = world_to_screen(gx, gy)
            pygame.draw.line(screen, (180, 180, 180), o, p, 1)

        scene.draw(screen)
        pygame.display.flip()
        clock.tick(60)

    pygame.quit()

if __name__ == "__main__":
    main()
