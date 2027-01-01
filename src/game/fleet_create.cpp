#include "pch.h"

#include "colony_work.h"
#include "fleet_create.h"
#include "fleet_refit.h"

namespace FLEET_CREATE {
    namespace {
        int32_t Free_Command_Points_(int16_t player_idx) {
            int32_t free_points = MOX::player[player_idx].command_points - MOX::player[player_idx].command_points_used;
            // The used points don't include ships that are being built or refitted.
            for (int i = 0; i < MOX::NUM_SHIPS; ++i) {
                const s_ship_data& ship = MOX::ship[i];
                if (ship.owner == player_idx && (ship.status == 4 || ship.status == 6)) {
                    free_points -= COLCALC::ship_command_points_usage[ship.d.size];
                }
            }
            return free_points;
        }
    } // namespace

    bool Is_Available() {
        // Not tried in network games.
        return MOX::game_type == 0 || MOX::game_type == 1;
    }

    bool Is_Design_Buildable(int16_t player_idx, int design_idx) {
        const s_ship_design& design = MOX::player[player_idx].ship_designs[design_idx];
        return design.name[0] != '\0' && design.ship_type == SHIP_TYPE_COMBAT;
    }

    void Make_Plan(int16_t player_idx, const int (&counts)[DESIGN_SLOTS], s_plan* plan) {
        *plan = {};
        plan->free_command_points = Free_Command_Points_(player_idx);
        std::vector<COLONY_WORK::s_site> sites;
        FLEET_REFIT::Find_Sites(player_idx, {}, &sites);

        std::vector<COLONY_WORK::s_job> jobs;
        std::vector<s_planned_build> candidates;
        for (int8_t design_idx = 0; design_idx < DESIGN_SLOTS; ++design_idx) {
            if (counts[design_idx] <= 0 || !Is_Design_Buildable(player_idx, design_idx)) continue;
            const s_ship_design& design = MOX::player[player_idx].ship_designs[design_idx];
            const int16_t product = COLBLDG::Colony_Production_From_Ship_Design_Index(design_idx);
            COLONY_WORK::s_job job = {design.cost, {}};
            bool can_build = false;
            for (const COLONY_WORK::s_site& site : sites) {
                const bool possible = COLCALC::Colony_Can_Build_Product(&MOX::colony[site.colony_idx], product) == 1;
                job.arrival.push_back(possible ? 0 : -1);
                can_build |= possible;
            }
            if (!can_build) {
                plan->no_colony += counts[design_idx];
                continue;
            }
            jobs.insert(jobs.end(), counts[design_idx], job);
            candidates.insert(candidates.end(), counts[design_idx], {design_idx, -1, design.cost, 0});
        }

        std::vector<COLONY_WORK::s_assignment> assignments;
        COLONY_WORK::Assign_To_Queues(sites, jobs, &assignments);
        for (size_t i = 0; i < candidates.size(); ++i) {
            if (assignments[i].site < 0) {
                ++plan->no_room;
                continue;
            }
            candidates[i].colony_idx = sites[assignments[i].site].colony_idx;
            candidates[i].finish_turns = assignments[i].finish_turns;
            plan->command_points += COLCALC::ship_command_points_usage[MOX::player[player_idx].ship_designs[candidates[i].design_idx].size];
            plan->builds.push_back(candidates[i]);
        }
        std::stable_sort(plan->builds.begin(), plan->builds.end(), [](const s_planned_build& a, const s_planned_build& b) { return a.cost > b.cost; });
    }

    int Carry_Out_Plan(int16_t player_idx, const s_plan* plan) {
        int ordered = 0;
        for (const s_planned_build& build : plan->builds) {
            if (COLONY_WORK::Insertion_Slot(&MOX::colony[build.colony_idx]) < 0) continue;
            // Build queues hold ships rather than designs, so each ship exists from the start.
            const int16_t ship_idx = COLBLDG::Create_Ship(player_idx, build.design_idx, build.colony_idx);
            if (ship_idx < 0) break;
            MOX::ship[ship_idx].status = 6;
            COLONY_WORK::Add_To_Queue(build.colony_idx, COLBLDG::Colony_Production_From_Ship_Index(ship_idx));
            ++ordered;
        }
        COLCALC::Do_Player_Colony_Calculations(player_idx);
        return ordered;
    }
} // namespace FLEET_CREATE
