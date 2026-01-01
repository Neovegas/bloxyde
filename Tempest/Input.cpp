#include "Input.h"
#include "Camera.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

void Input_Init(InputState& in)
{
    in.menuOpen = false;
    in.editMode = false;
    in.currentMaterial = 1;
}

void Input_OnScroll(InputState& in, double xoffset, double yoffset)
{
    if (!in.editMode) return;

    int step = 0;
    if (yoffset > 0) step = 1;
    else if (yoffset < 0) step = -1;

    if (step != 0)
    {
        int maxMat = 255;
        in.currentMaterial += step;
        if (in.currentMaterial < 1) in.currentMaterial = maxMat;
        if (in.currentMaterial > maxMat) in.currentMaterial = 1;
    }
}

void Input_OnMouseMove(InputState& in, double xpos, double ypos)
{
    in.mouseX = xpos;
    in.mouseY = ypos;
}

void Input_UpdateMouseButtons(InputState& in, GLFWwindow* window)
{
    bool leftNow = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    bool rightNow = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;

    in.leftClicked = (leftNow && !in.leftDown);
    in.rightClicked = (rightNow && !in.rightDown);

    in.leftDown = leftNow;
    in.rightDown = rightNow;
}

void Input_ProcessKeyboard(InputState& in, CameraState& cam, GLFWwindow* window, double dt)
{
    if (in.menuOpen) return;

    const float speed = 8.0f;
    float fdt = float(dt);

    glm::vec3 forward = glm::normalize(cam.front);
    glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0, 1, 0)));

    if (glfwGetKey(window, GLFW_KEY_Z) == GLFW_PRESS)
        cam.position += forward * speed * fdt;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        cam.position -= forward * speed * fdt;
    if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS)
        cam.position -= right * speed * fdt;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        cam.position += right * speed * fdt;

    //if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
    //    glfwSetWindowShouldClose(window, true);
}

// --- Toggling menu M + edition E ---
void Input_HandleToggles(InputState& in, int selectedObject)
{
    static bool prevM = false;
    bool nowM = (glfwGetKey(glfwGetCurrentContext(), GLFW_KEY_M) == GLFW_PRESS);

    if (nowM && !prevM)
    {
        in.menuOpen = !in.menuOpen;

        if (in.menuOpen)
            glfwSetInputMode(glfwGetCurrentContext(), GLFW_CURSOR, GLFW_CURSOR_HIDDEN);
        else
            glfwSetInputMode(glfwGetCurrentContext(), GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    }
    prevM = nowM;

    static bool prevE = false;
    bool nowE = (glfwGetKey(glfwGetCurrentContext(), GLFW_KEY_E) == GLFW_PRESS);

    if (nowE && !prevE)
    {
        if (selectedObject >= 0)
            in.editMode = !in.editMode;
    }
    prevE = nowE;
}
