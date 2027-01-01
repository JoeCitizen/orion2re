#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "colony_work.h"

// Refits a whole fleet: shares the ships between colonies, sends them there and starts each
// refit when its ship arrives.
namespace FLEET_REFIT {
    inline constexpr int8_t KEEP_SHIPS = -1;

    // A ship that is on its way to a colony, or waiting there for room in the build queue.
    struct s_order {
        int16_t ship_idx;
        int16_t planet_idx;
        int8_t owner;
        uint64_t ship_generation; // Tells the ship apart from a later one in the same slot.
        s_ship_design design;
    };
    extern std::vector<s_order> orders;
    // Messages about redirected and canceled refits, shown when the player returns to the map.
    extern std::string notices[MAX_PLAYERS];

    enum e_refit_status : uint8_t {
        REFIT_READY,
        REFIT_CAPTURED,
        REFIT_SPECIAL_SHIP,
        REFIT_UP_TO_DATE,
        REFIT_NO_COLONY,
        REFIT_STATUS_COUNT
    };

    struct s_planned_refit {
        int16_t ship_idx;
        int16_t colony_idx;
        int32_t cost;
        int32_t finish_turns;
        s_ship_design design;
    };

    struct s_plan {
        std::vector<s_planned_refit> refits;
        int skipped[REFIT_STATUS_COUNT];
    };

    bool Is_Available();
    // True if the current player has the technology for refits.
    bool Can_Player_Refit(int16_t player_idx);
    e_refit_status Ship_Status(int16_t ship_idx, const s_ship_design* design);

    // COLONY_WORK::Find_Sites, with the work that refit orders for other ships will bring.
    void Find_Sites(int16_t player_idx, std::span<const int16_t> ships, std::vector<COLONY_WORK::s_site>* sites);

    // design_choice holds a saved design index for each hull size, or KEEP_SHIPS.
    void Make_Plan(std::span<const int16_t> ships, const int8_t (&design_choice)[SHIP_SIZE_COUNT], s_plan* plan);
    // Sends the ships on their way. Returns the number of ships that could not leave.
    int Carry_Out_Plan(const s_plan* plan);

    const s_order* Find_Order(int16_t ship_idx);
    // Drops the refit orders of ships that the player sends somewhere else.
    void Cancel_Diverted(const int16_t* ship_list, int16_t destination_star_idx);
    // Starts refits for ships that have arrived and finds new colonies where needed.
    void Process_Turn();
    std::string Consume_Notice(int16_t player_idx);
    void Reset();

    // The fleet window has a wide and a narrow form.
    s_animation_header* Button_Picture(bool large);
    // Call after the fleet window's artwork was loaded again.
    void Forget_Button_Pictures();

    // Lets the player choose the designs. Returns false if the player cancels.
    bool Refit_Fleet_Popup(std::span<const int16_t> ships, s_plan* plan);
} // namespace FLEET_REFIT
