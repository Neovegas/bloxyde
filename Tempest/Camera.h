#pragma once
#pragma once
#include <glm/glm.hpp>
#include <GLFW/glfw3.h>

struct CameraState
{
    glm::vec3 position;
    glm::vec3 front;
    glm::vec3 up;

    float yaw;
    float pitch;

    bool firstMouse;
    double lastX;
    double lastY;
};

void Camera_Init(CameraState& cam);
void Camera_OnMouseMove(CameraState& cam, double xpos, double ypos, bool menuOpen);
glm::mat4 Camera_GetView(const CameraState& cam);
