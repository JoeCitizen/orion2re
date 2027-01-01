#include "pch.h"

#include "button_caption.h"
#include "fleet_create.h"

// The Fleet Operations screen has no artwork for a Create Fleet button, so its picture is made
// from the galaxy map's Close button. The button shares its place with the ship details.
namespace FLEET_CREATE {
    namespace {
        constexpr const char* CAPTION_ROWS[] = {
            "#######..######...#######..#######..########..#######..........#######..##.......#######..#######..########",
            "##+++++..##++##+..##+++++..##+++##..+++##+++..##+++++..........##+++++..##.......##+++++..##+++++..+++##+++",
            "##.......##..##+..##.......##...##.....##.....##...............##.......##.......##.......##..........##...",
            "##.......##..##+..##.......##...##.....##.....##...............##.......##.......##.......##..........##...",
            "##.......##.+##...##++++...##+++##.....##.....##++++...........##++++...##.......##++++...##++++......##...",
            "##.......######...######...#######.....##.....######...........######...##.......######...######......##...",
            "##.......##.+##...##.......##...##.....##.....##...............##.......##.......##.......##..........##...",
            "##.......##..##+..##.......##...##.....##.....##...............##.......##.......##.......##..........##...",
            "##+++++..##..##+..##+++++..##...##.....##.....##+++++..........##.......##+++++..##+++++..##+++++.....##...",
            "#######..##..##+..#######..##...##.....##.....#######..........##.......#######..#######..#######.....##...",
        };
        constexpr int32_t WIPE_REACH = 32;
        constexpr int32_t WIPE_ROWS = 12;

        std::vector<uint8_t> picture;
    } // namespace

    bool Is_Button_Visible() {
        return Is_Available() && MOX::scanned_big_ship < 0 && FLT1::relocate_button_mode == 0;
    }

    s_animation_header* Button_Picture() {
        if (picture.empty()) {
            s_animation_header* close_button = MOX::fleet_box_close_lg_button_seg;
            const int32_t center = close_button->width / 2;
            const BUTTON_CAPTION::s_caption caption = {
                CAPTION_ROWS, 10, {{11, 0, 0x01, 0x05}, {12, 1, 0x7E, 0x5D}}, center - WIPE_REACH, center + WIPE_REACH, WIPE_ROWS};
            return BUTTON_CAPTION::Build(close_button, &caption, &picture);
        }
        return reinterpret_cast<s_animation_header*>(picture.data());
    }

    int16_t Add_Button_Field() {
        if (!Is_Button_Visible()) return -1000;
        return fields::Add_Button_Field(BUTTON_X, BUTTON_Y, "", Button_Picture(), "F", 40);
    }

    void Draw_Button() {
        if (!Is_Button_Visible()) return;
        animate::Reset_Animation_Frame(Button_Picture());
        animate::Draw(BUTTON_X, BUTTON_Y, Button_Picture());
    }

    void Forget_Button_Picture() {
        picture.clear();
    }

    void Order_Fleet() {
        s_plan plan;
        if (!Create_Fleet_Popup(&plan)) return;
        const int ordered = Carry_Out_Plan(MOX::PLAYER_NUM, &plan);
        std::string message = std::to_string(ordered) + (ordered == 1 ? " ship has been ordered." : " ships have been ordered.");
        if (ordered < (int)plan.builds.size()) message += " There are too many ships in the galaxy to build the rest.";
        HAROLD::User_Box(&MOX::draw_fleet_screen_to_back, message.data(), 0);
    }
} // namespace FLEET_CREATE
