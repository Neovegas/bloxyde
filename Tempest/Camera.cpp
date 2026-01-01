#include "Camera.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/glm.hpp>

void Camera_Init(CameraState& cam)
{
    cam.position = glm::vec3(8.0f, 8.0f, -18.0f);
    cam.front = glm::vec3(0.0f, 0.0f, 1.0f);
    cam.up = glm::vec3(0.0f, 1.0f, 0.0f);

    cam.yaw = 90.0f;
    cam.pitch = 0.0f;

    cam.firstMouse = true;
    cam.lastX = 0.0;
    cam.lastY = 0.0;
}

void Camera_OnMouseMove(CameraState& cam, double xpos, double ypos, bool menuOpen)
{
    if (menuOpen)
    {
        cam.firstMouse = true;
        return;
    }

    if (cam.firstMouse)
    {
        cam.lastX = xpos;
        cam.lastY = ypos;
        cam.firstMouse = false;
    }

    float xoffset = float(xpos - cam.lastX);
    float yoffset = float(cam.lastY - ypos);

    cam.lastX = xpos;
    cam.lastY = ypos;

    const float sensitivity = 0.1f;
    xoffset *= sensitivity;
    yoffset *= sensitivity;

    cam.yaw += xoffset;
    cam.pitch += yoffset;

    cam.pitch = glm::clamp(cam.pitch, -89.0f, 89.0f);

    glm::vec3 front;
    front.x = cos(glm::radians(cam.yaw)) * cos(glm::radians(cam.pitch));
    front.y = sin(glm::radians(cam.pitch));
    front.z = sin(glm::radians(cam.yaw)) * cos(glm::radians(cam.pitch));

    cam.front = glm::normalize(front);
}

glm::mat4 Camera_GetView(const CameraState& cam)
{
    return glm::lookAt(cam.position, cam.position + cam.front, cam.up);
}
