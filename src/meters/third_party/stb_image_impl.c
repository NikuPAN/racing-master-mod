// The one translation unit of stb_image (public domain, Sean Barrett) for the meters' skin
// pictures. PNG only, decoded from memory (the loader reads the file itself), no standard I/O, no
// floating-point (HDR) paths. Built as third-party C: /W3, /DNDEBUG (build.ps1), so STBI_ASSERT
// cannot show a message box inside the game. The same switches are defined in skin_load.cpp, which
// includes the header for its declarations.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "stb_image.h"
