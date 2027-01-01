#include "pch.h"

#include "fleet_refit.h"

// Kept apart from the rules so that saving, loading and moving ships don't depend on them.
namespace FLEET_REFIT {
    std::vector<s_order> orders;
    std::string notices[MAX_PLAYERS];

    void Cancel_Diverted(const int16_t* ship_list, int16_t destination_star_idx) {
        if (orders.empty()) return;
        for (int i = 0; i < MAX_SHIPS && ship_list[i] != -1; ++i) {
            std::erase_if(orders, [&](const s_order& order) {
                return order.ship_idx == ship_list[i] &&
                    MOX::planet[order.planet_idx].star_index != destination_star_idx;
            });
        }
    }

    void Reset() {
        orders.clear();
        for (std::string& notice : notices) notice.clear();
    }
} // namespace FLEET_REFIT
