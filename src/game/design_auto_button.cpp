#include "pch.h"

#include "button_caption.h"

// DESIGN.LBX has no artwork for an automatic design button, so its picture is made from
// the Clear button.
namespace DESIGN {
    s_animation_header* auto_design_button_seg;

    namespace {
        constexpr const char* CAPTION_ROWS[] = {
            "...+++... ##+...#+ ######## +######+",
            "...###... ##+...#+ ++.##.++ ##+..+##",
            "..+###+.. ##+...#+ ...##+.. ##+...##",
            "..+.##+.. ##+...#+ ...##+.. ##+...##",
            ".++.+##.. ##+...#+ ...##+.. ##+...##",
            ".######+. ##+...#+ ...##+.. ##+...##",
            "++...+##. ##+...#+ ...##+.. ##+..+##",
            "##....##+ +######. ...##+.. +######+",
        };
        constexpr BUTTON_CAPTION::s_caption CAPTION = {
            CAPTION_ROWS, 8, {{7, 0, 0x01, 0x04}, {10, 0, 0x7E, 0x5D}}, 12, 54, 8};

        std::vector<uint8_t> button_picture;
    } // namespace

    void __cdecl Build_Auto_Design_Button_Picture(s_animation_header* clear_button) {
        auto_design_button_seg = BUTTON_CAPTION::Build(clear_button, &CAPTION, &button_picture);
    }
} // namespace DESIGN
