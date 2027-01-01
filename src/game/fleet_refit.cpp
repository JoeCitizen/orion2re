#include "pch.h"

#include "colony_work.h"
#include "fleet_movement.h"
#include "fleet_refit.h"
#include "lua/lua_game_ship_identity.h"

namespace FLEET_REFIT {
    namespace {
        constexpr int8_t LOKNAR_PICTURE = 44;

        bool Is_Same_Fit_(const s_ship_design* a, const s_ship_design* b) {
            if (a->size != b->size || a->shield_type != b->shield_type || a->ftl_type != b->ftl_type ||
                a->computer_type != b->computer_type || a->armor_type != b->armor_type ||
                memcmp(a->special_device_flags, b->special_device_flags, sizeof(a->special_device_flags)) != 0) {
                return false;
            }
            for (int i = 0; i < 8; ++i) {
                const s_ship_weapons& x = a->ship_weapon[i];
                const s_ship_weapons& y = b->ship_weapon[i];
                if (x.type != y.type) return false;
                if (x.type != 0 &&
                    (x.count != y.count || x.firing_arc != y.firing_arc || x.specials != y.specials || x.ammo != y.ammo)) {
                    return false;
                }
            }
            return true;
        }

        int32_t Refit_Cost_(int16_t ship_idx, const s_ship_design* design) {
            const int8_t owner = MOX::ship[ship_idx].owner;
            s_ship_design old_design = MOX::ship[ship_idx].d;
            s_ship_design new_design = *design;
            new_design.cost = DESIGN::Cost_Of_Design(owner, &new_design);
            return AIBUILD::Refit_Cost(&MOX::player[owner], &old_design, &new_design);
        }

        int16_t Colony_Star_(int16_t colony_idx) {
            return MOX::planet[MOX::colony[colony_idx].planet].star_index;
        }

        bool Is_Parked_At_(const s_ship_data& ship, int16_t star_idx) {
            return ship.status == 0 && ship.location == star_idx;
        }

        // Turns until the ship can be at the star, or -1 if it can't go there.
        int16_t Travel_Turns_(int16_t ship_idx, int16_t star_idx, bool* in_flux) {
            if (Is_Parked_At_(MOX::ship[ship_idx], star_idx)) return 0;
            if (!SHIPMOVE::Can_Order_Ship(&MOX::ship[ship_idx])) return -1;
            int16_t ship_list[2] = {ship_idx, -1};
            s_ship_move_info move_info = {};
            if (SHIPMOVE::Evaluate_Fleet_Move(ship_list, star_idx, &move_info) != SHIPMOVE::e_fleet_evaluation::can_move) {
                if (in_flux != nullptr && move_info.hyperspace_flux != 0) *in_flux = true;
                return -1;
            }
            return (uint8_t)move_info.turns_left;
        }

        // The sites, including the work that refit orders for other ships will bring to them.
        void Find_Refit_Sites_(int16_t player_idx, std::span<const int16_t> ships, std::vector<COLONY_WORK::s_site>* sites) {
            COLONY_WORK::Find_Sites(player_idx, sites);
            for (const s_order& order : orders) {
                if (order.owner != player_idx || std::find(ships.begin(), ships.end(), order.ship_idx) != ships.end()) continue;
                for (COLONY_WORK::s_site& site : *sites) {
                    if (MOX::colony[site.colony_idx].planet == order.planet_idx) {
                        COLONY_WORK::Add_Backlog(&site, Refit_Cost_(order.ship_idx, &order.design));
                    }
                }
            }
        }

        COLONY_WORK::s_job Refit_Job_(int16_t ship_idx, int32_t cost, const std::vector<COLONY_WORK::s_site>& sites, bool* in_flux) {
            COLONY_WORK::s_job job = {cost, {}};
            const int16_t product = COLBLDG::Colony_Production_From_Ship_Index(ship_idx);
            for (const COLONY_WORK::s_site& site : sites) {
                const bool can_build = COLCALC::Colony_Can_Build_Product(&MOX::colony[site.colony_idx], product) == 1;
                job.arrival.push_back(can_build ? Travel_Turns_(ship_idx, Colony_Star_(site.colony_idx), in_flux) : (int16_t)-1);
            }
            return job;
        }

        // The colony a refit order is for, or -1 if it can no longer do the work.
        int16_t Order_Colony_(const s_order& order) {
            const int16_t colony_idx = MOX::planet[order.planet_idx].colony_index;
            if (colony_idx < 0 || colony_idx >= MOX::NUM_COLONIES) return -1;
            s_colony* colony = &MOX::colony[colony_idx];
            if (colony->owner != order.owner || colony->outpost_flag != 0 ||
                COLCALC::Colony_Can_Build_Product(colony, COLBLDG::Colony_Production_From_Ship_Index(order.ship_idx)) != 1) {
                return -1;
            }
            return colony_idx;
        }

        bool Is_Order_Alive_(const s_order& order) {
            if (order.ship_idx < 0 || order.ship_idx >= MOX::NUM_SHIPS || order.planet_idx < 0 ||
                order.planet_idx >= MOX::planet_count || order.owner < 0 || order.owner >= MOX::NUM_PLAYERS) {
                return false;
            }
            const s_ship_data& ship = MOX::ship[order.ship_idx];
            return ship.owner == order.owner && ship.status >= 0 && ship.status <= 2 &&
                ship.d.size == order.design.size &&
                orion2re::lua::game::Ship_Generation(order.ship_idx) == order.ship_generation &&
                // Ships sent to Antares have other things to do.
                HAROLD::Absolute_Location(ship.location) != MOX::NUM_STARS;
        }

        bool Start_If_Arrived_(const s_order& order) {
            const int16_t colony_idx = Order_Colony_(order);
            if (colony_idx < 0 || !Is_Parked_At_(MOX::ship[order.ship_idx], Colony_Star_(colony_idx)) ||
                !COLONY_WORK::Add_To_Queue(colony_idx, COLBLDG::Colony_Production_From_Ship_Index(order.ship_idx))) {
                return false;
            }
            COLBLDG::Apply_Refit_Design(order.ship_idx, &order.design);
            return true;
        }

        void Start_Arrived_Refits_() {
            std::erase_if(orders, Start_If_Arrived_);
        }

        void Add_Notice_(int8_t owner, const std::string& text) {
            std::string& notice = notices[owner];
            if (!notice.empty()) notice += "\n";
            notice += text;
        }

        bool Send_Ship_(int16_t ship_idx, int16_t star_idx) {
            if (Is_Parked_At_(MOX::ship[ship_idx], star_idx)) return true;
            int16_t ship_list[2] = {ship_idx, -1};
            s_ship_move_info move_info = {};
            return SHIPMOVE::Evaluate_Fleet_Move(ship_list, star_idx, &move_info) == SHIPMOVE::e_fleet_evaluation::can_move &&
                SHIPMOVE::Order_Fleet_Move(ship_list, star_idx, &move_info);
        }

        // Puts an order back on track after its colony was lost or its ship was driven off.
        // Returns false if no colony can take the ship any more.
        bool Redirect_(s_order* order) {
            s_ship_data* ship = &MOX::ship[order->ship_idx];
            const int16_t colony_idx = Order_Colony_(*order);
            if (colony_idx >= 0) {
                const int16_t star_idx = Colony_Star_(colony_idx);
                if (Is_Parked_At_(*ship, star_idx)) return true;
                if (SHIPMOVE::Ship_Is_Moving(ship) &&
                    (SHIPMOVE::Ship_Destination_Star(ship) == star_idx || !SHIPMOVE::Can_Order_Ship(ship))) {
                    return true;
                }
                if (!COLCALC::Colony_Is_Blockaded(&MOX::colony[colony_idx]) && Send_Ship_(order->ship_idx, star_idx)) {
                    return true;
                }
            } else if (!SHIPMOVE::Can_Order_Ship(ship)) {
                return true; // Out of contact: decide when the ship stops.
            }

            std::vector<COLONY_WORK::s_site> sites;
            Find_Refit_Sites_(order->owner, {&order->ship_idx, 1}, &sites);

            bool in_flux = false;
            const std::vector<COLONY_WORK::s_job> jobs = {
                Refit_Job_(order->ship_idx, Refit_Cost_(order->ship_idx, &order->design), sites, &in_flux)};
            std::vector<COLONY_WORK::s_assignment> assignments;
            COLONY_WORK::Assign_Jobs(sites, jobs, &assignments);
            if (assignments[0].site < 0) return in_flux;

            const int16_t new_colony_idx = sites[assignments[0].site].colony_idx;
            if (!Send_Ship_(order->ship_idx, Colony_Star_(new_colony_idx))) return false;
            order->planet_idx = MOX::colony[new_colony_idx].planet;
            Add_Notice_(order->owner, std::string(ship->d.name) + " will now be refitted at " + HACCESS::Get_Planet_Name(order->planet_idx) + ".");
            return true;
        }
    } // namespace

    bool Is_Available() {
        // Network games exchange only the original player orders, so these would go out of step.
        return MOX::game_type == 0 || MOX::game_type == 1;
    }

    bool Can_Player_Refit(int16_t player_idx) {
        return MOX::player[player_idx].tech_fields[TECH_FIELD_CHEMISTRY] == TECH_RESEARCH_STATUS_RESEARCHED &&
            MOX::player[player_idx].tech_fields[TECH_FIELD_NUCLEAR_FISSION] == TECH_RESEARCH_STATUS_RESEARCHED;
    }

    e_refit_status Ship_Status(int16_t ship_idx, const s_ship_design* design) {
        const s_ship_data& ship = MOX::ship[ship_idx];
        if (ship.d.picture_num == LOKNAR_PICTURE) return REFIT_SPECIAL_SHIP;
        if (ship.d.previous_owner != (uint8_t)ship.owner) return REFIT_CAPTURED;
        if (design != nullptr && Is_Same_Fit_(&ship.d, design)) return REFIT_UP_TO_DATE;
        return REFIT_READY;
    }

    void Make_Plan(std::span<const int16_t> ships, const int8_t (&design_choice)[SHIP_SIZE_COUNT], s_plan* plan) {
        *plan = {};
        if (ships.empty()) return;
        const int16_t player_idx = MOX::ship[ships[0]].owner;
        std::vector<COLONY_WORK::s_site> sites;
        Find_Refit_Sites_(player_idx, ships, &sites);

        std::vector<COLONY_WORK::s_job> jobs;
        std::vector<s_planned_refit> candidates;
        for (int16_t ship_idx : ships) {
            const s_ship_data& ship = MOX::ship[ship_idx];
            if (ship.d.ship_type != SHIP_TYPE_COMBAT || design_choice[ship.d.size] == KEEP_SHIPS) continue;
            const s_ship_design& design = MOX::player[player_idx].ship_designs[design_choice[ship.d.size]];
            const e_refit_status status = Ship_Status(ship_idx, &design);
            if (status != REFIT_READY) {
                ++plan->skipped[status];
                continue;
            }
            const int32_t cost = Refit_Cost_(ship_idx, &design);
            jobs.push_back(Refit_Job_(ship_idx, cost, sites, nullptr));
            candidates.push_back({ship_idx, -1, cost, 0, design});
        }

        std::vector<COLONY_WORK::s_assignment> assignments;
        COLONY_WORK::Assign_Jobs(sites, jobs, &assignments);
        for (size_t i = 0; i < candidates.size(); ++i) {
            if (assignments[i].site < 0) {
                ++plan->skipped[REFIT_NO_COLONY];
                continue;
            }
            candidates[i].colony_idx = sites[assignments[i].site].colony_idx;
            candidates[i].finish_turns = assignments[i].finish_turns;
            plan->refits.push_back(candidates[i]);
        }
    }

    int Carry_Out_Plan(const s_plan* plan) {
        int left_behind = 0;
        std::vector<bool> done(plan->refits.size());
        for (size_t i = 0; i < plan->refits.size(); ++i) {
            if (done[i]) continue;
            const int16_t star_idx = Colony_Star_(plan->refits[i].colony_idx);
            // Ships bound for the same star travel together.
            std::vector<int16_t> travelers;
            std::vector<size_t> group;
            for (size_t j = i; j < plan->refits.size(); ++j) {
                if (done[j] || Colony_Star_(plan->refits[j].colony_idx) != star_idx) continue;
                done[j] = true;
                group.push_back(j);
                if (!Is_Parked_At_(MOX::ship[plan->refits[j].ship_idx], star_idx)) {
                    travelers.push_back(plan->refits[j].ship_idx);
                }
            }
            bool sent = true;
            if (!travelers.empty()) {
                const size_t count = travelers.size();
                travelers.resize(MAX_SHIPS, -1);
                s_ship_move_info move_info = {};
                sent = count < MAX_SHIPS && SHIPMOVE::Apply_Player_Movement_Order(travelers.data(), star_idx, &move_info);
                if (!sent) left_behind += (int)count;
            }
            for (size_t j : group) {
                const s_planned_refit& refit = plan->refits[j];
                if (!sent && std::find(travelers.begin(), travelers.end(), refit.ship_idx) != travelers.end()) continue;
                std::erase_if(orders, [&](const s_order& order) { return order.ship_idx == refit.ship_idx; });
                orders.push_back({refit.ship_idx, MOX::colony[refit.colony_idx].planet, MOX::ship[refit.ship_idx].owner,
                    orion2re::lua::game::Ship_Generation(refit.ship_idx), refit.design});
            }
        }
        Start_Arrived_Refits_();
        COLCALC::Do_Player_Colony_Calculations(MOX::PLAYER_NUM);
        return left_behind;
    }

    const s_order* Find_Order(int16_t ship_idx) {
        for (const s_order& order : orders) {
            if (order.ship_idx == ship_idx && Is_Order_Alive_(order)) return &order;
        }
        return nullptr;
    }

    void Process_Turn() {
        std::erase_if(orders, [](const s_order& order) { return !Is_Order_Alive_(order); });
        for (size_t i = 0; i < orders.size();) {
            if (Redirect_(&orders[i])) {
                ++i;
                continue;
            }
            Add_Notice_(orders[i].owner, std::string(MOX::ship[orders[i].ship_idx].d.name) + " has no colony left that can refit it. The refit is canceled.");
            orders.erase(orders.begin() + (ptrdiff_t)i);
        }
        Start_Arrived_Refits_();
    }

    std::string Consume_Notice(int16_t player_idx) {
        std::string text;
        std::swap(text, notices[player_idx]);
        return text;
    }
} // namespace FLEET_REFIT
