#include "pch.h"

#include "doctest/doctest.h"
#include "fixtures/game_state.h"
#include "game/colony_work.h"
#include "game/fleet_create.h"
#include "game/fleet_refit.h"

namespace {
    constexpr int16_t NONE = COLONY_PRODUCTION_NONE;
    constexpr int16_t GOODS = COLONY_PRODUCTION_TRADE_GOODS;
    constexpr int16_t SPY = COLONY_PRODUCTION_SPY;

    int16_t Product_(int16_t ship_idx) { return COLBLDG::Colony_Production_From_Ship_Index(ship_idx); }

    // Two equal colonies, and two designs: 0 is a cruiser for 100 and 1 a battleship for 300.
    struct s_create_game {
        test::s_game_state game;

        s_create_game() {
            FLEET_REFIT::Reset();
            MOX::NUM_PLAYERS = 1;
            MOX::NUM_STARS = 2;
            MOX::planet_count = 2;
            MOX::NUM_COLONIES = 2;
            MOX::NUM_SHIPS = 0;
            game.players[0].objectives = PLAYER_OBJECTIVE_HUMAN;
            game.players[0].ship_range = 100;
            game.players[0].ship_speed = 2;
            for (int16_t i = 0; i < 2; ++i) {
                for (int slot = 0; slot < 5; ++slot) game.stars[i].planet_index[slot] = -1;
                game.stars[i].planet_index[0] = i;
                game.stars[i].has_colony = 1;
                game.planets[i].star_index = i;
                game.planets[i].colony_index = i;
                game.colonies[i].planet = i;
                game.colonies[i].n_pops = 1;
                game.colonies[i].production[ECON_INDUSTRY] = 50;
                Set_Queue_(i, {NONE, NONE, NONE, NONE, NONE, NONE, NONE});
            }
            Set_Design_(0, SHIP_SIZE_MEDIUM, 100);
            Set_Design_(1, SHIP_SIZE_LARGE, 300);
        }
        ~s_create_game() { FLEET_REFIT::Reset(); }

        void Set_Design_(int design_idx, int8_t size, int16_t cost) {
            s_ship_design& design = game.players[0].ship_designs[design_idx];
            strcpy(design.name, "Design");
            design.size = size;
            design.cost = cost;
        }

        void Set_Queue_(int colony_idx, const std::vector<int16_t>& queue) {
            for (int slot = 0; slot < 7; ++slot) game.colonies[colony_idx].producing[slot] = queue[slot];
        }

        std::vector<int16_t> Queue_(int colony_idx) {
            std::vector<int16_t> queue;
            for (int slot = 0; slot < 7; ++slot) queue.push_back((int16_t)game.colonies[colony_idx].producing[slot]);
            return queue;
        }

        FLEET_CREATE::s_plan Plan_(int first, int second) {
            const int counts[FLEET_CREATE::DESIGN_SLOTS] = {first, second};
            FLEET_CREATE::s_plan plan;
            FLEET_CREATE::Make_Plan(0, counts, &plan);
            return plan;
        }
    };
} // namespace

DOCTEST_TEST_CASE("An order is shared out and nothing already queued is lost") {
    s_create_game test;
    test.Set_Queue_(0, {SPY, GOODS, NONE, NONE, NONE, NONE, NONE});
    const auto plan = test.Plan_(2, 0);
    DOCTEST_REQUIRE(plan.builds.size() == 2);
    DOCTEST_CHECK(plan.no_colony == 0);
    DOCTEST_CHECK(plan.no_room == 0);
    DOCTEST_CHECK(plan.builds[0].colony_idx != plan.builds[1].colony_idx);
    DOCTEST_CHECK(plan.command_points == 2 * COLCALC::ship_command_points_usage[SHIP_SIZE_MEDIUM]);

    DOCTEST_CHECK(FLEET_CREATE::Carry_Out_Plan(0, &plan) == 2);
    DOCTEST_CHECK(test.Queue_(0) == std::vector<int16_t>{SPY, Product_(1), GOODS, NONE, NONE, NONE, NONE});
    DOCTEST_CHECK(test.Queue_(1) == std::vector<int16_t>{Product_(0), NONE, NONE, NONE, NONE, NONE, NONE});

    // The queue holds real ships, which are finished when the production is paid.
    DOCTEST_REQUIRE(MOX::NUM_SHIPS == 2);
    for (int16_t ship_idx = 0; ship_idx < 2; ++ship_idx) {
        const s_ship_data& ship = test.game.ships[ship_idx];
        DOCTEST_CHECK((int)ship.status == 6);
        DOCTEST_CHECK((int)ship.d.cost == 100);
        DOCTEST_CHECK((int)ship.location == plan.builds[ship_idx].colony_idx);
    }
}

DOCTEST_TEST_CASE("Large ships are only ordered where they can be built") {
    s_create_game test;
    auto plan = test.Plan_(1, 2);
    DOCTEST_CHECK(plan.builds.size() == 1);
    DOCTEST_CHECK(plan.no_colony == 2);

    test.game.colonies[1].buildings[BUILDING_STAR_BASE] = 1;
    plan = test.Plan_(1, 2);
    DOCTEST_REQUIRE(plan.builds.size() == 3);
    DOCTEST_CHECK(plan.no_colony == 0);
    DOCTEST_CHECK(plan.builds[0].colony_idx == 1);
    DOCTEST_CHECK(plan.builds[1].colony_idx == 1);
    DOCTEST_CHECK(plan.builds[2].colony_idx == 0);
}

DOCTEST_TEST_CASE("Ships that don't fit into the build queues are reported") {
    s_create_game test;
    const auto plan = test.Plan_(20, 0);
    DOCTEST_CHECK(plan.builds.size() == 14);
    DOCTEST_CHECK(plan.no_room == 6);
    DOCTEST_CHECK(FLEET_CREATE::Carry_Out_Plan(0, &plan) == 14);
    DOCTEST_CHECK(test.Plan_(1, 0).builds.empty());
}

DOCTEST_TEST_CASE("Ships being built already use up free command points") {
    s_create_game test;
    test.game.players[0].command_points = 10;
    test.game.players[0].command_points_used = 4;
    auto plan = test.Plan_(1, 0);
    DOCTEST_CHECK(plan.free_command_points == 6);
    FLEET_CREATE::Carry_Out_Plan(0, &plan);
    test.game.players[0].command_points = 10;
    test.game.players[0].command_points_used = 4;
    plan = test.Plan_(1, 0);
    DOCTEST_CHECK(plan.free_command_points == 6 - COLCALC::ship_command_points_usage[SHIP_SIZE_MEDIUM]);
}

DOCTEST_TEST_CASE("Empty design slots and support ships are not offered") {
    s_create_game test;
    DOCTEST_CHECK(FLEET_CREATE::Is_Design_Buildable(0, 0));
    DOCTEST_CHECK_FALSE(FLEET_CREATE::Is_Design_Buildable(0, 2));
    test.game.players[0].ship_designs[0].ship_type = SHIP_TYPE_OUTPOST;
    DOCTEST_CHECK_FALSE(FLEET_CREATE::Is_Design_Buildable(0, 0));
}
