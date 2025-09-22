// ----------------------------------------------------------------------------
// main.cpp
//
//  Created on: 13 Dec 2020
//      Author: Kiwon Um
//        Mail: kiwon.um@telecom-paris.fr
//
// Description: Practical - Position Based Dynamics solver (DO NOT distribute!)
//
// Copyright 2020-2023 Kiwon Um
//
// The copyright to the computer program(s) herein is the property of Kiwon Um,
// Telecom Paris, France. The program(s) may be used and/or copied only with
// the written permission of Kiwon Um or in accordance with the terms and
// conditions stipulated in the agreement/contract under which the program(s)
// have been supplied.
// ----------------------------------------------------------------------------

#define _USE_MATH_DEFINES

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/ext.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdlib>
#include <cstdio>
#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <ios>
#include <vector>
#include <string>
#include <cmath>
#include <memory>
#include <algorithm>
#include <exception>

// #include "Error.h" // OpenGL 4.3 or later
#include "Camera.h"
#include "Renderer.h"

// Renderer
Renderer renderer;

// window parameters
GLFWwindow* g_window = nullptr;
int g_windowWidth = 1024;
int g_windowHeight = 768;
GLint g_polygonMode = GL_FILL;

// pointer to the current camera model
std::shared_ptr<Camera> g_cam;

// camera control variables
float g_meshScale = 1.0; // to update based on the mesh size, so that navigation runs at scale
bool g_rotatingP = false;
bool g_panningP = false;
bool g_zoomingP = false;
double g_baseX = 0.0, g_baseY = 0.0;
glm::vec3 g_baseTrans(0.0);
glm::vec3 g_baseRot(0.0);

// timer
float g_appTimer = 0.0;
float g_appTimerLastClockTime;
bool g_appTimerStoppedP = true;

// textures
unsigned int g_availableTextureSlot = 0;

GLuint g_albedoTex;
unsigned int g_albedoTexOnGPU;

GLuint g_normalTex;
unsigned int g_normalTexOnGPU;

void printHelp()
{
    std::cout <<
        "> Help:" << std::endl <<
        "    Mouse commands:" << std::endl <<
        "    * Left button: rotate camera" << std::endl <<
        "    * Middle button: zoom" << std::endl <<
        "    * Right button: pan camera" << std::endl <<
        "    Keyboard commands:" << std::endl <<
        "    * H: print this help" << std::endl <<
        "    * P: toggle simulation" << std::endl <<
        "    * R: reset simulation" << std::endl <<
        "    * S: save a screenshot" << std::endl <<
        "    * W: toggle wireframe/surface rendering" << std::endl <<
        "    * ESC: quit the program" << std::endl;
}

void clear()
{
    std::cerr << "> [Clearing resources]" << std::endl;
    g_cam.reset();
    glfwDestroyWindow(g_window);
    glfwTerminate();
}

void exitOnFailure()
{
    clear();
    std::cerr << "> [Exit]" << std::endl;
    std::exit(EXIT_FAILURE);
}

// Executed each time the window is resized. Adjust the aspect ratio and the rendering viewport to the current window.
void windowSizeCallback(GLFWwindow* window, int width, int height)
{
    g_windowWidth = width;
    g_windowHeight = height;
    g_cam->setAspectRatio(static_cast<float>(width) / static_cast<float>(height));
    
    renderer.setWindowSize(width, height);
}

// Executed each time a key is entered.
void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    if (action == GLFW_PRESS && key == GLFW_KEY_H)
        printHelp();
    else if (action == GLFW_PRESS && key == GLFW_KEY_P)
        g_appTimerStoppedP = !g_appTimerStoppedP;
    else if (action == GLFW_PRESS && key == GLFW_KEY_D)
        renderer.toogleDebug();
    else if (action == GLFW_PRESS && key == GLFW_KEY_N)
        renderer.toogleNormals();
    else if (action == GLFW_PRESS && key == GLFW_KEY_ESCAPE)
        glfwSetWindowShouldClose(window, true); // Closes the application if the escape key is pressed
}

// Called each time the mouse cursor moves
void cursorPosCallback(GLFWwindow* window, double xpos, double ypos)
{
    int width;
    int height;

    glfwGetWindowSize(window, &width, &height);

    const float normalizer = static_cast<float>((width + height) / 2);
    const float dx = static_cast<float>((g_baseX - xpos) / normalizer);
    const float dy = static_cast<float>((ypos - g_baseY) / normalizer);
    if (g_rotatingP)
    {
        const glm::vec3 dRot(-dy * M_PI, dx * M_PI, 0.0);
        g_cam->setRotation(g_baseRot + dRot);
    }
    else if (g_panningP)
        g_cam->setPosition(g_baseTrans + g_meshScale * glm::vec3(dx, dy, 0.0));
    else if (g_zoomingP)
        g_cam->setPosition(g_baseTrans + g_meshScale * glm::vec3(0.0, 0.0, dy));
}

// Called each time a mouse button is pressed
void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods)
{
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS)
    {
        if (!g_rotatingP)
        {
            g_rotatingP = true;
            glfwGetCursorPos(window, &g_baseX, &g_baseY);
            g_baseRot = g_cam->getRotation();
        }
    }
    else if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_RELEASE)
        g_rotatingP = false;
    else if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_PRESS)
    {
        if (!g_panningP)
        {
            g_panningP = true;
            glfwGetCursorPos(window, &g_baseX, &g_baseY);
            g_baseTrans = g_cam->getPosition();
        }
    }
    else if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_RELEASE)
        g_panningP = false;
    else if (button == GLFW_MOUSE_BUTTON_MIDDLE && action == GLFW_PRESS)
    {
        if (!g_zoomingP)
        {
            g_zoomingP = true;
            glfwGetCursorPos(window, &g_baseX, &g_baseY);
            g_baseTrans = g_cam->getPosition();
        }
    }
    else if (button == GLFW_MOUSE_BUTTON_MIDDLE && action == GLFW_RELEASE)
        g_zoomingP = false;
}

void initGLFW()
{
    // Initialize GLFW, the library responsible for window management
    if (!glfwInit())
    {
        std::cerr << "ERROR: Failed to init GLFW" << std::endl;
        std::exit(EXIT_FAILURE);
    }

    // Before creating the window, set some option flags
#ifdef SUPPORT_OPENGL_45
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
#else
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
#endif
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_RESIZABLE, GL_TRUE);

    // Create the window
    g_window = glfwCreateWindow(g_windowWidth, g_windowHeight, "Practical - PBD", nullptr, nullptr);
    if (!g_window)
    {
        std::cerr << "ERROR: Failed to open window" << std::endl;
        glfwTerminate();
        std::exit(EXIT_FAILURE);
    }

    // Load the OpenGL context in the GLFW window using GLAD OpenGL wrangler
    glfwMakeContextCurrent(g_window);

    // not mandatory for all, but MacOS X
    glfwGetFramebufferSize(g_window, &g_windowWidth, &g_windowHeight);

    // Connect the callbacks for interactive control
    glfwSetWindowSizeCallback(g_window, windowSizeCallback);
    glfwSetKeyCallback(g_window, keyCallback);
    glfwSetCursorPosCallback(g_window, cursorPosCallback);
    glfwSetMouseButtonCallback(g_window, mouseButtonCallback);
}

void initCamera()
{
    // Init camera
    int width, height;
    glfwGetWindowSize(g_window, &width, &height);
    g_cam = std::make_shared<Camera>();
    g_cam->setAspectRatio(static_cast<float>(width) / static_cast<float>(height));

    // Adjust the camera to the mesh
    g_cam->setPosition(glm::vec3(0.0, 0.0, 3.0 * g_meshScale));
    g_cam->setRotation(glm::vec3(0., 0., 0.));
    g_cam->setNear(g_meshScale / 100.f);
    g_cam->setFar(6.0 * g_meshScale);
}

int main(int argc, char** argv)
{
    initGLFW();                   // Windowing system
    initCamera();                 // Camera

    if (!renderer.init())
        exitOnFailure();
    renderer.setCamera(g_cam);
    renderer.setWindowSize(g_windowWidth, g_windowHeight);

    while (!glfwWindowShouldClose(g_window))
    {
        renderer.render();
        glfwSwapBuffers(g_window);
        glfwPollEvents();
    }

    renderer.clear();
    clear();
    std::cout << " > Quit" << std::endl;
    return EXIT_SUCCESS;
}
