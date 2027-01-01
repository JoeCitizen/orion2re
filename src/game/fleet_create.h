#pragma once

#include <cstdint>
#include <vector>

// Orders a whole fleet: the player picks how many ships to build of each design, and the
// builds are shared between the empire's colonies.
namespace FLEET_CREATE {
    inline constexpr int DESIGN_SLOTS = 6;
    inline constexpr int MAX_PER_DESIGN = 99;

    struct s_planned_build {
        int8_t design_idx;
        int16_t colony_idx;
        int32_t cost;
        int32_t finish_turns;
    };

    struct s_plan {
        std::vector<s_planned_build> builds; // Per colony, in the order in which they are built.
        int no_colony; // Ships that none of the colonies can build.
        int no_room;   // Ships that don't fit into the build queues.
        int32_t command_points;
        int32_t free_command_points; // Left when all current builds and refits are done. May be negative.
    };

    bool Is_Available();
    bool Is_Design_Buildable(int16_t player_idx, int design_idx);
    void Make_Plan(int16_t player_idx, const int (&counts)[DESIGN_SLOTS], s_plan* plan);
    // Adds the ships to the build queues. Returns the number of ships ordered.
    int Carry_Out_Plan(int16_t player_idx, const s_plan* plan);

    // The button on the Fleet Operations screen.
    inline constexpr int16_t BUTTON_X = 72;
    inline constexpr int16_t BUTTON_Y = 430;
    bool Is_Button_Visible();
    s_animation_header* Button_Picture();
    int16_t Add_Button_Field();
    void Draw_Button();
    // Call after the fleet window's artwork was loaded again.
    void Forget_Button_Picture();
    // What the button does.
    void Order_Fleet();

    // Lets the player choose the ships. Returns false if the player cancels.
    bool Create_Fleet_Popup(s_plan* plan);
} // namespace FLEET_CREATE
