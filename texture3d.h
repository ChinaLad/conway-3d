#ifndef OPENGLARTICLE_TEXTURE_H
#define OPENGLARTICLE_TEXTURE_H
#include "include/glad/gl.h"
#include "stb_image.h"
#include "shader.h"


class Texture3D {
public:
    GLuint id_;
    int width_;
    int height_;
    int depth_;

    // Stores 1-bit-per-cell 4x4x2 voxel bricks packed into 32-bit unsigned integers (GL_R32UI).
    Texture3D(int packedWidth, int packedHeight, int packedDepth)
        : width_(packedWidth), height_(packedHeight), depth_(packedDepth) {
        glGenTextures(1, &id_);
        glBindTexture(GL_TEXTURE_3D, id_);

        glTexImage3D(
            GL_TEXTURE_3D, // target texture
            0, // level of detail (lower = better quality)
            GL_R32UI, // 32-bit unsigned integer holding a 4x4x2 block of 1-bit cells
            packedWidth, // packed texture width  (gridWidth / 4)
            packedHeight, // packed texture height (gridHeight / 4)
            packedDepth, // packed texture depth  (gridDepth / 2)
            0, // border
            GL_RED_INTEGER, // pixel data format
            GL_UNSIGNED_INT, // datatype of pixel data
            nullptr // empty texture
        );

        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

        glBindTexture(GL_TEXTURE_3D, 0);
    }

    static void texUnit(const Shader& shader, const char* uniform, const GLuint unit) {
        const GLuint texUni = glGetUniformLocation(shader.id_, uniform);
        shader.activateShader();
        glUniform1i(texUni, unit);
    }
    void bind(GLuint unit, GLuint texture, GLenum access) const {
        glBindImageTexture(
            unit,
            texture,
            0, // level of the texture that is to be bound
            GL_TRUE, // is the texture layered
            0,
            access, // type of access to be performed on the image
            GL_R32UI // format of image elements
        );
    }
    void unbind() const {glBindTexture(GL_TEXTURE_3D, 0);}
    void deleteTexture() const {glDeleteTextures(1, &id_);}
};

#endif //OPENGLARTICLE_TEXTURE_H