#pragma once
// Minimal OpenGL 4.6 Core + Compute Shader loader via glfwGetProcAddress

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <GL/gl.h>
#include <GLFW/glfw3.h>
#include <cstddef>
#include <cstdint>

// ---- Missing OpenGL 4.6 Constants on Windows GL/gl.h ----
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER                  0x8B31
#define GL_FRAGMENT_SHADER                0x8B30
#define GL_COMPUTE_SHADER                 0x91B9
#define GL_COMPILE_STATUS                 0x8B81
#define GL_LINK_STATUS                    0x8B82
#define GL_INFO_LOG_LENGTH                0x8B84
#define GL_TEXTURE0                       0x84C0
#define GL_TEXTURE1                       0x84C1
#define GL_TEXTURE2                       0x84C2
#define GL_TEXTURE3                       0x84C3
#define GL_TEXTURE4                       0x84C4
#define GL_TEXTURE5                       0x84C5
#define GL_TEXTURE6                       0x84C6
#define GL_TEXTURE7                       0x84C7
#define GL_TEXTURE_2D_ARRAY               0x8C1A
#define GL_R16F                           0x822D
#define GL_R32F                           0x822E
#define GL_RGBA32F                        0x8814
#define GL_RGBA16F                        0x881A
#define GL_SRGB8_ALPHA8                   0x8C43
#define GL_RED                            0x1903
#define GL_CLAMP_TO_EDGE                  0x812F
#define GL_SHADER_STORAGE_BUFFER          0x90D2
#define GL_ARRAY_BUFFER                   0x8892
#define GL_ELEMENT_ARRAY_BUFFER           0x8893
#define GL_STATIC_DRAW                    0x88E4
#define GL_DYNAMIC_DRAW                   0x88E8
#define GL_READ_WRITE                     0x88BA
#define GL_WRITE_ONLY                     0x88B9
#define GL_SHADER_IMAGE_ACCESS_BARRIER_BIT 0x00000020
#define GL_TEXTURE_FETCH_BARRIER_BIT      0x00000008
#endif

#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER                    0x8D40
#define GL_COLOR_ATTACHMENT0              0x8CE0
#define GL_FRAMEBUFFER_COMPLETE           0x8CD5
#define GL_TIME_ELAPSED                   0x88BF
#define GL_QUERY_RESULT                   0x8866
#endif

#ifndef GL_GUILTY_CONTEXT_RESET
#define GL_GUILTY_CONTEXT_RESET           0x8253
#define GL_INNOCENT_CONTEXT_RESET         0x8254
#define GL_UNKNOWN_CONTEXT_RESET          0x8255
#endif
#ifndef GL_TEXTURE_3D
#define GL_TEXTURE_3D                     0x806F
#endif
#ifndef GL_TEXTURE_WRAP_R
#define GL_TEXTURE_WRAP_R                 0x8072
#endif
#ifndef GL_TEXTURE8
#define GL_TEXTURE8                       0x84C8
#endif

typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;
typedef uint64_t GLuint64;

// ---- Function Pointer Typedefs ----
typedef GLuint (APIENTRY *PFN_glCreateShader)(GLenum);
typedef void   (APIENTRY *PFN_glShaderSource)(GLuint, GLsizei, const GLchar**, const GLint*);
typedef void   (APIENTRY *PFN_glCompileShader)(GLuint);
typedef void   (APIENTRY *PFN_glGetShaderiv)(GLuint, GLenum, GLint*);
typedef void   (APIENTRY *PFN_glGetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
typedef void   (APIENTRY *PFN_glDeleteShader)(GLuint);
typedef GLuint (APIENTRY *PFN_glCreateProgram)(void);
typedef void   (APIENTRY *PFN_glAttachShader)(GLuint, GLuint);
typedef void   (APIENTRY *PFN_glLinkProgram)(GLuint);
typedef void   (APIENTRY *PFN_glGetProgramiv)(GLuint, GLenum, GLint*);
typedef void   (APIENTRY *PFN_glGetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*);
typedef void   (APIENTRY *PFN_glUseProgram)(GLuint);
typedef void   (APIENTRY *PFN_glDeleteProgram)(GLuint);
typedef GLint  (APIENTRY *PFN_glGetUniformLocation)(GLuint, const GLchar*);
typedef void   (APIENTRY *PFN_glUniform1i)(GLint, GLint);
typedef void   (APIENTRY *PFN_glUniform1f)(GLint, GLfloat);
typedef void   (APIENTRY *PFN_glUniform2f)(GLint, GLfloat, GLfloat);
typedef void   (APIENTRY *PFN_glUniform3f)(GLint, GLfloat, GLfloat, GLfloat);
typedef void   (APIENTRY *PFN_glUniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
typedef void   (APIENTRY *PFN_glUniformMatrix3fv)(GLint, GLsizei, GLboolean, const GLfloat*);
typedef void   (APIENTRY *PFN_glUniformMatrix4fv)(GLint, GLsizei, GLboolean, const GLfloat*);
typedef void   (APIENTRY *PFN_glActiveTexture)(GLenum);
typedef void   (APIENTRY *PFN_glGenVertexArrays)(GLsizei, GLuint*);
typedef void   (APIENTRY *PFN_glBindVertexArray)(GLuint);
typedef void   (APIENTRY *PFN_glDeleteVertexArrays)(GLsizei, const GLuint*);
typedef void   (APIENTRY *PFN_glEnableVertexAttribArray)(GLuint);
typedef void   (APIENTRY *PFN_glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
typedef void   (APIENTRY *PFN_glGenBuffers)(GLsizei, GLuint*);
typedef void   (APIENTRY *PFN_glBindBuffer)(GLenum, GLuint);
typedef void   (APIENTRY *PFN_glBufferData)(GLenum, GLsizeiptr, const void*, GLenum);
typedef void   (APIENTRY *PFN_glBufferSubData)(GLenum, GLintptr, GLsizeiptr, const void*);
typedef void   (APIENTRY *PFN_glBindBufferBase)(GLenum, GLuint, GLuint);
typedef void   (APIENTRY *PFN_glDeleteBuffers)(GLsizei, const GLuint*);
typedef void   (APIENTRY *PFN_glBindImageTexture)(GLuint, GLuint, GLint, GLboolean, GLint, GLenum, GLenum);
typedef void   (APIENTRY *PFN_glDispatchCompute)(GLuint, GLuint, GLuint);
typedef void   (APIENTRY *PFN_glMemoryBarrier)(GLbitfield);
typedef void   (APIENTRY *PFN_glTexStorage3D)(GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLsizei);
typedef void   (APIENTRY *PFN_glTexSubImage3D)(GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum, GLenum, const void*);
typedef void   (APIENTRY *PFN_glGenerateMipmap)(GLenum);
typedef void   (APIENTRY *PFN_glGenFramebuffers)(GLsizei, GLuint*);
typedef void   (APIENTRY *PFN_glBindFramebuffer)(GLenum, GLuint);
typedef void   (APIENTRY *PFN_glFramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef GLenum (APIENTRY *PFN_glCheckFramebufferStatus)(GLenum);
typedef void   (APIENTRY *PFN_glDeleteFramebuffers)(GLsizei, const GLuint*);
typedef void   (APIENTRY *PFN_glGenQueries)(GLsizei, GLuint*);
typedef void   (APIENTRY *PFN_glDeleteQueries)(GLsizei, const GLuint*);
typedef void   (APIENTRY *PFN_glBeginQuery)(GLenum, GLuint);
typedef void   (APIENTRY *PFN_glEndQuery)(GLenum);
typedef void   (APIENTRY *PFN_glGetQueryObjectui64v)(GLuint, GLenum, GLuint64*);
typedef GLenum (APIENTRY *PFN_glGetGraphicsResetStatus)(void);

struct GLFuncs {
  PFN_glCreateShader       CreateShader = nullptr;
  PFN_glShaderSource       ShaderSource = nullptr;
  PFN_glCompileShader      CompileShader = nullptr;
  PFN_glGetShaderiv        GetShaderiv = nullptr;
  PFN_glGetShaderInfoLog   GetShaderInfoLog = nullptr;
  PFN_glDeleteShader       DeleteShader = nullptr;
  PFN_glCreateProgram      CreateProgram = nullptr;
  PFN_glAttachShader       AttachShader = nullptr;
  PFN_glLinkProgram        LinkProgram = nullptr;
  PFN_glGetProgramiv       GetProgramiv = nullptr;
  PFN_glGetProgramInfoLog  GetProgramInfoLog = nullptr;
  PFN_glUseProgram         UseProgram = nullptr;
  PFN_glDeleteProgram      DeleteProgram = nullptr;
  PFN_glGetUniformLocation GetUniformLocation = nullptr;
  PFN_glUniform1i          Uniform1i = nullptr;
  PFN_glUniform1f          Uniform1f = nullptr;
  PFN_glUniform2f          Uniform2f = nullptr;
  PFN_glUniform3f          Uniform3f = nullptr;
  PFN_glUniform4f          Uniform4f = nullptr;
  PFN_glUniformMatrix3fv   UniformMatrix3fv = nullptr;
  PFN_glUniformMatrix4fv   UniformMatrix4fv = nullptr;
  PFN_glActiveTexture      ActiveTexture = nullptr;
  PFN_glGenVertexArrays    GenVertexArrays = nullptr;
  PFN_glBindVertexArray    BindVertexArray = nullptr;
  PFN_glDeleteVertexArrays DeleteVertexArrays = nullptr;
  PFN_glEnableVertexAttribArray EnableVertexAttribArray = nullptr;
  PFN_glVertexAttribPointer VertexAttribPointer = nullptr;
  PFN_glGenBuffers         GenBuffers = nullptr;
  PFN_glBindBuffer         BindBuffer = nullptr;
  PFN_glBufferData         BufferData = nullptr;
  PFN_glBufferSubData      BufferSubData = nullptr;
  PFN_glBindBufferBase     BindBufferBase = nullptr;
  PFN_glDeleteBuffers      DeleteBuffers = nullptr;
  PFN_glBindImageTexture   BindImageTexture = nullptr;
  PFN_glDispatchCompute    DispatchCompute = nullptr;
  PFN_glMemoryBarrier      MemoryBarrier = nullptr;
  PFN_glTexStorage3D       TexStorage3D = nullptr;
  PFN_glTexSubImage3D      TexSubImage3D = nullptr;
  PFN_glGenerateMipmap     GenerateMipmap = nullptr;
  PFN_glGenFramebuffers    GenFramebuffers = nullptr;
  PFN_glBindFramebuffer    BindFramebuffer = nullptr;
  PFN_glFramebufferTexture2D FramebufferTexture2D = nullptr;
  PFN_glCheckFramebufferStatus CheckFramebufferStatus = nullptr;
  PFN_glDeleteFramebuffers DeleteFramebuffers = nullptr;
  PFN_glGenQueries         GenQueries = nullptr;
  PFN_glDeleteQueries      DeleteQueries = nullptr;
  PFN_glBeginQuery         BeginQuery = nullptr;
  PFN_glEndQuery           EndQuery = nullptr;
  PFN_glGetQueryObjectui64v GetQueryObjectui64v = nullptr;
  PFN_glGetGraphicsResetStatus GetGraphicsResetStatus = nullptr;
  bool hasRobustness = false;
};

inline GLFuncs glf;

inline bool loadGL46() {
#define LOAD_GL(name) glf.name = reinterpret_cast<PFN_gl##name>(glfwGetProcAddress("gl" #name)); if (!glf.name) return false;
  LOAD_GL(CreateShader);
  LOAD_GL(ShaderSource);
  LOAD_GL(CompileShader);
  LOAD_GL(GetShaderiv);
  LOAD_GL(GetShaderInfoLog);
  LOAD_GL(DeleteShader);
  LOAD_GL(CreateProgram);
  LOAD_GL(AttachShader);
  LOAD_GL(LinkProgram);
  LOAD_GL(GetProgramiv);
  LOAD_GL(GetProgramInfoLog);
  LOAD_GL(UseProgram);
  LOAD_GL(DeleteProgram);
  LOAD_GL(GetUniformLocation);
  LOAD_GL(Uniform1i);
  LOAD_GL(Uniform1f);
  LOAD_GL(Uniform2f);
  LOAD_GL(Uniform3f);
  LOAD_GL(Uniform4f);
  LOAD_GL(UniformMatrix3fv);
  LOAD_GL(UniformMatrix4fv);
  LOAD_GL(ActiveTexture);
  LOAD_GL(GenVertexArrays);
  LOAD_GL(BindVertexArray);
  LOAD_GL(DeleteVertexArrays);
  LOAD_GL(EnableVertexAttribArray);
  LOAD_GL(VertexAttribPointer);
  LOAD_GL(GenBuffers);
  LOAD_GL(BindBuffer);
  LOAD_GL(BufferData);
  LOAD_GL(BufferSubData);
  LOAD_GL(BindBufferBase);
  LOAD_GL(DeleteBuffers);
  LOAD_GL(BindImageTexture);
  LOAD_GL(DispatchCompute);
  LOAD_GL(MemoryBarrier);
  LOAD_GL(TexStorage3D);
  LOAD_GL(TexSubImage3D);
  LOAD_GL(GenerateMipmap);
  LOAD_GL(GenFramebuffers);
  LOAD_GL(BindFramebuffer);
  LOAD_GL(FramebufferTexture2D);
  LOAD_GL(CheckFramebufferStatus);
  LOAD_GL(DeleteFramebuffers);
  LOAD_GL(GenQueries);
  LOAD_GL(DeleteQueries);
  LOAD_GL(BeginQuery);
  LOAD_GL(EndQuery);
  LOAD_GL(GetQueryObjectui64v);
#undef LOAD_GL
  glf.GetGraphicsResetStatus = reinterpret_cast<PFN_glGetGraphicsResetStatus>(glfwGetProcAddress("glGetGraphicsResetStatus"));
  if (!glf.GetGraphicsResetStatus) {
    glf.GetGraphicsResetStatus = reinterpret_cast<PFN_glGetGraphicsResetStatus>(glfwGetProcAddress("glGetGraphicsResetStatusARB"));
  }
  glf.hasRobustness = (glf.GetGraphicsResetStatus != nullptr);
  return true;
}
