#include "pch.h"

// DESIGN.LBX has no artwork for an automatic design button, so its picture is made from
// the Clear button: the caption is wiped off both frames and replaced. This keeps the
// metal, lighting and pressed look of the neighbouring buttons, modded artwork included.
namespace DESIGN {
    s_animation_header* auto_design_button_seg;

    namespace {
        constexpr int32_t CAPTION_ROWS = 8;
        constexpr int32_t CAPTION_COLUMNS = 36;
        // '#' is solid ink, '+' the softened edge used by the original captions.
        constexpr char CAPTION[CAPTION_ROWS][CAPTION_COLUMNS + 1] = {
            "...+++... ##+...#+ ######## +######+",
            "...###... ##+...#+ ++.##.++ ##+..+##",
            "..+###+.. ##+...#+ ...##+.. ##+...##",
            "..+.##+.. ##+...#+ ...##+.. ##+...##",
            ".++.+##.. ##+...#+ ...##+.. ##+...##",
            ".######+. ##+...#+ ...##+.. ##+...##",
            "++...+##. ##+...#+ ...##+.. ##+..+##",
            "##....##+ +######. ...##+.. +######+",
        };

        struct s_caption_style {
            int32_t top;
            uint8_t ink;
            uint8_t soft_ink;
        };
        constexpr s_caption_style CAPTION_STYLES[2] = {{7, 0x01, 0x04}, {10, 0x7E, 0x5D}};

        // The Clear caption lies within these columns of its picture.
        constexpr int32_t WIPE_LEFT = 12;
        constexpr int32_t WIPE_RIGHT = 54;
        constexpr int32_t BITMAP_DATA_OFFSET = 16;

        std::vector<uint8_t> button_picture;

        void Write_Caption_(uint8_t* pixels, int32_t width, const s_caption_style& style) {
            // The row above the caption has the same shading as the rows beneath it.
            const uint8_t* clean_row = pixels + (style.top - 1) * width;
            const int32_t left = (width - CAPTION_COLUMNS) / 2;
            for (int32_t row = 0; row < CAPTION_ROWS; ++row) {
                uint8_t* line = pixels + (style.top + row) * width;
                memcpy(line + WIPE_LEFT, clean_row + WIPE_LEFT, WIPE_RIGHT - WIPE_LEFT + 1);
                for (int32_t column = 0; column < CAPTION_COLUMNS; ++column) {
                    if (CAPTION[row][column] == '#') {
                        line[left + column] = style.ink;
                    } else if (CAPTION[row][column] == '+') {
                        line[left + column] = style.soft_ink;
                    }
                }
            }
        }
    } // namespace

    void __cdecl Build_Auto_Design_Button_Picture(s_animation_header* clear_button) {
        const int32_t width = clear_button->width;
        const int32_t height = clear_button->height;
        const int32_t pixel_count = width * height;
        // Two frame offsets and the end offset follow the header.
        const uint32_t first_frame = sizeof(s_animation_header) + 3 * sizeof(uint32_t);

        button_picture.assign(first_frame + 2 * pixel_count, 0);
        auto_design_button_seg = reinterpret_cast<s_animation_header*>(button_picture.data());
        *auto_design_button_seg = *clear_button;
        auto_design_button_seg->current_frame = 0;
        auto_design_button_seg->frame_count = 2;
        auto_design_button_seg->flags = ANIMATION_DRAW_MODE_BITMAP | ANIMATION_FLAG_FULL_STORE;
        for (int32_t frame = 0; frame < 3; ++frame) {
            Set_Animation_Frame_Offset_(auto_design_button_seg, frame, first_frame + frame * pixel_count);
        }

        std::vector<uint8_t> capture(BITMAP_DATA_OFFSET + pixel_count);
        auto* capture_header = reinterpret_cast<s_animation_header*>(capture.data());
        for (int32_t frame = 0; frame < 2; ++frame) {
            animate::Set_Animation_Frame(clear_button, frame);
            bitmap::Draw_Picture_To_Bitmap(capture_header, clear_button);
            uint8_t* pixels = Animation_Frame_Data_(auto_design_button_seg, frame);
            memcpy(pixels, capture.data() + BITMAP_DATA_OFFSET, pixel_count);
            const s_caption_style& style = CAPTION_STYLES[frame];
            if (width > WIPE_RIGHT && height >= style.top + CAPTION_ROWS) {
                Write_Caption_(pixels, width, style);
            }
        }
        animate::Reset_Animation_Frame(clear_button);
    }
} // namespace DESIGN
