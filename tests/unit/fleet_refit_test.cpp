#include "pch.h"

#include "doctest/doctest.h"
#include "fixtures/game_state.h"
#include "game/fleet_refit.h"

namespace {
    constexpr int8_t KEEP = FLEET_REFIT::KEEP_SHIPS;
    constexpr int8_t MEDIUM_SHIPS_TO_DESIGN_0[SHIP_SIZE_COUNT] = {KEEP, 0, KEEP, KEEP, KEEP, KEEP};

    // Three stars in a row with one colony each. Three medium ships wait at star 0.
    struct s_refit_game {
        test::s_game_state game;
        test::s_saved_value<int8_t> game_type{MOX::game_type};
        test::s_saved_value<std::vector<char>> strings{MOX::h_strings};

        s_refit_game() {
            FLEET_REFIT::Reset();
            MOX::h_strings = {'I', '\0'}; // Part of planet names.
            MOX::game_type = 0;
            MOX::NUM_PLAYERS = 2;
            MOX::NUM_STARS = 3;
            MOX::planet_count = 3;
            MOX::NUM_COLONIES = 3;
            MOX::NUM_SHIPS = 3;
            for (int i = 0; i < 2; ++i) {
                game.players[i].objectives = PLAYER_OBJECTIVE_HUMAN;
                game.players[i].ship_range = 100;
                game.players[i].ship_speed = 2;
            }
            for (int16_t i = 0; i < 3; ++i) {
                game.stars[i].x = (int16_t)(100 + i * 60);
                game.stars[i].y = 100;
                game.stars[i].wormhole_star_id = -1;
                for (int slot = 0; slot < 5; ++slot) game.stars[i].planet_index[slot] = -1;
                game.stars[i].planet_index[0] = i;
                game.stars[i].has_colony = 1;
                game.planets[i].star_index = i;
                game.planets[i].colony_index = i;
                game.colonies[i].planet = i;
                game.colonies[i].n_pops = 1;
                Set_Capacity_(i, 50);
                for (int slot = 0; slot < 7; ++slot) game.colonies[i].producing[slot] = COLONY_PRODUCTION_NONE;

                s_ship_data& ship = game.ships[i];
                snprintf(ship.d.name, sizeof(ship.d.name), "Ship %d", i);
                ship.d.size = SHIP_SIZE_MEDIUM;
                ship.officer_index = -1;
                ship.x = game.stars[0].x;
                ship.y = game.stars[0].y;
                game.generations[i] = 1;
            }
            s_ship_design& design = game.players[0].ship_designs[0];
            strcpy(design.name, "Newer");
            design.size = SHIP_SIZE_MEDIUM;
            design.armor_type = 1;
        }
        ~s_refit_game() { FLEET_REFIT::Reset(); }

        void Set_Capacity_(int colony, int capacity) { game.colonies[colony].production[ECON_INDUSTRY] = (uint8_t)capacity; }

        FLEET_REFIT::s_plan Plan_(const std::vector<int16_t>& ships) {
            FLEET_REFIT::s_plan plan;
            FLEET_REFIT::Make_Plan(ships, MEDIUM_SHIPS_TO_DESIGN_0, &plan);
            return plan;
        }

        // Orders one refit that only colony 1 can take.
        void Send_Ship_0_To_Colony_1_() {
            game.colonies[0].outpost_flag = 1;
            game.colonies[2].outpost_flag = 1;
            const auto plan = Plan_({0});
            DOCTEST_REQUIRE(plan.refits.size() == 1);
                DOCTEST_REQUIRE(FLEET_REFIT::Carry_Out_Plan(&plan) == 0);
            DOCTEST_REQUIRE(FLEET_REFIT::orders.size() == 1);
            DOCTEST_REQUIRE(FLEET_REFIT::orders[0].planet_idx == 1);
        }

        void Arrive_(int ship, int16_t star) {
            SHIPMOVE::Make_Ship_Arrive_At_Star(&game.ships[ship], star);
        }
    };
} // namespace

DOCTEST_TEST_CASE("A fleet spreads over the colonies and the local refit starts at once") {
    s_refit_game test;
    const auto plan = test.Plan_({0, 1, 2});
    DOCTEST_REQUIRE(plan.refits.size() == 3);
    std::vector<int16_t> colonies;
    for (const auto& refit : plan.refits) colonies.push_back(refit.colony_idx);
    std::sort(colonies.begin(), colonies.end());
    DOCTEST_CHECK(colonies == std::vector<int16_t>{0, 1, 2});

    DOCTEST_CHECK(FLEET_REFIT::Carry_Out_Plan(&plan) == 0);
    DOCTEST_CHECK(FLEET_REFIT::orders.size() == 2);
    for (const auto& refit : plan.refits) {
        s_ship_data& ship = test.game.ships[refit.ship_idx];
        if (refit.colony_idx == 0) {
            DOCTEST_CHECK((int)ship.status == 4);
            DOCTEST_CHECK(std::string(ship.d.name) == "Newer");
            DOCTEST_CHECK((int)test.game.colonies[0].producing[0] == COLBLDG::Colony_Production_From_Ship_Index(refit.ship_idx));
        } else {
            DOCTEST_CHECK(SHIPMOVE::Ship_Is_Moving(&ship));
            DOCTEST_CHECK(SHIPMOVE::Ship_Destination_Star(&ship) == refit.colony_idx);
            DOCTEST_CHECK((int)test.game.colonies[refit.colony_idx].producing[0] == COLONY_PRODUCTION_NONE);
        }
    }
}

DOCTEST_TEST_CASE("Ships that can't or needn't be refitted are left alone") {
    s_refit_game test;
    test.game.ships[0].d.previous_owner = 1;
    test.game.ships[1].d.picture_num = 44;
    test.game.ships[2].d.armor_type = 1;
    const auto plan = test.Plan_({0, 1, 2});
    DOCTEST_CHECK(plan.refits.empty());
    DOCTEST_CHECK(plan.skipped[FLEET_REFIT::REFIT_CAPTURED] == 1);
    DOCTEST_CHECK(plan.skipped[FLEET_REFIT::REFIT_SPECIAL_SHIP] == 1);
    DOCTEST_CHECK(plan.skipped[FLEET_REFIT::REFIT_UP_TO_DATE] == 1);
}

DOCTEST_TEST_CASE("Large ships only go to colonies with an orbital base") {
    s_refit_game test;
    for (auto& ship : test.game.ships) ship.d.size = SHIP_SIZE_HUGE;
    test.game.players[0].ship_designs[0].size = SHIP_SIZE_HUGE;
    int8_t choice[SHIP_SIZE_COUNT] = {KEEP, KEEP, KEEP, KEEP, KEEP, KEEP};
    choice[SHIP_SIZE_HUGE] = 0;
    const int16_t ships[] = {0, 1, 2};
    FLEET_REFIT::s_plan plan;
    FLEET_REFIT::Make_Plan(ships, choice, &plan);
    DOCTEST_CHECK(plan.skipped[FLEET_REFIT::REFIT_NO_COLONY] == 3);

    test.game.colonies[2].buildings[BUILDING_STAR_BASE] = 1;
    FLEET_REFIT::Make_Plan(ships, choice, &plan);
    DOCTEST_REQUIRE(plan.refits.size() == 3);
    for (const auto& refit : plan.refits) DOCTEST_CHECK(refit.colony_idx == 2);
}

DOCTEST_TEST_CASE("The refit starts when the ship arrives, with the design chosen at the time") {
    s_refit_game test;
    test.Send_Ship_0_To_Colony_1_();
    strcpy(test.game.players[0].ship_designs[0].name, "Changed");
    FLEET_REFIT::Process_Turn();
    DOCTEST_CHECK(FLEET_REFIT::orders.size() == 1);
    DOCTEST_CHECK((int)test.game.colonies[1].producing[0] == COLONY_PRODUCTION_NONE);

    test.Arrive_(0, 1);
    FLEET_REFIT::Process_Turn();
    DOCTEST_CHECK(FLEET_REFIT::orders.empty());
    DOCTEST_CHECK((int)test.game.ships[0].status == 4);
    DOCTEST_CHECK(std::string(test.game.ships[0].d.name) == "Newer");
    DOCTEST_CHECK((int)test.game.colonies[1].producing[0] == COLBLDG::Colony_Production_From_Ship_Index(0));
    DOCTEST_CHECK(FLEET_REFIT::Consume_Notice(0).empty());
}

DOCTEST_TEST_CASE("A ship waits for room in a full build queue") {
    s_refit_game test;
    test.Send_Ship_0_To_Colony_1_();
    test.Arrive_(0, 1);
    for (int slot = 0; slot < 7; ++slot) test.game.colonies[1].producing[slot] = COLONY_PRODUCTION_SPY;
    FLEET_REFIT::Process_Turn();
    DOCTEST_CHECK(FLEET_REFIT::orders.size() == 1);
    DOCTEST_CHECK((int)test.game.ships[0].status == 0);
    test.game.colonies[1].producing[6] = COLONY_PRODUCTION_NONE;
    FLEET_REFIT::Process_Turn();
    DOCTEST_CHECK(FLEET_REFIT::orders.empty());
    DOCTEST_CHECK((int)test.game.colonies[1].producing[6] == COLBLDG::Colony_Production_From_Ship_Index(0));
}

DOCTEST_TEST_CASE("Losing the colony sends the ship to another one") {
    s_refit_game test;
    test.Send_Ship_0_To_Colony_1_();
    test.Arrive_(0, 1);
    test.game.colonies[1].owner = 1;
    test.game.colonies[2].outpost_flag = 0;
    FLEET_REFIT::Process_Turn();
    DOCTEST_REQUIRE(FLEET_REFIT::orders.size() == 1);
    DOCTEST_CHECK(FLEET_REFIT::orders[0].planet_idx == 2);
    DOCTEST_CHECK(SHIPMOVE::Ship_Destination_Star(&test.game.ships[0]) == 2);
    DOCTEST_CHECK(FLEET_REFIT::Consume_Notice(0).find("will now be refitted") != std::string::npos);

    test.game.colonies[2].owner = 1;
    test.Arrive_(0, 2);
    FLEET_REFIT::Process_Turn();
    DOCTEST_CHECK(FLEET_REFIT::orders.empty());
    DOCTEST_CHECK((int)test.game.ships[0].status == 0);
    DOCTEST_CHECK(FLEET_REFIT::Consume_Notice(0).find("canceled") != std::string::npos);
}

DOCTEST_TEST_CASE("A ship that was driven off goes back to its colony") {
    s_refit_game test;
    test.Send_Ship_0_To_Colony_1_();
    test.Arrive_(0, 2);
    FLEET_REFIT::Process_Turn();
    DOCTEST_CHECK(FLEET_REFIT::orders.size() == 1);
    DOCTEST_CHECK(SHIPMOVE::Ship_Destination_Star(&test.game.ships[0]) == 1);
}

DOCTEST_TEST_CASE("Orders end with their ship") {
    for (int change = 0; change < 3; ++change) {
        s_refit_game test;
        test.Send_Ship_0_To_Colony_1_();
        if (change == 0) test.game.ships[0].status = 5;
        if (change == 1) test.game.ships[0].owner = 1;
        if (change == 2) test.game.generations[0] = 2; // A different ship now uses the slot.
        DOCTEST_CHECK(FLEET_REFIT::Find_Order(0) == nullptr);
        FLEET_REFIT::Process_Turn();
        DOCTEST_CHECK(FLEET_REFIT::orders.empty());
    }
}

DOCTEST_TEST_CASE("Sending a ship somewhere else cancels its refit") {
    s_refit_game test;
    test.Send_Ship_0_To_Colony_1_();
    int16_t ship_list[MAX_SHIPS];
    std::fill(std::begin(ship_list), std::end(ship_list), (int16_t)-1);
    ship_list[0] = 0;
    s_ship_move_info move_info = {};
    DOCTEST_REQUIRE(SHIPMOVE::Apply_Player_Movement_Order(ship_list, 1, &move_info));
    DOCTEST_CHECK(FLEET_REFIT::orders.size() == 1);
    DOCTEST_REQUIRE(SHIPMOVE::Apply_Player_Movement_Order(ship_list, 2, &move_info));
    DOCTEST_CHECK(FLEET_REFIT::orders.empty());
}

DOCTEST_TEST_CASE("Refits on their way count as work for their colony") {
    s_refit_game test;
    test.game.colonies[0].outpost_flag = 1;
    test.Set_Capacity_(1, 60);
    auto plan = test.Plan_({0});
    DOCTEST_REQUIRE(plan.refits[0].colony_idx == 1);
    FLEET_REFIT::Carry_Out_Plan(&plan);
    test.Set_Capacity_(1, 60);
    test.Set_Capacity_(2, 50);
    plan = test.Plan_({1});
    DOCTEST_REQUIRE(plan.refits.size() == 1);
    DOCTEST_CHECK(plan.refits[0].colony_idx == 2);

    // A new plan for the same ship replaces its old order.
    plan = test.Plan_({0});
    DOCTEST_REQUIRE(plan.refits.size() == 1);
    DOCTEST_CHECK(plan.refits[0].colony_idx == 1);
    FLEET_REFIT::Carry_Out_Plan(&plan);
    DOCTEST_CHECK(FLEET_REFIT::orders.size() == 1);
}
