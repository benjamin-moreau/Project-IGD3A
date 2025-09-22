#include "Camera.h"

#include <glm/ext.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

glm::mat4 Camera::computeViewMatrix() const
{
	glm::mat4 rot = glm::rotate(glm::mat4(1.0), _rotation[0], glm::vec3(1.0, 0.0, 0.0));
	rot = glm::rotate(rot, _rotation[1], glm::vec3(0.0, 1.0, 0.0));
	rot = glm::rotate(rot, _rotation[2], glm::vec3(0.0, 0.0, 1.0));
	const glm::mat4 trn = glm::translate(glm::mat4(1.0), _pos);

	return glm::inverse(rot*trn);
	// return glm::lookAt(_pos, glm::vec3(0, 0, 0), glm::vec3(0, 1, 0));
}

// Returns the projection matrix stemming from the camera intrinsic parameter.
glm::mat4 Camera::computeProjectionMatrix() const
{
	return glm::perspective(glm::radians(_fov), _aspectRatio, _near, _far);
}