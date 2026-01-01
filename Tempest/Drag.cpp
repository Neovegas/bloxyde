#include "Drag.h"
#include "Picking.h"
#include "VoxelObject.h"
#include "Camera.h"

#include <glm/gtc/matrix_transform.hpp>

void Drag_Begin(DragState& drag,
    const PickingState& pick,
    const CameraState& cam,
    const std::vector<VoxelObject>& objects)
{
    if (pick.hitObject < 0 || pick.hitObject >= (int)objects.size())
        return;

    drag.isDragging = true;
}

bool Drag_Update(DragState& drag,
    int selectedObject,
    const PickingState& pick,
    const CameraState& cam,
    std::vector<VoxelObject>& objects,
    bool menuOpen,
    bool editMode,
    bool leftMouseDown)
{
    if (!drag.isDragging)
        return false;

    // Drag doit s’annuler si ces conditions sont rencontrées
    if (menuOpen || editMode || !leftMouseDown ||
        selectedObject < 0 || selectedObject >= (int)objects.size())
    {
        drag.isDragging = false;
        return false;
    }

    // Déplacement
    glm::vec3 rd = glm::normalize(cam.front);
    glm::vec3 targetHitPos = cam.position + rd * pick.dragDistance;

    glm::vec3 newOrigin = targetHitPos - pick.dragHitOffset;

    VoxelObject& obj = objects[selectedObject];
    obj.model[3] = glm::vec4(newOrigin, 1.0f);
    obj.invModel = glm::inverse(obj.model);

    return true; // objet déplacé => worldGrid & matrices doivent être rebuild
}

void Drag_Cancel(DragState& drag)
{
    drag.isDragging = false;
}
