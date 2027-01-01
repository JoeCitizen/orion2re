#include "pch.h"

#include "button_caption.h"

namespace BUTTON_CAPTION {
    namespace {
        constexpr int32_t BITMAP_DATA_OFFSET = 16;

        void Write_Caption_(uint8_t* pixels, int32_t width, const s_caption* caption, const s_style& style) {
            // The row above the caption has the same shading as the rows beneath it.
            const uint8_t* clean_row = pixels + (style.top - 1) * width;
            for (int32_t row = 0; row < caption->wipe_rows; ++row) {
                memcpy(pixels + (style.top + row) * width + caption->wipe_left, clean_row + caption->wipe_left,
                    caption->wipe_right - caption->wipe_left + 1);
            }
            const int32_t columns = (int32_t)strlen(caption->rows[0]);
            const int32_t left = (width - columns) / 2 + style.shift_x;
            for (int32_t row = 0; row < caption->row_count; ++row) {
                uint8_t* line = pixels + (style.top + row) * width + left;
                for (int32_t column = 0; column < columns; ++column) {
                    if (caption->rows[row][column] == '#') {
                        line[column] = style.ink;
                    } else if (caption->rows[row][column] == '+') {
                        line[column] = style.soft_ink;
                    }
                }
            }
        }
    } // namespace

    s_animation_header* Build(s_animation_header* source_button, const s_caption* caption, std::vector<uint8_t>* storage) {
        const int32_t width = source_button->width;
        const int32_t height = source_button->height;
        const int32_t pixel_count = width * height;
        // Two frame offsets and the end offset follow the header.
        const uint32_t first_frame = sizeof(s_animation_header) + 3 * sizeof(uint32_t);

        storage->assign(first_frame + 2 * pixel_count, 0);
        auto* button = reinterpret_cast<s_animation_header*>(storage->data());
        *button = *source_button;
        button->current_frame = 0;
        button->frame_count = 2;
        button->flags = ANIMATION_DRAW_MODE_BITMAP | ANIMATION_FLAG_FULL_STORE;
        for (int32_t frame = 0; frame < 3; ++frame) {
            Set_Animation_Frame_Offset_(button, frame, first_frame + frame * pixel_count);
        }

        const int32_t columns = (int32_t)strlen(caption->rows[0]);
        const int32_t rows = std::max(caption->row_count, caption->wipe_rows);
        std::vector<uint8_t> capture(BITMAP_DATA_OFFSET + pixel_count);
        auto* capture_header = reinterpret_cast<s_animation_header*>(capture.data());
        for (int32_t frame = 0; frame < 2; ++frame) {
            animate::Set_Animation_Frame(source_button, frame);
            bitmap::Draw_Picture_To_Bitmap(capture_header, source_button);
            uint8_t* pixels = Animation_Frame_Data_(button, frame);
            memcpy(pixels, capture.data() + BITMAP_DATA_OFFSET, pixel_count);
            const s_style& style = caption->styles[frame];
            if (width > caption->wipe_right && width >= columns + 2 * abs(style.shift_x) + 2 && height >= style.top + rows) {
                Write_Caption_(pixels, width, caption, style);
            }
        }
        animate::Reset_Animation_Frame(source_button);
        return button;
    }
} // namespace BUTTON_CAPTION
