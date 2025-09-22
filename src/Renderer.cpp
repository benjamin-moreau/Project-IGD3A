#include "Renderer.h"

#include <iostream>
#include <cmath>
#include <algorithm>
#include <random>
#include <chrono>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/gtx/string_cast.hpp>

#include "ShaderProgram.h"

#define MAX_NUM_PARTICLES 500

Renderer::Renderer()
{
    std::mt19937_64 rng;
    // initialize the random number generator with time-dependent seed
    uint64_t timeSeed = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    std::seed_seq ss{ uint32_t(timeSeed & 0xffffffff), uint32_t(timeSeed >> 32) };
    rng.seed(ss);
    // initialize a uniform distribution between -1 and 1
    std::uniform_real_distribution<double> unif(-1.0, 1.0);

    const int halfNbPoints = 5;
    const int deepNbPoints = 3;
    const float spacing = 0.04f;
    const float randomShift = 0.005f;
    for (int i = -halfNbPoints; i <= halfNbPoints; i++)
    {
        for (int j = -halfNbPoints; j <= halfNbPoints; j++)
        {
            for (int k = 0; k < deepNbPoints; k++)
            m_points.push_back(glm::vec4(i * spacing + randomShift * unif(rng), j * spacing + randomShift * unif(rng), k * spacing + randomShift * unif(rng), 0.f));
        }
    }

    m_points.push_back(glm::vec4(0.0f, 0.0f, 0.3f, 0.0f));
    m_points.push_back(glm::vec4(-0.004f, 0.012f, 0.327f, 0.0f));
    m_points.push_back(glm::vec4(0.014f, -0.024f, 0.312f, 0.0f));

    m_points.push_back(glm::vec4(0.07f, -0.07f, 0.26f, 0.0f));
    m_points.push_back(glm::vec4(0.08f, -0.07f, 0.28f, 0.0f));

    m_points_nb = m_points.size();

    light.position = glm::vec3(0.2f, 1.f, 0.8f);
    light.color = glm::vec3(1.f, 0.95f, 0.8f);
    light.intensity = 2.f;

    material.albedo = glm::vec3(0.1f, 0.6f, 1.0f);
    material.kd = 0.5f;
    material.ks = 0.5f;
    material.shininess = 64.f;
}

void Renderer::setWindowSize(int x, int y)
{
    m_windowWidth = x;
    m_windowHeight = y;
    glViewport(0, 0, x, y);

    glBindFramebuffer(GL_FRAMEBUFFER, m_depthFrameBuffer);
    glBindTexture(GL_TEXTURE_2D, m_depthTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, m_windowWidth, m_windowHeight, 0, GL_RED, GL_FLOAT, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);

    glBindRenderbuffer(GL_RENDERBUFFER, m_depthDepthRenderBuffer);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT, m_windowWidth, m_windowHeight);
}

void Renderer::toogleDebug()
{
    m_debugFlag = !m_debugFlag;
}
void Renderer::toogleNormals()
{
    m_normalsFlag = (m_normalsFlag + 1) % 4;
}

bool Renderer::init()
{
    if (!initOpenGL())
        return false;
    if (!setupForParticles())
        return false;
    if (!setupForDepthTexture())
        return false;
    if (!setupForScreenQuad())
        return false;
    if (!generateSplattingTexture())
        return false;
    if (!setupLightAndMaterial())
        return false;

    return true;
}

bool Renderer::initOpenGL()
{
    // Load extensions for modern OpenGL
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        outputCriticalError("[Failed to initialize OpenGL context]");
        return false;
    }

#ifdef SUPPORT_OPENGL_45
    // supported from OpenGL 4.3
    glEnable(GL_DEBUG_OUTPUT);    // Modern error callback functionality
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS); // For recovering the line where the error occurs, set a debugger breakpoint in DebugMessageCallback
    glDebugMessageCallback(debugMessageCallback, 0); // Specifies the function to call when an error message is generated.
#endif

    glCullFace(GL_BACK); // Specifies the faces to cull (here the ones pointing away from the camera)
    glEnable(GL_CULL_FACE); // Enables face culling (based on the orientation defined by the CW/CCW enumeration).
    glDepthFunc(GL_LESS);   // Specify the depth test for the z-buffer
    glEnable(GL_DEPTH_TEST);      // Enable the z-buffer test in the rasterization
    glViewport(0, 0, m_windowWidth, m_windowHeight);
    glClearColor(1.0f, 1.0f, 1.0f, 1.0f); // specify the background color, used any time the framebuffer is cleared

    // Loads and compile the programmable shader pipeline

    try
    {
        m_DepthTextureShader = ShaderProgram::genBasicShaderProgram("../src/shaders/depthVertex.glsl", "../src/shaders/depthFragment.glsl");
        ShaderProgram::stop();
    }
    catch (std::exception& e)
    {
        outputCriticalError(std::string("[Error loading shader program]") + e.what());
        return false;
    }
    try
    {
        m_RaycastingShader = ShaderProgram::genBasicShaderProgram("../src/shaders/raycastingVertex.glsl", "../src/shaders/raycastingFragment.glsl");
        ShaderProgram::stop();
    }
    catch (std::exception& e)
    {
        outputCriticalError(std::string("[Error loading shader program]") + e.what());
        return false;
    }
    try
    {
        m_DebugQuadShader = ShaderProgram::genBasicShaderProgram("../src/shaders/debugQuadVertex.glsl", "../src/shaders/debugQuadFragment.glsl");
        ShaderProgram::stop();
    }
    catch (std::exception& e)
    {
        outputCriticalError(std::string("[Error loading shader program]") + e.what());
        return false;
    }
    
    return true;
}

void Renderer::outputCriticalError(const std::string& message) const
{
    std::cerr << "> [Critical error]" << message << std::endl;
}

bool Renderer::setupForParticles()
{
    // Generate a GPU buffer to store the positions of the vertices
    size_t vertexBufferSize = sizeof(glm::vec4) * m_points.size();
    GLuint particlesPosVBO = 0;
    glGenBuffers(1, &particlesPosVBO);
    glBindBuffer(GL_ARRAY_BUFFER, particlesPosVBO);
    glBufferData(GL_ARRAY_BUFFER, vertexBufferSize, m_points.data(), GL_DYNAMIC_DRAW);

    // Create a single handle that joins together attributes (vertex positions only for now)
    glGenVertexArrays(1, &m_particlesVAO);
    glBindVertexArray(m_particlesVAO);

    glEnableVertexAttribArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, particlesPosVBO);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), 0);

    glBindVertexArray(0); // Desactive the VAO just created. Will be activated at rendering time.


    glGenBuffers(1, &m_particlesPosUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_particlesPosUBO);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(unsigned int) + MAX_NUM_PARTICLES * sizeof(glm::vec4), nullptr, GL_STATIC_DRAW);
    m_RaycastingShader->setBlockBinding("particlesBlock", 1);
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, m_particlesPosUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    return true;
}

bool Renderer::setupForDepthTexture()
{
    // The framebuffer, which regroups 0, 1, or more textures, and 0 or 1 depth buffer.
    glGenFramebuffers(1, &m_depthFrameBuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, m_depthFrameBuffer);

    // Depth texture. Slower than a depth buffer, but you can sample it later in your shader
    glGenTextures(1, &m_depthTexture);
    glBindTexture(GL_TEXTURE_2D, m_depthTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, m_windowWidth, m_windowHeight, 0, GL_RED, GL_FLOAT, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);

    // The depth buffer
    glGenRenderbuffers(1, &m_depthDepthRenderBuffer);
    glBindRenderbuffer(GL_RENDERBUFFER, m_depthDepthRenderBuffer);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT, m_windowWidth, m_windowHeight);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_depthDepthRenderBuffer);

    glFramebufferTexture(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, m_depthTexture, 0);

    // Set the list of draw buffers.
    GLenum DrawBuffers[1] = { GL_COLOR_ATTACHMENT0 };
    glDrawBuffers(1, DrawBuffers); // "1" is the size of DrawBuffers

    // Always check that our framebuffer is ok
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        return false;

    return true;
}

bool Renderer::setupForScreenQuad()
{
    static const GLfloat g_quad_vertex_buffer_data[] =
    {
        -1.0f, -1.0f, 0.0f,
        1.0f, -1.0f, 0.0f,
        -1.0f,  1.0f, 0.0f,
        -1.0f,  1.0f, 0.0f,
        1.0f, -1.0f, 0.0f,
        1.0f,  1.0f, 0.0f,
    };

    GLuint screenQuadVBO = 0;
    glGenBuffers(1, &screenQuadVBO);
    glBindBuffer(GL_ARRAY_BUFFER, screenQuadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(g_quad_vertex_buffer_data), g_quad_vertex_buffer_data, GL_STATIC_DRAW);

    // The fullscreen quad's VAO
    glGenVertexArrays(1, &m_screenQuadVAO);
    glBindVertexArray(m_screenQuadVAO);

    glEnableVertexAttribArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, screenQuadVBO);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(GLfloat), 0);

    return true;
}

bool Renderer::generateSplattingTexture()
{
    // Specify the dimensions of your image
    const int size = 128;

    // Create an array to hold your image data
    unsigned char imageData[size * size]; // Assuming greyscale format (1 channel)

    // Fill the imageData array with greyscale values
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            // Calculate the index into the imageData array
            int index = y * size + x;

            float distToCenter = std::sqrt(std::pow(size / 2.f - x, 2.f) + std::pow(size / 2 - y, 2.f));
            int value = 0;

            if (distToCenter <= (float)size / 2.f)
            {
                float cos = distToCenter / ((float)size / 2.f);
                value = glm::clamp(1 + (int)(254 * (1.f - std::pow(cos, 2.f))), 1, 255);
            }

            // Assign greyscale value
            imageData[index] = static_cast<unsigned char>(value);
        }
    }

    // Create and bind the texture
    glGenTextures(1, &m_splattingTexture);
    glBindTexture(GL_TEXTURE_2D, m_splattingTexture);

    // Set texture parameters
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Load the manually created image data into the texture
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, size, size, 0, GL_RED, GL_UNSIGNED_BYTE, imageData);

    // Unbind the texture
    glBindTexture(GL_TEXTURE_2D, 0);

    return true;
}

bool Renderer::setupLightAndMaterial()
{
    m_RaycastingShader->use();

    m_RaycastingShader->set("lightSource.position", light.position);
    m_RaycastingShader->set("lightSource.color", light.color);
    m_RaycastingShader->set("lightSource.intensity", light.intensity);

    m_RaycastingShader->set("material.albedo", material.albedo);
    m_RaycastingShader->set("material.kd", material.kd);
    m_RaycastingShader->set("material.ks", material.ks);
    m_RaycastingShader->set("material.shininess", material.shininess);

    ShaderProgram::stop();

    return true;
}

void Renderer::render()
{
    // ****** Rendering the depth texture ******
    m_DepthTextureShader->use();
    m_DepthTextureShader->set("modelview", m_camera->computeViewMatrix());
    m_DepthTextureShader->set("projection", m_camera->computeProjectionMatrix());
    m_DepthTextureShader->set("near", m_camera->getNear());
    m_DepthTextureShader->set("far", m_camera->getFar());
    m_DepthTextureShader->set("screenSize", glm::vec2(m_windowWidth, m_windowHeight));
    m_DepthTextureShader->set("spriteSize", m_pointRadius * 2.f);

    m_DepthTextureShader->set("splattingTexture", 0);
    m_DepthTextureShader->set("particleRadius", m_pointRadius);

    glBindFramebuffer(GL_FRAMEBUFFER, m_depthFrameBuffer); // Render to our framebuffer
    glEnable(GL_DEPTH_TEST);
    glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_splattingTexture);

    glBindVertexArray(m_particlesVAO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_particlesPosUBO);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glDrawArrays(GL_POINTS, 0, (GLint)m_points.size());         //draw the points

    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    if (!m_debugFlag)
    {
        // ****** Rendering the ray tracing onto the quad ******
        m_RaycastingShader->use();
        m_RaycastingShader->set("viewMatrixInv", glm::inverse(m_camera->computeViewMatrix()));
        m_RaycastingShader->set("aspectRatio", m_camera->getAspectRatio());
        m_RaycastingShader->set("w", 2.f * float(tan(glm::radians(m_camera->getFov() / 2.0))));
        m_RaycastingShader->set("near", m_camera->getNear());
        m_RaycastingShader->set("far", m_camera->getFar());

        m_RaycastingShader->set("particleRadius", m_pointRadius);

        m_RaycastingShader->set("eyeZTexture", 0);

        m_RaycastingShader->set("normalsFlag", m_normalsFlag);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDisable(GL_DEPTH_TEST);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_depthTexture);

        glBindBuffer(GL_UNIFORM_BUFFER, m_particlesPosUBO);
        m_points_nb = m_points.size();
        glBufferSubData(GL_UNIFORM_BUFFER, 0, m_points_nb * sizeof(glm::vec4), m_points.data());
        glBufferSubData(GL_UNIFORM_BUFFER, MAX_NUM_PARTICLES * sizeof(glm::vec4), sizeof(unsigned int), &m_points_nb);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);

        glBindVertexArray(m_screenQuadVAO);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    else
    {
        // ****** Rendering the debug quad texture ******
        m_DebugQuadShader->use();
        m_DebugQuadShader->set("renderedTexture", 0);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDisable(GL_DEPTH_TEST);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_depthTexture);
        glBindVertexArray(m_screenQuadVAO);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
}

void Renderer::clear()
{
    m_points.clear();

    if (m_particlesVAO)
    {
        glDeleteVertexArrays(1, &m_particlesVAO);
        m_particlesVAO = 0;
    }
    if (m_screenQuadVAO)
    {
        glDeleteVertexArrays(1, &m_screenQuadVAO);
        m_screenQuadVAO = 0;
    }

    if (m_particlesPosUBO)
    {
        glDeleteBuffers(1, &m_particlesPosUBO);
        m_particlesPosUBO = 0;
    }
    if (m_depthFrameBuffer)
    {
        glDeleteBuffers(1, &m_depthFrameBuffer);
        m_depthFrameBuffer = 0;
    }
    if (m_depthDepthRenderBuffer)
    {
        glDeleteBuffers(1, &m_depthDepthRenderBuffer);
        m_depthDepthRenderBuffer = 0;
    }

    if (m_depthTexture)
    {
        glDeleteTextures(1, &m_depthTexture);
        m_depthTexture = 0;
    }
    if (m_splattingTexture)
    {
        glDeleteTextures(1, &m_splattingTexture);
        m_splattingTexture = 0;
    }
}