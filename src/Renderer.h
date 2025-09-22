#pragma once

#include <string>
#include <vector>
#include <memory>

#include <glm/glm.hpp>

#include "Camera.h"
#include "ShaderProgram.h"

struct LightSource
{
	glm::vec3 position;
	glm::vec3 color;
	float intensity;
};

struct Material
{
	glm::vec3 albedo;
	float shininess;
	float ks;
	float kd;
};

class Renderer
{

public:

	Renderer();
	bool init();
	void render();
	void setCamera(std::shared_ptr<Camera> camera) { m_camera = camera; }
	void setWindowSize(int x, int y);
	void toogleDebug();
	void toogleNormals();
	void clear();

private:

	int m_windowWidth = 1024;
	int m_windowHeight = 768;

	const float m_pointRadius = 0.05f;

	std::vector<glm::vec4> m_points;
	std::shared_ptr<Camera> m_camera;
	unsigned int m_points_nb = 0;

	Material material;
	LightSource light;

	GLuint m_particlesVAO = 0;
	GLuint m_screenQuadVAO = 0;

	std::shared_ptr<ShaderProgram> m_DepthTextureShader;
	std::shared_ptr<ShaderProgram> m_RaycastingShader;
	std::shared_ptr<ShaderProgram> m_DebugQuadShader;

	GLuint m_particlesPosUBO = 0;
	GLuint m_depthFrameBuffer = 0;
	GLuint m_depthDepthRenderBuffer = 0;
	GLuint m_depthTexture = 0;

	GLuint m_depthTextureSize = 1024;

	GLuint m_splattingTexture = 0;

	bool m_debugFlag = false;
	int m_normalsFlag = 0;

	bool initOpenGL();
	bool setupForParticles();
	bool setupForDepthTexture();
	bool setupForScreenQuad();
	bool generateSplattingTexture();
	bool setupLightAndMaterial();
	void outputCriticalError(const std::string& message) const;
};