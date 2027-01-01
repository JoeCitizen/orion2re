#include "pch.h"

#include "button_caption.h"

// DESIGN.LBX has no artwork for automatic design buttons, so their pictures are made from
// the Clear button. Both have to fit above each other beside the ship's name, so the
// plain outer frame is cropped and rows of the metal around the caption are dropped.
namespace DESIGN {
    s_animation_header* auto_offense_button_seg;
    s_animation_header* auto_defense_button_seg;

    namespace {
        constexpr const char* OFFENSE_ROWS[] = {
            "+#####+ ####### ####### ####### ##...## +###### #######",
            "##...## ##+.... ##+.... ##+.... ###+.## ##+.... ##+....",
            "##...## ##+.... ##+.... ##+.... ####+## ##+.... ##+....",
            "##...## #####.. #####.. #####.. ##+#### +#####+ #####..",
            "##...## ##+++.. ##+++.. ##+++.. ##.+### .+++### ##+++..",
            "##...## ##+.... ##+.... ##+.... ##..+## ....+## ##+....",
            "##...## ##+.... ##+.... ##+.... ##...## ....+## ##+....",
            "+#####+ ##+.... ##+.... ####### ##...## ######+ #######",
        };
        constexpr const char* DEFENSE_ROWS[] = {
            "######+ ####### ####### ####### ##...## +###### #######",
            "##+.+## ##+.... ##+.... ##+.... ###+.## ##+.... ##+....",
            "##...## ##+.... ##+.... ##+.... ####+## ##+.... ##+....",
            "##...## #####.. #####.. #####.. ##+#### +#####+ #####..",
            "##...## ##+++.. ##+++.. ##+++.. ##.+### .+++### ##+++..",
            "##...## ##+.... ##+.... ##+.... ##..+## ....+## ##+....",
            "##+.+## ##+.... ##+.... ##+.... ##...## ....+## ##+....",
            "######+ ####### ##+.... ####### ##...## ######+ #######",
        };
        constexpr BUTTON_CAPTION::s_style CAPTION_STYLES[2] = {{7, 0, 0x01, 0x04}, {10, 0, 0x7E, 0x5D}};
        constexpr BUTTON_CAPTION::s_caption OFFENSE_CAPTION = {OFFENSE_ROWS, 8, {CAPTION_STYLES[0], CAPTION_STYLES[1]}, 12, 54, 8};
        constexpr BUTTON_CAPTION::s_caption DEFENSE_CAPTION = {DEFENSE_ROWS, 8, {CAPTION_STYLES[0], CAPTION_STYLES[1]}, 12, 54, 8};

        constexpr int32_t BUTTON_WIDTH = 64;
        constexpr int32_t BUTTON_HEIGHT = 14;
        constexpr int32_t CROP_LEFT = 2;
        constexpr int32_t KEPT_ROWS[2][BUTTON_HEIGHT] = {
            {2, 4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 16, 18, 20},
            {2, 4, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20},
        };

        std::vector<uint8_t> offense_picture;
        std::vector<uint8_t> defense_picture;

        s_animation_header* Build_Compact_Button_(s_animation_header* clear_button, const BUTTON_CAPTION::s_caption* caption, std::vector<uint8_t>* storage) {
            std::vector<uint8_t> full_storage;
            s_animation_header* full = BUTTON_CAPTION::Build(clear_button, caption, &full_storage);

            const uint32_t first_frame = Animation_Frame_Offset_(full, 0);
            storage->assign(first_frame + 2 * BUTTON_WIDTH * BUTTON_HEIGHT, 0);
            auto* button = reinterpret_cast<s_animation_header*>(storage->data());
            *button = *full;
            button->width = BUTTON_WIDTH;
            button->height = BUTTON_HEIGHT;
            for (int32_t frame = 0; frame < 3; ++frame) {
                Set_Animation_Frame_Offset_(button, frame, first_frame + frame * BUTTON_WIDTH * BUTTON_HEIGHT);
            }
            for (int32_t frame = 0; frame < 2; ++frame) {
                const uint8_t* source = Animation_Frame_Data_(full, frame);
                uint8_t* pixels = Animation_Frame_Data_(button, frame);
                for (int32_t row = 0; row < BUTTON_HEIGHT; ++row) {
                    // Modded artwork may be smaller than the original.
                    const int32_t source_row = std::min<int32_t>(KEPT_ROWS[frame][row], full->height - 1);
                    for (int32_t column = 0; column < BUTTON_WIDTH; ++column) {
                        const int32_t source_column = std::min<int32_t>(CROP_LEFT + column, full->width - 1);
                        pixels[row * BUTTON_WIDTH + column] = source[source_row * full->width + source_column];
                    }
                }
            }
            return button;
        }
    } // namespace

    void __cdecl Build_Auto_Design_Button_Pictures(s_animation_header* clear_button) {
        auto_offense_button_seg = Build_Compact_Button_(clear_button, &OFFENSE_CAPTION, &offense_picture);
        auto_defense_button_seg = Build_Compact_Button_(clear_button, &DEFENSE_CAPTION, &defense_picture);
    }
} // namespace DESIGN
