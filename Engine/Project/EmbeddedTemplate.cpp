// The new-project templates (every folder in Templates/), built into the program so that anyone who only has the
// editor still gets it: the Makefile packs the folder into a tar archive (BRICK_TEMPLATE_TAR) and this file
// includes its bytes. Project::TemplateDirectory() unpacks it next to the editor on first use.
#include <cstddef>

#ifndef BRICK_TEMPLATE_TAR
#error "BRICK_TEMPLATE_TAR (the packed Templates/ folder) is set by the Makefile - build with make"
#endif

#if defined(_WIN32)
#define BRICK_TEMPLATE_SECTION ".section .rdata,\"dr\"\n"
#define BRICK_TEMPLATE_TYPE(sym) ""
#else
#define BRICK_TEMPLATE_SECTION ".section .rodata\n"
#define BRICK_TEMPLATE_TYPE(sym) ".type " sym ", @object\n"
#endif

__asm__(BRICK_TEMPLATE_SECTION
        ".balign 16\n"
        ".global brick_template_tar_begin\n"
        BRICK_TEMPLATE_TYPE("brick_template_tar_begin")
        "brick_template_tar_begin:\n"
        ".incbin \"" BRICK_TEMPLATE_TAR "\"\n"
        ".global brick_template_tar_end\n"
        BRICK_TEMPLATE_TYPE("brick_template_tar_end")
        "brick_template_tar_end:\n"
        ".byte 0\n"
        ".text\n");

extern "C" const unsigned char brick_template_tar_begin[];
extern "C" const unsigned char brick_template_tar_end[];

namespace BE {
namespace Project {

const unsigned char* EmbeddedTemplate(size_t& size)
{
    size = (size_t)(brick_template_tar_end - brick_template_tar_begin);
    return brick_template_tar_begin;
}

} // namespace Project
} // namespace BE
