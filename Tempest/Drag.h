#pragma once
#include <glm/glm.hpp>
#include <vector>

struct PickingState;
struct CameraState;
struct VoxelObject;

struct DragState
{
    bool isDragging = false;
};

// Tente de commencer un drag (appelé si clic gauche + pas en edit)
void Drag_Begin(DragState& drag,
    const PickingState& pick,
    const CameraState& cam,
    const std::vector<VoxelObject>& objects);

// Met à jour la position de l'objet sélectionné pendant le drag
bool Drag_Update(DragState& drag,
    int selectedObject,
    const PickingState& pick,
    const CameraState& cam,
    std::vector<VoxelObject>& objects,
    bool menuOpen,
    bool editMode,
    bool leftMouseDown);

// Arrête un drag si nécessaire
void Drag_Cancel(DragState& drag);
