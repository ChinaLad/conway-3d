#ifndef CAMERA_H
#define CAMERA_H

#pragma once

#include <algorithm>
#include <cmath>

#include "include/glad/gl.h"
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "shader.h"

class Camera {
public:
    // camera attributes
    glm::vec3 position_;
    glm::vec3 orientation_{0.0f, 0.0f, -1.0f};
    glm::vec3 up_{0.0f, 1.0f, 0.0f};
    glm::vec3 right_{1.0f, 0.0f, 0.0f};
    glm::vec3 worldUp_{0.0f, 1.0f, 0.0f};

    // viewport dimensions
    int width_;
    int height_;

    // Euler angles (degrees)
    float yaw_ = -135.0f;
    float pitch_ = -35.26f;

    // movement speed, mouse sensitivity, and zoom (FOV)
    float speed_ = 60.0f;
    float sensitivity_ = 0.1f;
    float fov_ = 45.0f;
    float defaultFov_ = 45.0f;
    float minFov_ = 5.0f;
    float maxFov_ = 90.0f;
    float zoomSensitivity_ = 2.5f;

    // mouse tracking state
    double lastX_ = 0.0;
    double lastY_ = 0.0;
    bool firstMouse_ = true;
    bool cursorCaptured_ = true;

    Camera(const int width, const int height, const glm::vec3 position)
        : position_(position), width_(width), height_(height) {
        updateCameraVectors();
    }

    void setViewportSize(const int width, const int height) {
        if (width > 0 && height > 0) {
            width_ = width;
            height_ = height;
        }
    }

    void setCursorCapture(GLFWwindow *window, const bool captured) {
        cursorCaptured_ = captured;
        firstMouse_ = true;
        glfwSetInputMode(window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        if (glfwRawMouseMotionSupported()) {
            glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, captured ? GLFW_TRUE : GLFW_FALSE);
        }
    }

    bool isCursorCaptured() const {
        return cursorCaptured_;
    }

    void resetMouse() {
        firstMouse_ = true;
    }

    void matrix(
        const float nearPlane,
        const float farPlane,
        const Shader &shader) const {
        const float aspect = (height_ > 0) ? static_cast<float>(width_) / static_cast<float>(height_) : 1.0f;
        const glm::mat4 view = glm::lookAt(position_, position_ + orientation_, up_);
        const glm::mat4 projection = glm::perspective(glm::radians(fov_), aspect, nearPlane, farPlane);

        // inverse matrices for ray marching (2D pixels -> 3D rays)
        const glm::mat4 inverseView = glm::inverse(view);
        const glm::mat4 inverseProj = glm::inverse(projection);

        glUniformMatrix4fv(glGetUniformLocation(shader.id_, "inverseView"), 1, GL_FALSE, glm::value_ptr(inverseView));
        glUniformMatrix4fv(glGetUniformLocation(shader.id_, "inverseProj"), 1, GL_FALSE, glm::value_ptr(inverseProj));

        // camera position for ray origin
        glUniform3f(glGetUniformLocation(shader.id_, "camPos"), position_.x, position_.y, position_.z);
    }

    void processKeyboard(GLFWwindow *window, const float deltaTime) {
        glm::vec3 moveDir(0.0f);

        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
            moveDir += orientation_;
        }
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
            moveDir -= orientation_;
        }
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
            moveDir -= right_;
        }
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
            moveDir += right_;
        }
        if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS) {
            moveDir += worldUp_;
        }
        if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
            glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS) {
            moveDir -= worldUp_;
        }

        if (glm::dot(moveDir, moveDir) > 1e-6f) {
            position_ += glm::normalize(moveDir) * (speed_ * deltaTime);
        }
    }

    void processMouseMovement(const double xpos, const double ypos) {
        if (!cursorCaptured_) {
            return;
        }

        if (firstMouse_) {
            lastX_ = xpos;
            lastY_ = ypos;
            firstMouse_ = false;
            return;
        }

        float xoffset = static_cast<float>(xpos - lastX_);
        float yoffset = static_cast<float>(lastY_ - ypos); // reversed: y-coordinates go from bottom to top

        lastX_ = xpos;
        lastY_ = ypos;

        // scale sensitivity with FOV so looking around stays smooth when zoomed in
        const float effectiveSensitivity = sensitivity_ * (fov_ / defaultFov_);
        xoffset *= effectiveSensitivity;
        yoffset *= effectiveSensitivity;

        yaw_ += xoffset;
        pitch_ = std::clamp(pitch_ + yoffset, -89.0f, 89.0f);

        updateCameraVectors();
    }

    void processMouseScroll(const float yoffset) {
        fov_ = std::clamp(fov_ - yoffset * zoomSensitivity_, minFov_, maxFov_);
    }

private:
    void updateCameraVectors() {
        glm::vec3 front;
        front.x = std::cos(glm::radians(yaw_)) * std::cos(glm::radians(pitch_));
        front.y = std::sin(glm::radians(pitch_));
        front.z = std::sin(glm::radians(yaw_)) * std::cos(glm::radians(pitch_));

        orientation_ = glm::normalize(front);
        right_ = glm::normalize(glm::cross(orientation_, worldUp_));
        up_ = glm::normalize(glm::cross(right_, orientation_));
    }
};
#endif
