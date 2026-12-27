#pragma once
#include "base/maths/matrix_neon.h"
#include <OpenGLES/ES2/gl.h>
#ifdef IPAD_NOOP_COMPARE
#include "noop_calls.h"
#endif

namespace render::gles {
// The game's row-major matrices are uploaded as transposed GLSL matrices.
// Keep the shader's (projection * view) * world evaluation order.
inline void upload_transform(GLint location, const float* world, const float* view, const float* projection,
                             GLint modelView = -1)
{
    float product[16];
    maths::multiply_neon(product, view, projection);
    maths::multiply_neon(product, world, product);
    glUniformMatrix4fv(location, 1, GL_FALSE, product);
    if (modelView >= 0) {
        maths::multiply_neon(product, world, view);
        glUniformMatrix4fv(modelView, 1, GL_FALSE, product);
    }
}
} // namespace render::gles
