#pragma once

#include <cstdint>
#include <vector>

struct s_animation_header;

// Makes pictures for buttons that the original artwork doesn't have. An existing two-frame
// button keeps its metal, lighting and pressed look, and only its caption is replaced.
namespace BUTTON_CAPTION {
    struct s_style {
        int32_t top;
        int32_t shift_x; // From the center of the picture.
        uint8_t ink;
        uint8_t soft_ink; // The softened edge used by the original captions.
    };

    struct s_caption {
        const char* const* rows; // '#' is solid ink, '+' soft ink.
        int32_t row_count;
        s_style styles[2]; // Normal and pressed.
        // The old caption lies within these columns and rows, counted from the new caption's top.
        int32_t wipe_left;
        int32_t wipe_right;
        int32_t wipe_rows;
    };

    // The returned picture lives in storage.
    s_animation_header* Build(s_animation_header* source_button, const s_caption* caption, std::vector<uint8_t>* storage);
} // namespace BUTTON_CAPTION
