#include "pch.h"

#include "doctest/doctest.h"
#include "fixtures/game_state.h"
#include "game/colony_work.h"
#include "game/one_turn_builds.h"

namespace {
    using COLONY_WORK::s_assignment;
    using COLONY_WORK::s_job;
    using COLONY_WORK::s_site;

    std::vector<s_assignment> Assign_(const std::vector<s_site>& sites, const std::vector<s_job>& jobs) {
        std::vector<s_assignment> result;
        COLONY_WORK::Assign_Jobs(sites, jobs, &result);
        return result;
    }

    std::vector<int16_t> Queue_(const s_colony& colony) {
        std::vector<int16_t> queue;
        for (int i = 0; i < 7; ++i) queue.push_back((int16_t)colony.producing[i]);
        return queue;
    }
} // namespace

DOCTEST_TEST_CASE("Jobs go to idle colonies first and then to the most productive") {
    const std::vector<s_site> sites = {{0, false, 90, 90}, {1, true, 20, 0}, {2, true, 30, 0}};
    const auto result = Assign_(sites, {{60, {0, 0, 0}}, {60, {0, 0, 0}}, {60, {0, 0, 0}}});
    DOCTEST_CHECK(result[0].site == 2);
    DOCTEST_CHECK(result[0].finish_turns == 2);
    DOCTEST_CHECK(result[1].site == 1);
    DOCTEST_CHECK(result[1].finish_turns == 3);
    DOCTEST_CHECK(result[2].site == 0);
    DOCTEST_CHECK(result[2].finish_turns == 2);
}

DOCTEST_TEST_CASE("The most expensive job gets the best colony whatever the order") {
    const auto result = Assign_({{0, true, 10, 0}, {1, true, 50, 0}}, {{20, {0, 0}}, {200, {0, 0}}});
    DOCTEST_CHECK(result[1].site == 1);
    DOCTEST_CHECK(result[0].site == 0);
}

DOCTEST_TEST_CASE("An idle colony that would take far too long is passed over") {
    // The idle colony needs 300 turns, the busy one 5.
    DOCTEST_CHECK(Assign_({{0, true, 1, 0}, {1, false, 100, 200}}, {{300, {0, 0}}})[0].site == 1);
    // The bigger idle colony is 30 turns away.
    DOCTEST_CHECK(Assign_({{0, true, 100, 0}, {1, true, 50, 0}}, {{100, {30, 1}}})[0].site == 1);
}

DOCTEST_TEST_CASE("A job that no colony can do is left unassigned") {
    DOCTEST_CHECK(Assign_({{0, true, 10, 0}}, {{10, {-1}}})[0].site == -1);
    DOCTEST_CHECK(Assign_({}, {{10, {}}})[0].site == -1);
}

DOCTEST_TEST_CASE("New builds need a free queue slot") {
    std::vector<s_assignment> result;
    const s_job job = {100, {0, 0}};
    COLONY_WORK::Assign_To_Queues({{0, true, 100, 0, 1}, {1, false, 10, 0, 2}}, {job, job, job, job}, &result);
    DOCTEST_CHECK(result[0].site == 0);
    DOCTEST_CHECK(result[1].site == 1);
    DOCTEST_CHECK(result[2].site == 1);
    DOCTEST_CHECK(result[3].site == -1);
}

DOCTEST_TEST_CASE("Idle colonies come first unless the whole order would suffer") {
    std::vector<s_assignment> result;
    // Both need 10 turns.
    COLONY_WORK::Assign_To_Queues({{0, false, 50, 400, 6}, {1, true, 10, 0, 7}}, {{100, {0, 0}}}, &result);
    DOCTEST_CHECK(result[0].site == 1);
    // Here it needs 20 turns.
    COLONY_WORK::Assign_To_Queues({{0, false, 50, 400, 6}, {1, true, 5, 0, 7}}, {{100, {0, 0}}}, &result);
    DOCTEST_CHECK(result[0].site == 0);
}

DOCTEST_TEST_CASE("A large order is finished about as soon as the colonies allow") {
    std::vector<s_assignment> result;
    const s_job job = {100, {0, 0, 0}};
    COLONY_WORK::Assign_To_Queues({{0, true, 50, 0, 7}, {1, true, 25, 0, 7}, {2, false, 25, 0, 7}}, std::vector<s_job>(8, job), &result);
    int32_t finish = 0;
    for (const s_assignment& assignment : result) {
        DOCTEST_CHECK(assignment.site >= 0);
        finish = std::max(finish, assignment.finish_turns);
    }
    DOCTEST_CHECK(finish == 8);
}

DOCTEST_TEST_CASE("Colonies that can't work are not listed") {
    test::s_game_state game;
    MOX::NUM_PLAYERS = 2;
    MOX::NUM_COLONIES = 6;
    MOX::NUM_STARS = 2;
    MOX::planet_count = 6;
    for (int16_t i = 0; i < 6; ++i) {
        game.colonies[i].planet = i;
        game.colonies[i].production[ECON_INDUSTRY] = 20;
        game.colonies[i].maintenance[ECON_INDUSTRY] = 5;
        for (int slot = 0; slot < 7; ++slot) game.colonies[i].producing[slot] = COLONY_PRODUCTION_NONE;
    }
    game.colonies[1].owner = 1;
    game.colonies[2].outpost_flag = 1;
    game.planets[3].star_index = 1;
    game.stars[1].blockaded = 1;
    game.colonies[4].production[ECON_INDUSTRY] = 5;
    game.colonies[5].producing[0] = COLONY_PRODUCTION_TRADE_GOODS;

    std::vector<s_site> sites;
    COLONY_WORK::Find_Sites(0, &sites);
    DOCTEST_REQUIRE(sites.size() == 2);
    DOCTEST_CHECK(sites[0].colony_idx == 0);
    DOCTEST_CHECK(sites[0].capacity == 15);
    DOCTEST_CHECK(sites[0].idle);
    DOCTEST_CHECK(sites[1].colony_idx == 5);
    DOCTEST_CHECK(sites[1].idle); // Trade goods are only a filler.
    DOCTEST_CHECK(sites[1].backlog == 0);
    DOCTEST_CHECK(sites[0].free_slots == 7);
    DOCTEST_CHECK(sites[1].free_slots == 6);
}

DOCTEST_TEST_CASE("New work goes behind real projects and ahead of endless ones") {
    test::s_game_state game;
    constexpr int16_t NONE = COLONY_PRODUCTION_NONE;
    constexpr int16_t TRADE = COLONY_PRODUCTION_TRADE_GOODS;
    constexpr int16_t REPEAT = COLONY_PRODUCTION_REPEAT;
    constexpr int16_t SPY = COLONY_PRODUCTION_SPY;
    constexpr int16_t FREIGHTERS = COLONY_PRODUCTION_FREIGHTERS;
    constexpr int16_t NEW = COLONY_PRODUCTION_TRANSPORT_SHIP;
    s_colony& colony = game.colonies[0];
    const auto add = [&](const std::vector<int16_t>& queue) {
        for (int slot = 0; slot < 7; ++slot) colony.producing[slot] = queue[slot];
        return COLONY_WORK::Add_To_Queue(0, NEW);
    };

    DOCTEST_CHECK(add({NONE, NONE, NONE, NONE, NONE, NONE, NONE}));
    DOCTEST_CHECK(Queue_(colony) == std::vector<int16_t>{NEW, NONE, NONE, NONE, NONE, NONE, NONE});
    DOCTEST_CHECK(add({SPY, TRADE, NONE, NONE, NONE, NONE, NONE}));
    DOCTEST_CHECK(Queue_(colony) == std::vector<int16_t>{SPY, NEW, TRADE, NONE, NONE, NONE, NONE});
    DOCTEST_CHECK(add({FREIGHTERS, SPY, REPEAT, NONE, NONE, NONE, NONE}));
    DOCTEST_CHECK(Queue_(colony) == std::vector<int16_t>{FREIGHTERS, NEW, SPY, REPEAT, NONE, NONE, NONE});

    const std::vector<int16_t> full(7, SPY);
    DOCTEST_CHECK_FALSE(add(full));
    DOCTEST_CHECK(Queue_(colony) == full);

    colony.bought_outright = 1;
    DOCTEST_CHECK_FALSE(add({SPY, REPEAT, NONE, NONE, NONE, NONE, NONE}));
    DOCTEST_CHECK(add({SPY, NONE, NONE, NONE, NONE, NONE, NONE}));
}

DOCTEST_TEST_CASE("With one-turn builds each job takes a turn whatever it costs") {
    test::s_game_state game;
    MOX::NUM_PLAYERS = 1;
    MOX::NUM_COLONIES = 2;
    MOX::NUM_STARS = 1;
    MOX::planet_count = 2;
    MOX::game_type = 0;
    game.players[0].objectives = PLAYER_OBJECTIVE_HUMAN;
    for (int16_t i = 0; i < 2; ++i) {
        game.colonies[i].planet = i;
        for (int slot = 0; slot < 7; ++slot) game.colonies[i].producing[slot] = COLONY_PRODUCTION_NONE;
    }
    game.colonies[1].producing[0] = COLONY_PRODUCTION_SPY;
    game.colonies[1].producing[1] = COLONY_PRODUCTION_FREIGHTERS;

    std::vector<s_site> sites;
    COLONY_WORK::Find_Sites(0, &sites);
    DOCTEST_CHECK(sites.empty()); // Neither colony has any production.

    ONE_TURN_BUILDS::enabled = true;
    COLONY_WORK::Find_Sites(0, &sites);
    ONE_TURN_BUILDS::enabled = false;
    DOCTEST_REQUIRE(sites.size() == 2);
    DOCTEST_CHECK(sites[1].backlog == 2);

    std::vector<s_assignment> result;
    COLONY_WORK::Assign_To_Queues(sites, std::vector<s_job>(4, {900, {0, 0}}), &result);
    int32_t finish = 0;
    for (const s_assignment& assignment : result) {
        DOCTEST_CHECK(assignment.site >= 0);
        finish = std::max(finish, assignment.finish_turns);
    }
    DOCTEST_CHECK(finish == 3); // Three at the empty colony, one behind the spy and the freighters.

    COLONY_WORK::Assign_Jobs(sites, {{900, {4, -1}}}, &result);
    DOCTEST_CHECK(result[0].finish_turns == 5); // The ship arrives after four turns.
}
