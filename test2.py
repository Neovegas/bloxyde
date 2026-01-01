import pygame
import random
import numpy as np

# Initialize pygame
pygame.init()

# Window settings
WIDTH, HEIGHT = 800, 600
CELL_SIZE = 10
WIN = pygame.display.set_mode((WIDTH, HEIGHT))
pygame.display.set_caption("Random Rotated Voxels (Grab & Rotate)")

# Colors
BLACK = (0, 0, 0)
RED = (255, 0, 0)
GREEN = (255, 0, 0)

OBJ_COLORS =   [
    (255,120,120),
    (120,255,160),
    (120,200,255),
    (255,200,120),
    (200,120,255),
    (160,255,255),
]

# Clock
clock = pygame.time.Clock()


class RenderGrid:
    def __init__(self, rows=40, cols=30):
        self.rows = rows
        self.cols = cols
        self.cell_w = WIDTH / rows
        self.cell_h = HEIGHT / cols
        self.cells = [[[] for _ in range(cols)] for _ in range(rows)]

    def clear(self):
        for r in range(self.rows):
            for c in range(self.cols):
                self.cells[r][c].clear()

    def update(self, voxels):
        """Update grid occupancy from voxel AABBs"""
        self.clear()
        for i, v in enumerate(voxels):
            min_x, min_y, max_x, max_y = v.aabb
            # Convert to grid coords
            c0 = max(0, int(min_x // self.cell_w))
            r0 = max(0, int(min_y // self.cell_h))
            c1 = min(self.rows - 1, int(max_x // self.cell_w))
            r1 = min(self.cols - 1, int(max_y // self.cell_h))
            # Fill cells
            for r in range(r0, r1 + 1):
                for c in range(c0, c1 + 1):
                    self.cells[c][r].append(i)
    def draw(self, surface, voxels):
        for r in range(self.cols):
            for c in range(self.rows):
                ids = self.cells[c][r]
                if ids:
                    # Average colors of voxels in this cell
                    total = np.array([0, 0, 0], dtype=float)
                    for vid in ids:
                        total += voxels[vid].color
                    total /= len(ids) * 2
                    color = tuple(total.astype(int))
                    rect = pygame.Rect(c * self.cell_w, r * self.cell_h,
                                       self.cell_w, self.cell_h)
                    pygame.draw.rect(surface, color, rect)

        # ---- draw grey grid lines on top ----
        grey = (80, 80, 80)
        # vertical lines
        for c in range(self.rows + 1):
            x = int(c * self.cell_w)
            pygame.draw.line(surface, grey, (x, 0), (x, HEIGHT), 1)
        # horizontal lines
        for r in range(self.cols + 1):
            y = int(r * self.cell_h)
            pygame.draw.line(surface, grey, (0, y), (WIDTH, y), 1)

class Voxel:
    def __init__(self, rows=10, cols=10):
        self.dims = np.array([rows, cols])
        self.grid = np.random.choice([0, 0, 1], size=(rows, cols))

        # Random position
        tr = np.random.randint(100, WIDTH - 100, size=(2))

        # Random rotation
        angle = random.uniform(0, 2 * np.pi)
        self.angle = angle
        self.translation = np.array(tr, dtype=float)

        # Random color
        self.color = random.choice(OBJ_COLORS)

        self.update_matrix()

    def update_matrix(self):
        S = np.array([[CELL_SIZE, 0, 0],
                      [0, CELL_SIZE, 0],
                      [0, 0, 1]], dtype=float)
        c, s = np.cos(self.angle), np.sin(self.angle)
        R = np.array([[c, -s, 0],
                      [s, c, 0],
                      [0, 0, 1]], dtype=float)
        T = np.array([[1, 0, self.translation[0]],
                      [0, 1, self.translation[1]],
                      [0, 0, 1]], dtype=float)
        self.mat = T @ R @ S
        self.aabb = self.compute_aabb()

    def compute_aabb(self):
        rows, cols = self.grid.shape
        corners = np.array([
            [0, 0, 1],
            [cols, 0, 1],
            [cols, rows, 1],
            [0, rows, 1]
        ], dtype=float).T
        transformed = (self.mat @ corners).T
        xs, ys = transformed[:, 0], transformed[:, 1]
        return (xs.min(), ys.min(), xs.max(), ys.max())

    def contains_point(self, pos):
        min_x, min_y, max_x, max_y = self.aabb
        x, y = pos
        return min_x <= x <= max_x and min_y <= y <= max_y

    def draw(self, surface):
        rows, cols = self.grid.shape
        for r in range(rows):
            for c in range(cols):
                if self.grid[r, c] == 1:
                    corners = np.array([
                        [c, r, 1],
                        [c + 1, r, 1],
                        [c + 1, r + 1, 1],
                        [c, r + 1, 1]
                    ], dtype=float).T
                    transformed = (self.mat @ corners).T
                    points = [(p[0], p[1]) for p in transformed]
                    pygame.draw.polygon(surface, self.color, points)

        # Draw AABB in white
        min_x, min_y, max_x, max_y = self.aabb
        pygame.draw.rect(surface, (255, 255, 255),
                         pygame.Rect(min_x, min_y, max_x - min_x, max_y - min_y), 1)

        corners = np.array([ [0, 0, 1], [cols , 0, 1], [cols , rows , 1], [0, rows , 1] ], dtype=float).T 
        transformed = (self.mat @ corners).T 
        points = [(p[0], p[1]) for p in transformed] 
        pygame.draw.polygon(surface, (0,255,0), points,1)

# Store voxels
voxels = []
grid = RenderGrid(40, 30)
selected_voxel = None
drag_offset = (0, 0)
rotating = False

# ray


    

class Ray:
    def __init__(self, origin, direction, color=(255,0,0)):
        self.origin = np.array(origin, dtype=float)
        self.direction = np.array(direction, dtype=float)

        # scale direction to make it visible
        self.length = 10
        self.target = self.origin + self.direction / np.linalg.norm(self.direction) * self.length

        self.annotation_lines = [{'origin': self.origin,
                                  'target': self.target,
                                  'width': 2,
                                  'color': color}]
        self.annotation_points = [{'origin': self.origin,
                                   'radius': 3,
                                   'color': color}]

    def draw_ray(self, surface):
        for line in self.annotation_lines:
            pygame.draw.line(surface,
                             line['color'],
                             line['origin'],
                             line['target'],
                             line['width'])
        for point in self.annotation_points:
            pygame.draw.circle(surface,
                               point['color'],
                               point['origin'].astype(int),
                               point['radius'])
rays = []


def WorldDDA(ray):
    ox, oy = ray.origin
    dx, dy = ray.direction
    dx_norm, dy_norm = dx / np.linalg.norm(ray.direction), dy / np.linalg.norm(ray.direction)

    # Current cell (integer grid coordinates)
    cell_x = int(ox // CELL_SIZE)
    cell_y = int(oy // CELL_SIZE)

    # Step direction (either +1 or -1 in each axis)
    step_x = 1 if dx_norm > 0 else -1
    step_y = 1 if dy_norm > 0 else -1

    # Next vertical boundary (in world coords)
    if dx_norm > 0:
        next_vert_x = (cell_x + 1) * CELL_SIZE
    else:
        next_vert_x = cell_x * CELL_SIZE
    t_max_x = (next_vert_x - ox) / dx_norm if dx_norm != 0 else float("inf")

    # Next horizontal boundary
    if dy_norm > 0:
        next_horiz_y = (cell_y + 1) * CELL_SIZE
    else:
        next_horiz_y = cell_y * CELL_SIZE
    t_max_y = (next_horiz_y - oy) / dy_norm if dy_norm != 0 else float("inf")

    # Distance to cross one full cell in each axis
    t_delta_x = (CELL_SIZE / abs(dx_norm)) if dx_norm != 0 else float("inf")
    t_delta_y = (CELL_SIZE / abs(dy_norm)) if dy_norm != 0 else float("inf")

    # Decide which boundary we hit first
    if t_max_x < t_max_y:
        # Cross vertical boundary
        new_origin = ray.origin + ray.direction / np.linalg.norm(ray.direction) * t_max_x
    else:
        # Cross horizontal boundary
        new_origin = ray.origin + ray.direction / np.linalg.norm(ray.direction) * t_max_y

    # Return a new Ray starting there
    return Ray(new_origin, ray.direction)

def RayIntersectsAABB(ray, aabb):
    """
    ray : Ray object
    aabb: (min_x, min_y, max_x, max_y)
    Returns: (hit, new_ray) 
        hit=True if intersection found, and new_ray starts at the entry point
    """
    ox, oy = ray.origin
    dx, dy = ray.direction
    min_x, min_y, max_x, max_y = aabb

    # Avoid division by zero
    inv_dx = 1.0 / dx if dx != 0 else float("inf")
    inv_dy = 1.0 / dy if dy != 0 else float("inf")

    # Compute t values for x axis
    t1 = (min_x - ox) * inv_dx
    t2 = (max_x - ox) * inv_dx
    tmin_x, tmax_x = min(t1, t2), max(t1, t2)

    # Compute t values for y axis
    t3 = (min_y - oy) * inv_dy
    t4 = (max_y - oy) * inv_dy
    tmin_y, tmax_y = min(t3, t4), max(t3, t4)

    # Overall entry/exit
    tmin = max(tmin_x, tmin_y)
    tmax = min(tmax_x, tmax_y)

    if tmax < 0:
        return False, None  # AABB is behind ray

    if tmin > tmax:
        return False, None  # No intersection

    # Intersection point = entry point
    hit_point = np.array([ox, oy]) + ray.direction / np.linalg.norm(ray.direction) * tmin

    new_ray = Ray(hit_point, ray.direction)
    return True, new_ray


def main():
    global selected_voxel, drag_offset, rotating

    running = True
    show_grid = True

    
    r = Ray((10,10) , (1,0.5))
    rays.append(r)

    for _ in range(4):
        v = Voxel()
        v.color = OBJ_COLORS[len(voxels)%len(OBJ_COLORS)]
        voxels.append(v)

    grid.update(voxels)

    while running:
        for event in pygame.event.get():
            if event.type == pygame.QUIT:
                running = False

            if event.type == pygame.KEYDOWN:
                if event.key == pygame.K_h:
                    v = Voxel()
                    v.color = OBJ_COLORS[len(voxels)%len(OBJ_COLORS)]
                    voxels.append(v)

                if event.key == pygame.K_g:
                    grid.update(voxels)
                    show_grid = True

                if event.key == pygame.K_f:
                    dda_ray = WorldDDA(rays[-1])
                    dda_ray.color = OBJ_COLORS[0]
                    rays.append(dda_ray)

                if event.key == pygame.K_d:
                    origin = rays[-1].origin
                    if int(origin[0])>0 and int(origin[0])< grid.rows and int(origin[1])>0 and int(origin[1])< grid.cols: 
                        voxels_here = grid.cells[int(origin[0])][int(origin[1])]
                        if len(voxels_here)>0:
                            aabb_ray = RayIntersectsAABB(rays[-1], voxels[voxels_here[0]].aabb)
                            aabb_ray.color = OBJ_COLORS[1]
                            rays.append(aabb_ray)

            if event.type == pygame.MOUSEBUTTONDOWN:
                if event.button == 1:
                    for v in reversed(voxels):
                        if v.contains_point(event.pos):
                            selected_voxel = v
                            drag_offset = (event.pos[0] - v.translation[0],
                                           event.pos[1] - v.translation[1])
                            break
                elif event.button == 3:
                    for v in reversed(voxels):
                        if v.contains_point(event.pos):
                            selected_voxel = v
                            rotating = True
                            break

            if event.type == pygame.MOUSEBUTTONUP:
                if event.button in (1, 3):
                    selected_voxel = None
                    rotating = False

            if event.type == pygame.MOUSEMOTION:
                if selected_voxel and not rotating:
                    mx, my = event.pos
                    selected_voxel.translation = np.array(
                        [mx - drag_offset[0], my - drag_offset[1]], dtype=float)
                    selected_voxel.update_matrix()
                elif selected_voxel and rotating:
                    mx, my = event.pos
                    dx = mx - selected_voxel.translation[0]
                    dy = my - selected_voxel.translation[1]
                    selected_voxel.angle = np.arctan2(dy, dx)
                    selected_voxel.update_matrix()

        WIN.fill(BLACK)

        # Draw grid background if enabled
        if show_grid:
            grid.draw(WIN, voxels)

        # Draw voxels
        for v in voxels:
            v.draw(WIN)

        for ry in rays:
            ry.draw_ray(WIN)

        pygame.display.flip()
        clock.tick(60)

    pygame.quit()


if __name__ == "__main__":
    main()
