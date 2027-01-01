#include "pch.h"

#include "button_caption.h"
#include "fleet_refit.h"

// The fleet window has no artwork for a Refit Fleet button, so its pictures are made from
// the Close buttons.
namespace FLEET_REFIT {
    namespace {
        constexpr const char* CAPTION_ROWS[] = {
            "######...#######..#######..##..########.........#######..##.......#######..#######..########",
            "##++##+..##+++++..##+++++..##..+++##+++.........##+++++..##.......##+++++..##+++++..+++##+++",
            "##..##+..##.......##.......##.....##............##.......##.......##.......##..........##...",
            "##..##+..##.......##.......##.....##............##.......##.......##.......##..........##...",
            "##.+##...##++++...##++++...##.....##............##++++...##.......##++++...##++++......##...",
            "######...######...######...##.....##............######...##.......######...######......##...",
            "##.+##...##.......##.......##.....##............##.......##.......##.......##..........##...",
            "##..##+..##.......##.......##.....##............##.......##.......##.......##..........##...",
            "##..##+..##+++++..##.......##.....##............##.......##+++++..##+++++..##+++++.....##...",
            "##..##+..#######..##.......##.....##............##.......#######..#######..#######.....##...",
        };
        constexpr int32_t WIPE_REACH = 32;
        constexpr int32_t WIPE_ROWS = 12;

        std::vector<uint8_t> large_picture;
        std::vector<uint8_t> small_picture;

        s_animation_header* Build_Button_(s_animation_header* close_button, std::vector<uint8_t>* storage) {
            const int32_t center = close_button->width / 2;
            const BUTTON_CAPTION::s_caption caption = {
                CAPTION_ROWS, 10, {{11, 0, 0x01, 0x05}, {12, 1, 0x7E, 0x5D}}, center - WIPE_REACH, center + WIPE_REACH, WIPE_ROWS};
            return BUTTON_CAPTION::Build(close_button, &caption, storage);
        }
    } // namespace

    s_animation_header* Button_Picture(bool large) {
        std::vector<uint8_t>* picture = large ? &large_picture : &small_picture;
        if (picture->empty()) {
            return Build_Button_(large ? MOX::fleet_box_close_lg_button_seg : MOX::fleet_box_close_sm_button_seg, picture);
        }
        return reinterpret_cast<s_animation_header*>(picture->data());
    }

    void Forget_Button_Pictures() {
        large_picture.clear();
        small_picture.clear();
    }
} // namespace FLEET_REFIT
