#include <fstream>

#include <iostream>
#include <string>
#include <sstream>
#include <algorithm>
#include <cstring>
#include <vector>
#include "include/glad/gl.h"
#include <GLFW/glfw3.h>

#include "vao.h"
#include "shader.h"
#include "texture3d.h"
#include "camera.h"
#include <random>

int SCREEN_WIDTH = 960, SCREEN_HEIGHT = 960;
int GRID_WIDTH = 256, GRID_HEIGHT = 256, GRID_DEPTH = 256;

// E 13-26, F 14-19, spawn 50%
uint32_t surviveMask13_26 = 0x07ffe000;
uint32_t birthMask14_19 = 0x000fc000;

// E 5-7, F 4-4, spawn
uint32_t surviveMask5_7 = 0x000000e0; // environment E
uint32_t birthMask6 = 0x00000040; // fertility F

// E 4-5, F 5-5
uint32_t surviveMask5 = 0x00000030; // environment E
uint32_t birthMask7 = 0x00000020; // fertility F

uint32_t SURVIVE = surviveMask13_26;
uint32_t BIRTH = birthMask14_19;

float PROBABILITY = 0.5f;

struct AppState {
    Camera* camera = nullptr;
    bool paused = false;
    bool titleDirty = false;
};

void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    glViewport(0, 0, width, height);
    if (auto* state = static_cast<AppState*>(glfwGetWindowUserPointer(window)); state && state->camera) {
        state->camera->setViewportSize(width, height);
    }
}

void cursor_pos_callback(GLFWwindow* window, double xpos, double ypos) {
    if (auto* state = static_cast<AppState*>(glfwGetWindowUserPointer(window)); state && state->camera) {
        state->camera->processMouseMovement(xpos, ypos);
    }
}

void scroll_callback(GLFWwindow* window, double /*xoffset*/, double yoffset) {
    if (auto* state = static_cast<AppState*>(glfwGetWindowUserPointer(window)); state && state->camera) {
        state->camera->processMouseScroll(static_cast<float>(yoffset));
    }
}

void mouse_button_callback(GLFWwindow* window, int button, int action, int /*mods*/) {
    auto* state = static_cast<AppState*>(glfwGetWindowUserPointer(window));
    if (!state || !state->camera) return;

    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS && !state->camera->isCursorCaptured()) {
        state->camera->setCursorCapture(window, true);
    }
}

void window_focus_callback(GLFWwindow* window, int /*focused*/) {
    if (auto* state = static_cast<AppState*>(glfwGetWindowUserPointer(window)); state && state->camera) {
        state->camera->resetMouse();
    }
}

void key_callback(GLFWwindow* window, int key, int /*scancode*/, int action, int /*mods*/) {
    if (action != GLFW_PRESS) return;

    auto* state = static_cast<AppState*>(glfwGetWindowUserPointer(window));
    if (key == GLFW_KEY_ESCAPE) {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    } else if (key == GLFW_KEY_P && state) {
        state->paused = !state->paused;
        state->titleDirty = true;
    } else if (key == GLFW_KEY_TAB && state && state->camera) {
        state->camera->setCursorCapture(window, !state->camera->isCursorCaptured());
    }
}

void seedGrid3D(GLuint textureID, int packedWidth, int packedHeight, int packedDepth, float p) {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::bernoulli_distribution seed(p);

    size_t totalWords = static_cast<size_t>(packedWidth) * packedHeight * packedDepth;
    std::vector<uint32_t> initialData(totalWords, 0u);

    for (size_t i = 0; i < totalWords; i++) {
        uint32_t word = 0u;
        for (uint32_t bit = 0; bit < 32u; bit++) {
            if (seed(gen)) {
                word |= (1u << bit);
            }
        }
        initialData[i] = word;
    }

    glBindTexture(GL_TEXTURE_3D, textureID);
    glTexSubImage3D(GL_TEXTURE_3D, 0,
        0, 0, 0,
        packedWidth, packedHeight, packedDepth,
        GL_RED_INTEGER, GL_UNSIGNED_INT, initialData.data());
    glBindTexture(GL_TEXTURE_3D, 0);
}

uint32_t parseMask(const char* ruleStr) {
    if (!ruleStr) return 0;

    std::string str(ruleStr);

    str.erase(std::remove(str.begin(), str.end(), ' '), str.end());

    uint32_t mask = 0;
    std::stringstream ss(str);
    std::string token;

    try {
        while (std::getline(ss, token, ',')) {
            if (token.empty()) continue;

            size_t dashPos = token.find('-');
            if (dashPos != std::string::npos) {
                // rabge case
                int start = std::stoi(token.substr(0, dashPos));
                int end   = std::stoi(token.substr(dashPos + 1));

                // ensure we don't exceed the 27-bit limit or go backwards
                for (int i = start; i <= end; ++i) {
                    if (i >= 0 && i < 27) {
                        mask |= (1u << i); // set i-th bit to 1
                    }
                }
            } else {
                // single number case
                int val = std::stoi(token);
                if (val >= 0 && val < 32) {
                    mask |= (1u << val);
                }
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "WARNING: Malformed rule string '" << ruleStr << "'. Error: " << e.what() << std::endl;
    }

    return mask;
}

int main(const int argc, char* argv[]) {
    // receive arguments
    for (int i = 1; i < argc; i++) {
        if (argc == 2 && (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0)) {
            std::cout << R"(Conway-3D: GPU-Accelerated Cellular Automata Simulator

A high-performance 3D Game of LIfe engine. Uses OpenGL compute shaders
to simulate the grid and raymarching for real-time volumetric rendering.

USAGE:
    conway-3d [OPTIONS]

OPTIONS:
    -h, --help              Show this help message and exit.
    -d, --dim <W> <H> <D>   Set the grid dimensions (Width, Height, Depth).
                            For optimal GPU performance, use powers of 2.
                            (Default: 256 x 256 x 256)
    -s, --survival <RULES>  Neighbor counts required for a cell to survive.
                            Format: numbers and ranges (e.g., "4", "2-5, 7").
    -b, --birth <RULES>     Neighbor counts required for a dead cell to spawn.
                            Format: numbers and ranges (e.g., "5", "4-5")
    -p, -prob <FLOAT>       Initial random spawn probability (0.0 to 1.0).
                            (Default: 0.5)

EXAMPLES:
    conway-3d -d 512 512 512 -p 0.3
    conway-3d -s "4-5" -b "5" -p 0.1

CONTROLS:
    Mouse           Look around
    W / A / S / D   Move forward / left / backward / right
    Space / Shift   Fly up / down
    Scroll Wheel    Zoom in / out
    P               Pause / resume simulation
    Tab             Toggle mouse capture
    Esc             Quit
)" << std::endl;
            return 0;
        }
        if (argc - i >= 4 && (std::strcmp(argv[i], "--dim") == 0 || std::strcmp(argv[i], "-d") == 0)) {
            GRID_WIDTH = atoi(argv[++i]);
            GRID_HEIGHT = atoi(argv[++i]);
            GRID_DEPTH = atoi(argv[++i]);
        }
        if (argc - i >= 2 && (std::strcmp(argv[i], "--survival") == 0 || std::strcmp(argv[i], "-s") == 0)) {
            SURVIVE = parseMask(argv[++i]);
        }
        if (argc - i >= 2 && (std::strcmp(argv[i], "--birth") == 0 || std::strcmp(argv[i], "-b") == 0)) {
            BIRTH = parseMask(argv[++i]);
        }
        if (argc - i >= 2 && (std::strcmp(argv[i], "--prob") == 0 || std::strcmp(argv[i], "-p") == 0)) {
            PROBABILITY = atof(argv[++i]);
        }
    }

    glfwInit(); // initialize GLFW
    glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_NATIVE_CONTEXT_API);
    // specify which OpenGL version to use
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4); // version 4.x
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5); // version x.5
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE); // core profile

    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    GLFWwindow* window = glfwCreateWindow(
        SCREEN_WIDTH, // width
        SCREEN_HEIGHT, // height
        "Conway-3D", // window title
        nullptr, // monitor for fullscreen mode, or nullptr for windowed mode
        nullptr // window whose context to share resources with
    );
    std::cout << "Window Created" << std::endl;

    if (window == nullptr) {
        // window creation failed
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    std::cout << "Window is current context" << std::endl;
    glfwSwapInterval(0);

    std::cout << "Loading Glad..." << std::endl;
    // load glad and check for errors
    if (!gladLoadGL(glfwGetProcAddress)) {
        std::cerr << "CRITICAL: GLAD Loading Failed!" << std::endl;
        return -1;
    }
    std::cout << "Glad successfully loaded" << std::endl;

    int fbWidth = SCREEN_WIDTH, fbHeight = SCREEN_HEIGHT;
    glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
    glViewport(
        0, 0, // bottom left corner of the render window
        fbWidth, fbHeight // width & height of the render window
    );

    glDisable(GL_DEPTH_TEST);

    // load, compile, and activate shaders
    std::cout << "Loading shaders..." << std::endl;
    RenderShader renderShader("../resources/shaders/fullscreen.vert", "../resources/shaders/raymarch.frag");
    ComputeShader computeShader("../resources/shaders/simulation_2.comp");
    std::cout << "Shaders successfully loaded." << std::endl;

    // create & bind VAO
    VAO emptyVAO;
    emptyVAO.bind();

    // Ensure dimensions are valid for 4x4x2 bit-packing
    auto alignUp = [](int value, int alignment) {
        value = std::max(value, alignment);
        return ((value + alignment - 1) / alignment) * alignment;
    };
    const int alignedW = alignUp(GRID_WIDTH, 4);
    const int alignedH = alignUp(GRID_HEIGHT, 4);
    const int alignedD = alignUp(GRID_DEPTH, 2);
    if (alignedW != GRID_WIDTH || alignedH != GRID_HEIGHT || alignedD != GRID_DEPTH) {
        std::cout << "Adjusted grid dimensions to " << alignedW << " x " << alignedH << " x " << alignedD
                  << " to align with 4x4x2 bit-packing." << std::endl;
        GRID_WIDTH = alignedW;
        GRID_HEIGHT = alignedH;
        GRID_DEPTH = alignedD;
    }

    const int packedWidth = GRID_WIDTH / 4;
    const int packedHeight = GRID_HEIGHT / 4;
    const int packedDepth = GRID_DEPTH / 2;

    // textures
    std::cout << "Loading textures..." << std::endl;

    // create 2 bit-packed 3D textures (4x4x2 cells per uint32), so one is the
    // current grid state and we calculate the next grid state on the other
    Texture3D textureA(packedWidth, packedHeight, packedDepth);
    Texture3D textureB(packedWidth, packedHeight, packedDepth);
    std::cout << "Textures successfully loaded (" << packedWidth << "x" << packedHeight << "x" << packedDepth
              << " packed uint32 bricks, "
              << (static_cast<double>(packedWidth) * packedHeight * packedDepth * sizeof(uint32_t) / (1024.0 * 1024.0))
              << " MB per buffer)." << std::endl;

    std::cout << "Seeding texture..." << std::endl;
    seedGrid3D(textureA.id_, packedWidth, packedHeight, packedDepth, PROBABILITY);
    std::cout << "Texture successfully seeded." << std::endl;

    int simFrame = 0;
    int renderFrames = 0;
    int lastReportedFps = 0;
    double lastFrameTime = glfwGetTime();
    double lastSimTime = lastFrameTime;
    double lastFpsTime = lastFrameTime;
    double simUpdateRate = 1.0 / 15.0;

    // Camera camera(fbWidth, fbHeight, glm::vec3(1.0f * GRID_DEPTH, 1.0f * GRID_DEPTH, 1.0f * GRID_DEPTH));
    Camera camera(fbWidth, fbHeight, glm::vec3(0.0f, 0.0f, 0.0f));

    AppState appState{&camera, false, false};
    glfwSetWindowUserPointer(window, &appState);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, cursor_pos_callback);
    glfwSetScrollCallback(window, scroll_callback);
    glfwSetMouseButtonCallback(window, mouse_button_callback);
    glfwSetWindowFocusCallback(window, window_focus_callback);
    glfwSetKeyCallback(window, key_callback);

    camera.setCursorCapture(window, true);

    GLuint timeQueries[2];
    glGenQueries(2, timeQueries);
    bool hasComputeQuery = false;
    bool hasRenderQuery = false;

    auto updateWindowTitle = [&](int fps) {
        std::string title = "Conway 3D | FPS: " + std::to_string(fps);
        if (appState.paused) {
            title += " | PAUSED";
        }
        glfwSetWindowTitle(window, title.c_str());
    };

    while (!glfwWindowShouldClose(window)) {
        const double currentTime = glfwGetTime();
        const float deltaTime = static_cast<float>(std::min(currentTime - lastFrameTime, 0.1));
        lastFrameTime = currentTime;

        if (appState.titleDirty) {
            updateWindowTitle(lastReportedFps);
            appState.titleDirty = false;
        }

        camera.processKeyboard(window, deltaTime);

        // SIMULATION PASS (skipped while paused; rendering and camera controls continue normally)
        glBindTexture(GL_TEXTURE_3D, 0);

        if (!appState.paused && currentTime - lastSimTime >= simUpdateRate) {
            computeShader.activateShader();

            glUniform1ui(glGetUniformLocation(computeShader.id_, "surviveRules"), SURVIVE);
            glUniform1ui(glGetUniformLocation(computeShader.id_, "birthRules"), BIRTH);

            // find which texture is the current and which the next state of the grid
            GLuint readTexture = (simFrame % 2 == 0) ? textureA.id_ : textureB.id_;
            GLuint writeTexture = (simFrame % 2 == 0) ? textureB.id_ : textureA.id_;

            // bind textures for reading or writing
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_3D, readTexture);
            glBindImageTexture(1, writeTexture, 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_R32UI);

            // dispatch compute groups (each thread computes a 4x4x2 brick; workgroup is 4x4x8 bricks = 16x16x16 cells)
            glBeginQuery(GL_TIME_ELAPSED, timeQueries[0]);
            glDispatchCompute(
                (packedWidth + 3) / 4,
                (packedHeight + 3) / 4,
                (packedDepth + 7) / 8
            );
            glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
            glEndQuery(GL_TIME_ELAPSED);
            hasComputeQuery = true;

            simFrame++;
            lastSimTime = currentTime;
        }

        // RENDERING PASS
        glClear(GL_COLOR_BUFFER_BIT);
        renderShader.activateShader();

        camera.matrix(0.1f, 1000.0f, renderShader);

        GLuint readTexture = (simFrame % 2 == 0) ? textureA.id_ : textureB.id_;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_3D, readTexture);

        int currentFbWidth, currentFbHeight;
        glfwGetFramebufferSize(window, &currentFbWidth, &currentFbHeight);
        glUniform2f(glGetUniformLocation(renderShader.id_, "resolution"),
                    static_cast<float>(currentFbWidth), static_cast<float>(currentFbHeight));
        glUniform1i(glGetUniformLocation(renderShader.id_, "gridVolume"), 0);

        glBeginQuery(GL_TIME_ELAPSED, timeQueries[1]);
        emptyVAO.bind();
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glEndQuery(GL_TIME_ELAPSED);
        hasRenderQuery = true;

        glfwSwapBuffers(window); // swap buffers (displays newly rendered frame)
        glfwPollEvents(); // process inputs

        renderFrames++;
        if (currentTime - lastFpsTime >= 1.0) {
            GLuint64 computeTimeNs = 0;
            GLuint64 renderTimeNs = 0;

            // Pull the nanosecond timings from the GPU only for queries that ran
            if (hasComputeQuery) {
                glGetQueryObjectui64v(timeQueries[0], GL_QUERY_RESULT, &computeTimeNs);
                hasComputeQuery = false;
            }
            if (hasRenderQuery) {
                glGetQueryObjectui64v(timeQueries[1], GL_QUERY_RESULT, &renderTimeNs);
                hasRenderQuery = false;
            }

            // Convert nanoseconds to milliseconds
            double computeMs = computeTimeNs / 1000000.0;
            double renderMs  = renderTimeNs / 1000000.0;

            std::cout << "GPU Compute: " << computeMs << " ms | GPU Render: " << renderMs << " ms"
                      << (appState.paused ? " [PAUSED]" : "") << std::endl;

            lastReportedFps = renderFrames;
            updateWindowTitle(lastReportedFps);
            renderFrames = 0;
            lastFpsTime = currentTime;
        }
    }

    std::cout << "Window closed." << std::endl;

    // delete objects
    glDeleteQueries(2, timeQueries);
    emptyVAO.deleteVAO();
    renderShader.deleteShader();
    computeShader.deleteShader();
    textureA.deleteTexture();
    textureB.deleteTexture();

    glfwDestroyWindow(window);
    glfwTerminate(); // destroys remaining windows, frees resources

    return 0;
}