#pragma once
#pragma once
#include <GLFW/glfw3.h>

struct InputState
{
    bool menuOpen = false;
    bool editMode = false;

    bool leftClicked = false;
    bool rightClicked = false;

    bool leftDown = false;
    bool rightDown = false;

    double mouseX = 0.0;
    double mouseY = 0.0;

    int currentMaterial = 1;   // 1..255
};

struct CameraState;

// Initialisation
void Input_Init(InputState& in);

// Scroll / mouse
void Input_OnScroll(InputState& in, double xoffset, double yoffset);
void Input_OnMouseMove(InputState& in, double xpos, double ypos);

// Frame update (mouse buttons)
void Input_UpdateMouseButtons(InputState& in, GLFWwindow* window);

// Gestion du clavier
void Input_ProcessKeyboard(InputState& in, CameraState& cam, GLFWwindow* window, double dt);

// Interactions toggle (menu / edit)
void Input_HandleToggles(InputState& in, int selectedObject);
