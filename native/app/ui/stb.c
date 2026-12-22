/*
 * hakuX native core, Linux's in-game menu — the stb libraries' code
 * (NC_DEPS/stb, public domain): glyphs, and the savestates' JPEG pictures.
 */
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#define STBI_ONLY_JPEG
#define STBI_FAILURE_USERMSG
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
