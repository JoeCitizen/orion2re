#include "pch.h"

#include <cstring>
#include <random>
#include <string>

#include "doctest/doctest.h"

namespace {
    struct s_auto_design_fixture {
        s_player player{};
        s_current_design design{};
        s_player* saved_player = MOX::player;
        s_current_design* saved_design = MOX::design;
        int16_t saved_player_num = MOX::PLAYER_NUM;

        s_auto_design_fixture() {
            MOX::player = &player;
            MOX::design = &design;
            MOX::PLAYER_NUM = 0;
            strcpy(design.name, "Keeper");
        }

        ~s_auto_design_fixture() {
            MOX::player = saved_player;
            MOX::design = saved_design;
            MOX::PLAYER_NUM = saved_player_num;
        }

        void Research_(int32_t tech_app_id) {
            if (tech_app_id > 0) {
                player.tech_applications[tech_app_id] = TECH_RESEARCH_STATUS_RESEARCHED;
            }
        }

        void Research_Everything_() {
            for (int i = 1; i < TECH_APP_COUNT; ++i) {
                Research_(i);
            }
        }

        bool Is_Researched_(int32_t tech_app_id) const {
            return player.tech_applications[tech_app_id] == TECH_RESEARCH_STATUS_RESEARCHED;
        }

        void Design_(int16_t hull, DESIGN::AUTO_DESIGN purpose = DESIGN::AUTO_DESIGN_DEFENSE) {
            design.ship_size = (decltype(design.ship_size))hull;
            DESIGN::Auto_Design(purpose);
        }

        bool Has_(int16_t special) const {
            for (int i = 0; i < 8; ++i) {
                if (design.special_devices[i] == special) {
                    return true;
                }
            }
            return false;
        }

        int Weapons_(bool point_defense) const {
            int count = 0;
            for (int i = 0; i < 8; ++i) {
                if (((design.weapon_specials[i] & WEAPON_MOD_FLAG_POINT_DEFENSE) != 0) == point_defense) {
                    count += design.weapon_count[i];
                }
            }
            return count;
        }

        int Weapons_Of_Type_(int type) const {
            int count = 0;
            for (int i = 0; i < 8; ++i) {
                if (design.weapon_count[i] > 0 && TECHDATA::weapons[(int)design.weapon_type[i]].type == type) {
                    count += design.weapon_count[i];
                }
            }
            return count;
        }

        void Check_Legal_() const {
            DOCTEST_CHECK((int)design.space_used <= (int)design.hull_space);
            DOCTEST_CHECK(DESIGN::Total_Space_Used() <= DESIGN::Total_Design_Space());
            DOCTEST_CHECK(std::string(design.name) == "Keeper");
            for (int i = 0; i < 8; ++i) {
                const int type = design.weapon_type[i];
                DOCTEST_CHECK((type == WEAPON_NO_WEAPONS) == (design.weapon_count[i] == 0));
                if (type == WEAPON_NO_WEAPONS) {
                    continue;
                }
                const auto& weapon = TECHDATA::weapons[type];
                DOCTEST_CHECK(Is_Researched_(weapon.tech_app_id));
                DOCTEST_CHECK((int)design.weapon_count[i] >= 1);
                DOCTEST_CHECK((int)design.weapon_count[i] <= 99);
                const int level = DESIGN::Miniaturization_Level(0, (int16_t)weapon.tech_app_id);
                for (int mod = 0; mod < WEAPON_MOD_COUNT; ++mod) {
                    if (((design.weapon_specials[i] >> mod) & 1) != 0) {
                        DOCTEST_CHECK(((weapon.available_mods >> mod) & 1) != 0);
                        DOCTEST_CHECK(TECHDATA::weapon_modifications[mod].level <= level);
                    }
                }
            }
            for (int i = 0; i < 8; ++i) {
                const int special = design.special_devices[i];
                if (special == SPECIAL_NO_SPECIAL) {
                    continue;
                }
                DOCTEST_CHECK(Is_Researched_(TECHDATA::specials[special].tech_app_id));
                for (int j = 0; j < 8; ++j) {
                    DOCTEST_CHECK((i == j || design.special_devices[j] != special));
                }
                for (const int excluded : TECHDATA::specials[special].exclude) {
                    DOCTEST_CHECK((excluded <= 0 || excluded == special || !Has_((int16_t)excluded)));
                }
            }
        }
    };
}

DOCTEST_TEST_CASE("Auto design stays legal for any mix of technology and every hull") {
    std::mt19937 random(1);
    for (int percent : {5, 15, 30, 50, 75, 95, 100}) {
        for (int trial = 0; trial < 12; ++trial) {
            s_auto_design_fixture fixture;
            fixture.Research_(TECHDATA::drives[DRIVE_NUCLEAR_DRIVE].tech_app_id);
            for (int i = 1; i < TECH_APP_COUNT; ++i) {
                if ((int)(random() % 100) < percent) {
                    fixture.Research_(i);
                }
            }
            for (int16_t hull = 0; hull < SHIP_SIZE_COUNT; ++hull) {
                DOCTEST_CAPTURE(percent);
                DOCTEST_CAPTURE(trial);
                DOCTEST_CAPTURE(hull);
                fixture.Design_(hull, DESIGN::AUTO_DESIGN_DEFENSE);
                fixture.Check_Legal_();
                DOCTEST_CHECK(fixture.Weapons_Of_Type_(WEAPON_TYPE_BOMB) == 0);
                fixture.Design_(hull, DESIGN::AUTO_DESIGN_OFFENSE);
                fixture.Check_Legal_();
            }
        }
    }
}

DOCTEST_TEST_CASE("Auto design is repeatable and ignores the previous loadout") {
    s_auto_design_fixture fixture;
    fixture.Research_Everything_();
    fixture.Design_(SHIP_SIZE_HUGE);
    const s_current_design first = fixture.design;
    fixture.Design_(SHIP_SIZE_HUGE);
    DOCTEST_CHECK(memcmp(&first, &fixture.design, sizeof(first)) == 0);

    fixture.design.weapon_count[7] = 99;
    fixture.design.weapon_type[7] = WEAPON_DEATH_RAY;
    fixture.design.special_devices[7] = SPECIAL_DAMPER_FIELD;
    fixture.design.shield = SHIELD_NO_SHIELD;
    fixture.Design_(SHIP_SIZE_HUGE);
    DOCTEST_CHECK(memcmp(&first, &fixture.design, sizeof(first)) == 0);
}

DOCTEST_TEST_CASE("Auto design leaves weapons empty when none are researched") {
    s_auto_design_fixture fixture;
    fixture.Research_(TECHDATA::drives[DRIVE_NUCLEAR_DRIVE].tech_app_id);
    fixture.Design_(SHIP_SIZE_LARGE);
    fixture.Check_Legal_();
    DOCTEST_CHECK(fixture.Weapons_(false) == 0);
    DOCTEST_CHECK(fixture.Weapons_(true) == 0);
}

DOCTEST_TEST_CASE("Auto design fills the hull with guns and keeps room for point defense") {
    s_auto_design_fixture fixture;
    fixture.Research_Everything_();
    for (const int16_t hull : {SHIP_SIZE_LARGE, SHIP_SIZE_HUGE, SHIP_SIZE_TITAN, SHIP_SIZE_DOOM_STAR}) {
        DOCTEST_CAPTURE(hull);
        fixture.Design_(hull);
        DOCTEST_CHECK(fixture.Weapons_(false) > 0);
        DOCTEST_CHECK(fixture.Weapons_(true) > 0);
        DOCTEST_CHECK(fixture.Has_(SPECIAL_BATTLE_PODS));
        DOCTEST_CHECK(fixture.design.space_used * 100 >= fixture.design.hull_space * 95);
    }
}

DOCTEST_TEST_CASE("Offensive designs mix guns, missiles and bombs") {
    s_auto_design_fixture fixture;
    fixture.Research_(TECHDATA::drives[DRIVE_NUCLEAR_DRIVE].tech_app_id);
    fixture.Research_(TECHDATA::shields[SHIELD_CLASS_III_SHIELD].tech_app_id);
    fixture.Research_(TECHDATA::specials[SPECIAL_ECM_JAMMER].tech_app_id);
    for (const int weapon : {WEAPON_PHASOR, WEAPON_PULSON_MISSILE, WEAPON_ANTI_MATTER_TORP, WEAPON_FUSION_BOMB}) {
        fixture.Research_(TECHDATA::weapons[weapon].tech_app_id);
    }
    for (const int16_t hull : {SHIP_SIZE_LARGE, SHIP_SIZE_HUGE, SHIP_SIZE_TITAN, SHIP_SIZE_DOOM_STAR}) {
        DOCTEST_CAPTURE(hull);
        fixture.Design_(hull, DESIGN::AUTO_DESIGN_OFFENSE);
        DOCTEST_CHECK(fixture.Weapons_Of_Type_(WEAPON_TYPE_BEAM) > fixture.Weapons_(true));
        DOCTEST_CHECK(fixture.Weapons_Of_Type_(WEAPON_TYPE_MISSILE) + fixture.Weapons_Of_Type_(WEAPON_TYPE_TORPEDO) > 0);
        DOCTEST_CHECK(fixture.Weapons_Of_Type_(WEAPON_TYPE_BOMB) > 0);
    }

    fixture.Design_(SHIP_SIZE_MEDIUM, DESIGN::AUTO_DESIGN_OFFENSE);
    DOCTEST_CHECK(fixture.Weapons_(false) > fixture.Weapons_Of_Type_(WEAPON_TYPE_BOMB));
    DOCTEST_CHECK(fixture.Weapons_Of_Type_(WEAPON_TYPE_BOMB) > 0);
}

DOCTEST_TEST_CASE("Offensive designs bring a bomb on every hull with room for it and a gun") {
    s_auto_design_fixture fixture;
    fixture.Research_Everything_();
    for (int16_t hull = SHIP_SIZE_SMALL; hull <= SHIP_SIZE_DOOM_STAR; ++hull) {
        DOCTEST_CAPTURE(hull);
        fixture.Design_(hull, DESIGN::AUTO_DESIGN_OFFENSE);
        DOCTEST_CHECK(fixture.Weapons_Of_Type_(WEAPON_TYPE_BOMB) > 0);
        DOCTEST_CHECK(fixture.Weapons_(false) > fixture.Weapons_Of_Type_(WEAPON_TYPE_BOMB));
    }
}

DOCTEST_TEST_CASE("Defensive designs carry more guns than offensive ones and only one kind") {
    s_auto_design_fixture fixture;
    fixture.Research_(TECHDATA::drives[DRIVE_NUCLEAR_DRIVE].tech_app_id);
    for (const int weapon : {WEAPON_PHASOR, WEAPON_PULSON_MISSILE, WEAPON_FUSION_BOMB}) {
        fixture.Research_(TECHDATA::weapons[weapon].tech_app_id);
    }
    for (const int16_t hull : {SHIP_SIZE_LARGE, SHIP_SIZE_HUGE, SHIP_SIZE_TITAN, SHIP_SIZE_DOOM_STAR}) {
        DOCTEST_CAPTURE(hull);
        fixture.Design_(hull, DESIGN::AUTO_DESIGN_OFFENSE);
        const int offensive_main_guns = fixture.design.weapon_count[0];
        const int main_gun = fixture.design.weapon_type[0];
        fixture.Design_(hull, DESIGN::AUTO_DESIGN_DEFENSE);
        DOCTEST_CHECK((int)fixture.design.weapon_type[0] == main_gun);
        DOCTEST_CHECK((int)fixture.design.weapon_count[0] > offensive_main_guns);
        const bool has_beams = fixture.Weapons_Of_Type_(WEAPON_TYPE_BEAM) > fixture.Weapons_(true);
        DOCTEST_CHECK(has_beams != (fixture.Weapons_Of_Type_(WEAPON_TYPE_MISSILE) > 0));
        DOCTEST_CHECK(fixture.Weapons_Of_Type_(WEAPON_TYPE_BOMB) == 0);
    }
}

DOCTEST_TEST_CASE("Offensive designs never fit biological weapons") {
    s_auto_design_fixture fixture;
    fixture.Research_(TECHDATA::drives[DRIVE_NUCLEAR_DRIVE].tech_app_id);
    fixture.Research_(TECHDATA::weapons[WEAPON_LASER_CANNON].tech_app_id);
    fixture.Research_(TECHDATA::weapons[WEAPON_DEATH_SPORE].tech_app_id);
    fixture.Research_(TECHDATA::weapons[WEAPON_BIO_TERMINATOR].tech_app_id);
    fixture.Design_(SHIP_SIZE_HUGE, DESIGN::AUTO_DESIGN_OFFENSE);
    DOCTEST_CHECK(fixture.Weapons_Of_Type_(WEAPON_TYPE_BOMB) == 0);
    DOCTEST_CHECK(fixture.Weapons_Of_Type_(WEAPON_TYPE_BEAM) > 0);
}

DOCTEST_TEST_CASE("Auto design never mixes a damper field with a shield") {
    s_auto_design_fixture fixture;
    fixture.Research_(TECHDATA::drives[DRIVE_NUCLEAR_DRIVE].tech_app_id);
    fixture.Research_(TECHDATA::weapons[WEAPON_LASER_CANNON].tech_app_id);
    fixture.Research_(TECHDATA::specials[SPECIAL_DAMPER_FIELD].tech_app_id);
    fixture.Research_(TECHDATA::shields[SHIELD_CLASS_I_SHIELD].tech_app_id);
    fixture.Design_(SHIP_SIZE_HUGE);
    fixture.Check_Legal_();
    DOCTEST_CHECK(fixture.Has_(SPECIAL_DAMPER_FIELD));
    DOCTEST_CHECK((int)fixture.design.shield == SHIELD_NO_SHIELD);
}

DOCTEST_TEST_CASE("Auto design prefers the stronger of two researched beams") {
    s_auto_design_fixture fixture;
    fixture.Research_(TECHDATA::drives[DRIVE_NUCLEAR_DRIVE].tech_app_id);
    fixture.Research_(TECHDATA::weapons[WEAPON_LASER_CANNON].tech_app_id);
    fixture.Research_(TECHDATA::weapons[WEAPON_DISRUPTER].tech_app_id);
    fixture.Design_(SHIP_SIZE_HUGE);
    DOCTEST_CHECK((int)fixture.design.weapon_type[0] == WEAPON_DISRUPTER);
}
