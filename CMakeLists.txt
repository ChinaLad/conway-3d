cmake_minimum_required(VERSION 3.20)
# add C language support for gl.c and stb_image
project(conway-3d LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# default to release mode for max performance
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# fetch dependencies automatically
include(FetchContent)

FetchContent_Declare(
        glfw
        GIT_REPOSITORY  https://github.com/glfw/glfw.git
        GIT_TAG         3.4
)

# disable unnecessary GLFW bloat to speed up build time
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)

# fetch GLM
FetchContent_Declare(
        glm
        GIT_REPOSITORY  https://github.com/g-truc/glm.git
        GIT_TAG         1.0.1
)
FetchContent_MakeAvailable(glm)


# OpenGL must still be found locally
find_package(OpenGL REQUIRED)

add_executable(conway-3d
        main.cpp
        gl.c
        vbo.h
        shader.h
        ebo.h
        vao.h
        stb_image.cpp
        stb_image.h
        texture3d.h
)

target_compile_definitions(conway-3d PRIVATE GLM_ENABLE_EXPERIMENTAL)

# link libraries
target_link_libraries(conway-3d
        PRIVATE
        OpenGL::GL
        glfw
        glm::glm
)