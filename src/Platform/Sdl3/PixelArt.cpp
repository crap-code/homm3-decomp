#include "PixelArt.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengles2.h>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <memory>
#include <vector>

namespace platform::window {

namespace {

bool flush(::SDL_Renderer* renderer) { return ::SDL_FlushRenderer(renderer); }

bool outputSize(::SDL_Renderer* renderer, i32& width, i32& height)
{
    return ::SDL_GetRenderOutputSize(renderer, &width, &height);
}

bool drawsWith(::SDL_Renderer* renderer, const char* name)
{
    const char* const found = ::SDL_GetRendererName(renderer);
    return found && std::strcmp(found, name) == 0;
}

// The functions of OpenGL ES that are used here, by SDL_GL_GetProcAddress, so
// that a program without it still links.
#define HOMM3_GL_FUNCTIONS(X) \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture) \
    X(PFNGLATTACHSHADERPROC, glAttachShader) \
    X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation) \
    X(PFNGLBINDBUFFERPROC, glBindBuffer) \
    X(PFNGLBINDTEXTUREPROC, glBindTexture) \
    X(PFNGLBLENDFUNCPROC, glBlendFunc) \
    X(PFNGLBUFFERDATAPROC, glBufferData) \
    X(PFNGLCOMPILESHADERPROC, glCompileShader) \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
    X(PFNGLCREATESHADERPROC, glCreateShader) \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers) \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram) \
    X(PFNGLDELETESHADERPROC, glDeleteShader) \
    X(PFNGLDELETETEXTURESPROC, glDeleteTextures) \
    X(PFNGLDISABLEPROC, glDisable) \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray) \
    X(PFNGLDRAWARRAYSPROC, glDrawArrays) \
    X(PFNGLENABLEPROC, glEnable) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLGENBUFFERSPROC, glGenBuffers) \
    X(PFNGLGENTEXTURESPROC, glGenTextures) \
    X(PFNGLGETERRORPROC, glGetError) \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
    X(PFNGLGETVERTEXATTRIBIVPROC, glGetVertexAttribiv) \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
    X(PFNGLPIXELSTOREIPROC, glPixelStorei) \
    X(PFNGLSHADERSOURCEPROC, glShaderSource) \
    X(PFNGLTEXIMAGE2DPROC, glTexImage2D) \
    X(PFNGLTEXPARAMETERIPROC, glTexParameteri) \
    X(PFNGLTEXSUBIMAGE2DPROC, glTexSubImage2D) \
    X(PFNGLUNIFORM2FPROC, glUniform2f) \
    X(PFNGLUSEPROGRAMPROC, glUseProgram) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) \
    X(PFNGLVIEWPORTPROC, glViewport)

struct Gl {
#define HOMM3_GL_MEMBER(type, name) type name = nullptr;
    HOMM3_GL_FUNCTIONS(HOMM3_GL_MEMBER)
#undef HOMM3_GL_MEMBER

    bool find()
    {
        bool found = true;
#define HOMM3_GL_FIND(type, name) \
        name = reinterpret_cast<type>(::SDL_GL_GetProcAddress(#name)); \
        found = found && name;
        HOMM3_GL_FUNCTIONS(HOMM3_GL_FIND)
#undef HOMM3_GL_FIND
        return found;
    }
};

const char* const kVertex = R"(
attribute vec2 corner;
uniform vec2 shown;
varying highp vec2 place;
void main()
{
    place = vec2(corner.x, 1.0 - corner.y) * shown;
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
)";

// A pixel keeps its color but for its last half, which blends into the next
// one, as when every pixel is doubled and the result scaled:
//
//     pixel      |       a       |       b       |
//     doubled    |   a   |   a   |   b   |   b   |
//     blends         a   a   a>>>b   b   b   b>>>
//
// The texture's own blending does the mixing: it goes from a's middle to b's.
const char* const kFragment = R"(
precision highp float;
uniform sampler2D picture;
uniform vec2 size;
uniform vec2 share;
varying highp vec2 place;
void main()
{
    vec2 from = place - 0.25;
    vec2 pixel = floor(from);
    vec2 blend = clamp((from - pixel) * 2.0 - 1.0, 0.0, 1.0);
    gl_FragColor = vec4(texture2D(picture, (pixel + 0.5 + blend) / size).rgb, share.x);
}
)";

// The picture out of focus. Every place takes the mean of twelve others around
// it, in two rings that are the wider the stronger it is.
const char* const kSoftFragment = R"(
precision highp float;
uniform sampler2D picture;
uniform vec2 size;
uniform vec2 rows;
uniform vec2 strength;
varying highp vec2 place;
vec3 at(vec2 where) { return texture2D(picture, where / size).rgb; }
vec3 around(vec2 a, vec2 b, vec2 c)
{
    return at(place + a) + at(place - a) + at(place + b) + at(place - b)
         + at(place + c) + at(place - c);
}
void main()
{
    float soft = mix(strength.x, strength.y, clamp((place.y - rows.x) / (rows.y - rows.x), 0.0, 1.0));
    float ring = 0.6 + 1.9 * soft;
    vec2 pixel = floor(place - 0.25);
    vec2 blend = clamp((place - 0.25 - pixel) * 2.0 - 1.0, 0.0, 1.0);
    vec3 sharp = at(pixel + 0.5 + blend);
    vec3 sum = around(ring * vec2(1.0, 0.0), ring * vec2(0.5, 0.866), ring * vec2(-0.5, 0.866))
             + around(ring * vec2(0.433, 0.25), ring * vec2(0.0, 0.5), ring * vec2(-0.433, 0.25));
    gl_FragColor = vec4(mix(sharp, sum / 12.0, clamp(soft * 2.5, 0.0, 1.0)), 1.0);
}
)";

const GLuint kCorner = 0;
// SDL's renderer uses the first four and leaves some enabled. It does not enable
// them again by itself, so they are put back for what it draws over the picture.
const GLuint kAttributes = 4;

}

struct PixelArt {
    Gl gl;
    ::SDL_Renderer* renderer = nullptr;
    i32 width = 0;
    i32 height = 0;
    GLuint program = 0;
    GLuint texture = 0;
    GLuint corners = 0;
    GLuint partCorners = 0;
    std::vector<float> points;  // keeps its room
    GLint shown = -1;
    GLint share = -1;
    GLuint softProgram = 0;
    GLint softShown = -1;
    GLint softRows = -1;
    GLint softStrength = -1;

    ~PixelArt()
    {
        if (texture)
            gl.glDeleteTextures(1, &texture);
        if (corners)
            gl.glDeleteBuffers(1, &corners);
        if (partCorners)
            gl.glDeleteBuffers(1, &partCorners);
        if (program)
            gl.glDeleteProgram(program);
        if (softProgram)
            gl.glDeleteProgram(softProgram);
    }

    bool link(GLuint& program, const char* fragment)
    {
        program = gl.glCreateProgram();
        const auto add = [this, program](GLenum kind, const char* source) {
            const GLuint shader = gl.glCreateShader(kind);
            gl.glShaderSource(shader, 1, &source, nullptr);
            gl.glCompileShader(shader);
            gl.glAttachShader(program, shader);
            // It lives as long as the program.
            gl.glDeleteShader(shader);
        };
        add(GL_VERTEX_SHADER, kVertex);
        add(GL_FRAGMENT_SHADER, fragment);
        gl.glBindAttribLocation(program, kCorner, "corner");
        gl.glLinkProgram(program);
        // Fails too when a shader did not compile.
        GLint linked = GL_FALSE;
        gl.glGetProgramiv(program, GL_LINK_STATUS, &linked);
        return linked == GL_TRUE;
    }

    bool make()
    {
        while (gl.glGetError() != GL_NO_ERROR) {}
        if (!link(program, kFragment) || !link(softProgram, kSoftFragment))
            return false;
        shown = gl.glGetUniformLocation(program, "shown");
        share = gl.glGetUniformLocation(program, "share");
        gl.glUseProgram(program);
        gl.glUniform2f(gl.glGetUniformLocation(program, "size"), static_cast<float>(width),
                       static_cast<float>(height));
        softShown = gl.glGetUniformLocation(softProgram, "shown");
        softRows = gl.glGetUniformLocation(softProgram, "rows");
        softStrength = gl.glGetUniformLocation(softProgram, "strength");
        gl.glUseProgram(softProgram);
        gl.glUniform2f(gl.glGetUniformLocation(softProgram, "size"), static_cast<float>(width),
                       static_cast<float>(height));

        const float square[] = { 0, 0, 1, 0, 0, 1, 1, 1 };
        gl.glGenBuffers(1, &corners);
        gl.glBindBuffer(GL_ARRAY_BUFFER, corners);
        gl.glBufferData(GL_ARRAY_BUFFER, sizeof(square), square, GL_STATIC_DRAW);
        gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
        gl.glGenBuffers(1, &partCorners);

        gl.glGenTextures(1, &texture);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindTexture(GL_TEXTURE_2D, texture);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB,
                        GL_UNSIGNED_SHORT_5_6_5, nullptr);
        return gl.glGetError() == GL_NO_ERROR;
    }
};

PixelArt* makePixelArt(::SDL_Renderer* renderer, i32 width, i32 height)
{
    if (!drawsWith(renderer, "opengles2") || !flush(renderer))
        return nullptr;
    auto art = std::make_unique<PixelArt>();
    if (!art->gl.find())
        return nullptr;
    art->renderer = renderer;
    art->width = width;
    art->height = height;
    return art->make() ? art.release() : nullptr;
}

void destroyPixelArt(PixelArt* art)
{
    delete art;
}

bool updatePixelArt(PixelArt& art, const void* pixels)
{
    if (!flush(art.renderer))
        return false;
    const Gl& gl = art.gl;
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, art.texture);
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, art.width, art.height, GL_RGB,
                       GL_UNSIGNED_SHORT_5_6_5, pixels);
    return true;
}

bool drawPixelArt(PixelArt& art, const ::SDL_Rect* parts, i32 count, const Softness* soft, float share)
{
    i32 windowWidth;
    i32 windowHeight;
    // What SDL was told to draw comes first.
    if (!flush(art.renderer) || !outputSize(art.renderer, windowWidth, windowHeight))
        return false;
    const float scale = std::min(static_cast<float>(windowWidth) / static_cast<float>(art.width),
                                 static_cast<float>(windowHeight) / static_cast<float>(art.height));
    // 1064 pixels times 1.2 are 1276.8. The part of one is left out, as another
    // scale would make some pixels wider than others.
    const float kRounding = 0.01f;
    const i32 width = static_cast<i32>(static_cast<float>(art.width) * scale + kRounding);
    const i32 height = static_cast<i32>(static_cast<float>(art.height) * scale + kRounding);

    const Gl& gl = art.gl;
    const i32 left = (windowWidth - width) / 2;
    const i32 bottom = (windowHeight - height) / 2;
    gl.glViewport(left, bottom, width, height);
    gl.glDisable(GL_SCISSOR_TEST);
    if (share < 1) {
        gl.glEnable(GL_BLEND);
        gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    } else {
        gl.glDisable(GL_BLEND);
    }
    gl.glUseProgram(soft ? art.softProgram : art.program);
    const float shownWidth = static_cast<float>(width) / scale;
    const float shownHeight = static_cast<float>(height) / scale;
    gl.glUniform2f(soft ? art.softShown : art.shown, shownWidth, shownHeight);
    if (!soft)
        gl.glUniform2f(art.share, share, 0);
    if (soft) {
        gl.glUniform2f(art.softRows, static_cast<float>(parts->y), static_cast<float>(parts->y + parts->h));
        gl.glUniform2f(art.softStrength, soft->atTop, soft->atBottom);
    }
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, art.texture);
    GLint enabled[kAttributes];
    for (GLuint attribute = 0; attribute < kAttributes; ++attribute) {
        gl.glGetVertexAttribiv(attribute, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &enabled[attribute]);
        gl.glDisableVertexAttribArray(attribute);
    }
    gl.glBindBuffer(GL_ARRAY_BUFFER, parts ? art.partCorners : art.corners);
    gl.glEnableVertexAttribArray(kCorner);
    gl.glVertexAttribPointer(kCorner, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    if (parts) {
        // Two triangles for each, cut out of the whole square.
        art.points.clear();
        for (i32 i = 0; i < count; ++i) {
            const float x0 = static_cast<float>(parts[i].x) / shownWidth;
            const float x1 = static_cast<float>(parts[i].x + parts[i].w) / shownWidth;
            const float y0 = 1 - static_cast<float>(parts[i].y) / shownHeight;
            const float y1 = 1 - static_cast<float>(parts[i].y + parts[i].h) / shownHeight;
            const float corners[] = { x0, y0, x1, y0, x0, y1, x0, y1, x1, y0, x1, y1 };
            art.points.insert(art.points.end(), std::begin(corners), std::end(corners));
        }
        gl.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(art.points.size() * sizeof(float)),
                        art.points.data(), GL_STREAM_DRAW);
        gl.glDrawArrays(GL_TRIANGLES, 0, count * 6);
    } else {
        gl.glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
    for (GLuint attribute = 0; attribute < kAttributes; ++attribute) {
        if (enabled[attribute])
            gl.glEnableVertexAttribArray(attribute);
        else
            gl.glDisableVertexAttribArray(attribute);
    }
    return true;
}

}
