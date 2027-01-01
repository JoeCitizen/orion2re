#include "pch.h"
#include "game/cmbtfir2.h"

// Automatic ship design for the Design Dock.
//
// A design is rated as (damage dealt) x (damage survived), both measured against a
// mirror opponent: a ship of the same hull built with the player's own technology,
// one shield class ahead.
// Nothing here reads rival empires, so the result cannot leak unscouted information.
// All combat figures come from the live tech and combat tables, so mods are respected.
//
// Defensive designs put all they can into fighting ships. Offensive designs have to beat
// both the fleet and the planet behind it, so they also carry bombs and a second battery
// of the other kind (beams are weakened by range and beam defense, missiles and torpedoes
// by jammers and point defense).
namespace DESIGN {
    namespace {
        // Length of the exchange used to weigh burst fire, ammunition, recharge and repair.
        constexpr int32_t BATTLE_TURNS = 4;
        constexpr double MISSILE_THREAT_SHARE = 0.3;
        constexpr double MISSILE_INTERCEPTED_SHARE = 0.3;
        constexpr double MINIMUM_DAMAGE_TAKEN = 0.05;
        constexpr int32_t POINT_DEFENSE_SPACE_PERCENT = 10;
        constexpr int32_t BOMB_SPACE_PERCENT = 25;
        constexpr int32_t SECOND_BATTERY_SPACE_PERCENT = 20;
        // Where a share is too small for even one weapon, one is fitted anyway within these limits.
        constexpr int32_t SINGLE_BOMB_SPACE_PERCENT = 50;
        constexpr int32_t SINGLE_POINT_DEFENSE_SPACE_PERCENT = 20;
        // A second battery weaker than this, for its space, would be dead weight.
        constexpr double SECOND_BATTERY_MINIMUM_EFFICIENCY = 0.05;
        constexpr int16_t MAX_WEAPONS_PER_SLOT = 99;
        constexpr int16_t ENGAGEMENT_RANGES[] = {1, 3, 5};

        // Specials with a direct effect on a fleet battle. Boarding, scouting, fuel and
        // movement equipment is a question of mission rather than strength, so the
        // player adds those by hand. Battle Pods only add space and are always fitted.
        constexpr int16_t COMBAT_SPECIALS[] = {
            SPECIAL_ACHILLES_TARGETING_UNIT,
            SPECIAL_AUGMENTED_ENGINES,
            SPECIAL_AUTOMATED_REPAIR_UNIT,
            SPECIAL_BATTLE_SCANNER,
            SPECIAL_CLOAKING_DEVICE,
            SPECIAL_DAMPER_FIELD,
            SPECIAL_DISPLACEMENT_DEVICE,
            SPECIAL_ECM_JAMMER,
            SPECIAL_ENERGY_ABSORBER,
            SPECIAL_FAST_MISSILE_RACKS,
            SPECIAL_HARD_SHIELDS,
            SPECIAL_HEAVY_ARMOR,
            SPECIAL_HIGH_ENERGY_FOCUS,
            SPECIAL_HYPER_X_CAPACITORS,
            SPECIAL_INERTIAL_NULLIFIER,
            SPECIAL_INERTIAL_STABILIZER,
            SPECIAL_LIGHTNING_FIELD,
            SPECIAL_MULTI_PHASED_SHIELDS,
            SPECIAL_MULTI_WAVE_ECM_JAMMER,
            SPECIAL_PHASING_CLOAK,
            SPECIAL_RANGEMASTER_UNIT,
            SPECIAL_REFLECTION_FIELD,
            SPECIAL_REINFORCED_HULL,
            SPECIAL_SHIELD_CAPACITOR,
            SPECIAL_STRUCTURAL_ANALYZER,
            SPECIAL_TIME_WARP_FACILITATOR,
            SPECIAL_WIDE_AREA_JAMMER,
        };

        struct s_mirror_opponent {
            double armor;
            double structure;
            double shield;
            int32_t shield_class;
            int32_t beam_attack;
            int32_t beam_defense;
            int32_t missile_evasion;
            int16_t beam;
            int16_t missile;
            bool blocks_armor_piercing;
            bool blocks_shield_piercing;
        };

        struct s_weapon_choice {
            int16_t type;
            int16_t arc;
            int16_t ammo;
            uint16_t mods;
            int32_t count;
            int32_t unit_space;
            int32_t unit_cost;
            double firepower;
        };

        struct s_loadout {
            s_weapon_choice main;
            s_weapon_choice second;
            s_weapon_choice bombs;
            s_weapon_choice point_defense;
            bool needs_bomb; // No special may take the place of the last bomb.
        };

        bool Is_Researched(int16_t tech_app_id) {
            return tech_app_id > 0 &&
                MOX::player[MOX::PLAYER_NUM].tech_applications[tech_app_id] == TECH_RESEARCH_STATUS_RESEARCHED;
        }

        bool Special_Is_Researched(int16_t special_idx) {
            return Is_Researched((int16_t)TECHDATA::specials[special_idx].tech_app_id);
        }

        bool Has_Special(int16_t special_idx) {
            return Current_Design_Has_Special_System(MOX::design, special_idx) != 0;
        }

        bool Special_Can_Be_Added(int16_t special_idx) {
            if (!Special_Is_Researched(special_idx) || Has_Special(special_idx)) {
                return false;
            }
            for (const int16_t excluded : TECHDATA::specials[special_idx].exclude) {
                if (excluded > 0 && Has_Special(excluded)) {
                    return false;
                }
            }
            const bool needs_shield = special_idx == SPECIAL_HARD_SHIELDS ||
                special_idx == SPECIAL_MULTI_PHASED_SHIELDS || special_idx == SPECIAL_SHIELD_CAPACITOR;
            return !needs_shield || MOX::design->shield != SHIELD_NO_SHIELD;
        }

        void Clear_Weapons_() {
            s_current_design* design = MOX::design;
            for (int i = 0; i < 8; ++i) {
                design->weapon_type[i] = WEAPON_NO_WEAPONS;
                design->weapon_count[i] = 0;
                design->weapon_firing_arc[i] = WEAPON_FIRING_ARC_NONE;
                design->weapon_specials[i] = 0;
                design->weapon_ammo[i] = 0;
                design->weapon_cost[i] = 0;
                design->weapon_space[i] = 0;
            }
        }

        void Clear_Specials_() {
            s_current_design* design = MOX::design;
            for (int i = 0; i < 8; ++i) {
                design->special_devices[i] = SPECIAL_NO_SPECIAL;
                design->special_device_cost[i] = 0;
                design->special_device_space[i] = 0;
            }
        }

        // Space left once the drive, shield and specials currently on the design are paid for.
        int32_t Free_Space() {
            Design_Template_Space_Requirements(MOX::PLAYER_NUM);
            return Total_Design_Space() - Total_Space_Used();
        }

        // Mean damage of one shot past the target's per-hit shield reduction, following
        // the roll in CMBTFIRE::Fire_Beam_Weapon.
        double Average_Beam_Hit(int32_t min_damage, int32_t max_damage, int32_t hit_chance, int32_t threshold, int32_t shield_class, bool always_hits) {
            threshold = std::clamp(threshold, 0, 95);
            int64_t total = 0;
            for (int32_t die = 1; die <= 100; ++die) {
                const int32_t roll = (always_hits || die > 95) ? 100 : std::min(100, die + hit_chance);
                if (roll < threshold) {
                    continue;
                }
                int32_t damage = min_damage;
                if (max_damage > min_damage) {
                    damage += (roll - threshold) * (max_damage - min_damage + 1) / (100 - threshold);
                    damage = std::min(damage, max_damage);
                }
                total += std::max(0, damage - shield_class);
            }
            return (double)total / 100.0;
        }

        // Converts damage that gets past the shield's per-hit reduction into progress
        // towards destroying the opponent, crediting weapons that skip a layer.
        double Kill_Progress(const s_mirror_opponent* opponent, double damage, int32_t facings, bool skips_shield, bool skips_armor, double hull_multiplier, double structure_multiplier) {
            const double total = opponent->shield + opponent->armor + opponent->structure;
            const double required = (skips_shield ? 0.0 : opponent->shield * facings) +
                (skips_armor ? 0.0 : opponent->armor / hull_multiplier) +
                opponent->structure / (hull_multiplier * structure_multiplier);
            return required > 0.0 ? damage * facings * total / required : 0.0;
        }

        double Beam_Firepower(const s_mirror_opponent* opponent, int16_t weapon_idx, uint16_t mods) {
            const s_tech_weapon_data& weapon = TECHDATA::weapons[weapon_idx];
            if ((weapon.natural_mods & WEAPON_NATURAL_FLAG_ANTI_SHIELD) != 0) {
                return 0.0;
            }

            const bool continuous = (mods & WEAPON_MOD_FLAG_CONTINUOUS) != 0 ||
                (weapon.natural_mods & WEAPON_NATURAL_FLAG_CONTINUOUS) != 0;
            const bool no_dissipation = (mods & WEAPON_MOD_FLAG_NO_RANGE_DISSIPATION) != 0 ||
                (weapon.natural_mods & WEAPON_NATURAL_FLAG_NO_RANGE_DISSIPATION) != 0;
            const bool enveloping = (mods & WEAPON_MOD_FLAG_ENVELOPING) != 0 ||
                (weapon.natural_mods & WEAPON_NATURAL_FLAG_ENVELOPING) != 0;
            const bool skips_shield = !opponent->blocks_shield_piercing &&
                ((mods & WEAPON_MOD_FLAG_SHIELD_PIERCING) != 0 ||
                    (weapon.natural_mods & WEAPON_NATURAL_FLAG_IGNORES_SHIELDS) != 0);
            // Heavy Armor and Xentronium stop armor-piercing shots but not the Achilles unit.
            const bool skips_armor = Has_Special(SPECIAL_ACHILLES_TARGETING_UNIT) ||
                ((mods & WEAPON_MOD_FLAG_ARMOR_PIERCING) != 0 && !opponent->blocks_armor_piercing);
            const bool auto_fire = (mods & WEAPON_MOD_FLAG_AUTO_FIRE) != 0;

            const CMBTFIRE::s_mount_damage& mount = CMBTFIRE::mount_dmg[Has_Special(SPECIAL_HIGH_ENERGY_FOCUS)
                    ? CMBTFIRE::HIGH_ENERGY_FOCUS_PRESENT
                    : CMBTFIRE::HIGH_ENERGY_FOCUS_ABSENT];

            int32_t hit_chance = opponent->beam_attack - opponent->beam_defense +
                MOX::player[MOX::PLAYER_NUM].traits[TRAIT_SHIP_ATTACK];
            if (Has_Special(SPECIAL_BATTLE_SCANNER)) {
                hit_chance += CMBTFIR2::combat_bonus.battle_scanner_beam_offense;
            }
            hit_chance += (continuous ? 25 : 0) - (auto_fire ? 20 : 0);

            double damage = 0.0;
            for (const int16_t range : ENGAGEMENT_RANGES) {
                int32_t effective_range = range;
                int32_t damage_percent = mount.nomod;
                int32_t range_to_hit = 0;
                if ((mods & WEAPON_MOD_FLAG_HEAVY_MOUNT) != 0) {
                    effective_range = range / 2;
                    damage_percent = mount.heavy;
                } else if ((mods & WEAPON_MOD_FLAG_POINT_DEFENSE) != 0) {
                    effective_range = std::min(range * 2, 8);
                    damage_percent = mount.pd;
                    range_to_hit = 25;
                }

                int32_t range_penalty = MOX::ranged_to_hit_penalty[Has_Special(SPECIAL_RANGEMASTER_UNIT) ? effective_range / 3 : effective_range];
                if ((weapon.natural_mods & WEAPON_NATURAL_FLAG_DOUBLE_RANGE_PENALTY) != 0 && CMBTFIRE::double_range_accuracy_penalty != 0) {
                    range_penalty *= 2;
                }
                range_to_hit += range_penalty;
                if (!no_dissipation) {
                    damage_percent += MOX::ranged_damage_penalty[effective_range] * (CMBTFIRE::double_range_damage_penalty != 0 ? 2 : 1);
                }
                damage_percent = std::max(0, damage_percent);

                int32_t threshold = CMBTFIRE::hit_threshold_fixed_value;
                int32_t range_hit_chance = hit_chance;
                if (CMBTFIRE::simplified_beam_formula != 0) {
                    range_hit_chance += range_to_hit;
                } else {
                    threshold -= range_to_hit;
                }

                const int32_t min_damage = std::max(1, (weapon.min_damage * damage_percent + 50) / 100);
                const int32_t max_damage = std::max(min_damage, (weapon.max_damage * damage_percent + 50) / 100);
                damage += Average_Beam_Hit(min_damage, max_damage, range_hit_chance, threshold,
                    skips_shield ? 0 : opponent->shield_class,
                    (weapon.natural_mods & WEAPON_NATURAL_FLAG_ALWAYS_HITS) != 0);
            }
            damage = damage / (double)std::size(ENGAGEMENT_RANGES) * (auto_fire ? 3 : 1);

            const double hull_multiplier = Has_Special(SPECIAL_STRUCTURAL_ANALYZER) ? (CMBTFIRE::analyzer_bonus + 100) / 100.0 : 1.0;
            const double structure_multiplier = (weapon.natural_mods & WEAPON_NATURAL_FLAG_EXTRA_STRUCTURAL_DAMAGE) != 0
                ? (TECHDATA::esd_bonus + 100) / 100.0
                : 1.0;
            double firepower = Kill_Progress(opponent, damage, enveloping ? 4 : 1, skips_shield, skips_armor, hull_multiplier, structure_multiplier);
            if ((weapon.natural_mods & WEAPON_NATURAL_FLAG_IGNORES_ARMOR_STRUCTURE) != 0) {
                firepower /= 2.0; // Disables systems instead of destroying the ship.
            }
            if (Has_Special(SPECIAL_HYPER_X_CAPACITORS)) {
                firepower *= (BATTLE_TURNS + 1) / (double)BATTLE_TURNS;
            }
            return firepower;
        }

        double Missile_Firepower(const s_mirror_opponent* opponent, int16_t weapon_idx, uint16_t mods, int16_t ammo) {
            const s_tech_weapon_data& weapon = TECHDATA::weapons[weapon_idx];
            const bool torpedo = weapon.type == WEAPON_TYPE_TORPEDO;

            double damage = weapon.max_damage * ((mods & WEAPON_MOD_FLAG_OVERLOADED) != 0 ? 1.5 : 1.0);
            if (weapon_idx == WEAPON_PLASMA_TORPEDO && (mods & WEAPON_MOD_FLAG_NO_RANGE_DISSIPATION) == 0) {
                damage /= 2.0;
            }
            damage = std::max(0.0, damage - opponent->shield_class) * ((mods & WEAPON_MOD_FLAG_MIRV) != 0 ? 4 : 1);

            int32_t evasion = opponent->missile_evasion;
            if ((mods & WEAPON_MOD_FLAG_ECCM) != 0) {
                evasion /= 2;
            }
            damage *= (100 - std::clamp(evasion, 0, 95)) / 100.0;

            if (!torpedo) {
                double intercepted = MISSILE_INTERCEPTED_SHARE;
                if ((mods & WEAPON_MOD_FLAG_HEAVILY_ARMORED) != 0) intercepted *= 0.5;
                if ((mods & WEAPON_MOD_FLAG_FAST) != 0) intercepted *= 0.75;
                damage *= 1.0 - intercepted;
            }

            // Torpedo tubes reload every other turn; racks fire each turn until empty.
            double salvos = BATTLE_TURNS / 2.0;
            if (!torpedo) {
                const int32_t launches = BATTLE_TURNS + (Has_Special(SPECIAL_FAST_MISSILE_RACKS) ? 1 : 0);
                salvos = std::min<int32_t>(ammo, launches);
            }
            return Kill_Progress(opponent, damage * salvos / BATTLE_TURNS,
                torpedo && (mods & WEAPON_MOD_FLAG_ENVELOPING) != 0 ? 4 : 1, false, false, 1.0, 1.0);
        }

        uint16_t Researched_Mods(int16_t weapon_idx) {
            const s_tech_weapon_data& weapon = TECHDATA::weapons[weapon_idx];
            const int16_t level = Miniaturization_Level(MOX::PLAYER_NUM, (int16_t)weapon.tech_app_id);
            uint16_t mods = 0;
            for (int16_t mod = 1; mod < WEAPON_MOD_COUNT; ++mod) {
                // Emissions guidance disables drives; its benefit is not a matter of damage.
                if (mod != WEAPON_MOD_EMISSIONS_GUIDANCE && ((weapon.available_mods >> mod) & 1) != 0 &&
                    TECHDATA::weapon_modifications[mod].level <= level) {
                    mods |= (uint16_t)(1 << mod);
                }
            }
            return mods;
        }

        // Specials that change the firepower of a weapon.
        constexpr int16_t FIREPOWER_SPECIALS[] = {
            SPECIAL_ACHILLES_TARGETING_UNIT,
            SPECIAL_HIGH_ENERGY_FOCUS,
            SPECIAL_BATTLE_SCANNER,
            SPECIAL_RANGEMASTER_UNIT,
            SPECIAL_STRUCTURAL_ANALYZER,
            SPECIAL_HYPER_X_CAPACITORS,
            SPECIAL_FAST_MISSILE_RACKS,
        };

        // Single weapons worth mounting, rated once for each set of those specials.
        using t_weapon_table = std::vector<s_weapon_choice>;
        std::map<uint32_t, t_weapon_table> weapon_tables;

        void Consider_Weapon(const s_mirror_opponent* opponent, int16_t type, uint16_t mods, int16_t arc, int16_t ammo, t_weapon_table* table) {
            const double firepower = TECHDATA::weapons[type].type == WEAPON_TYPE_BEAM
                ? Beam_Firepower(opponent, type, mods)
                : Missile_Firepower(opponent, type, mods, ammo);
            if (firepower <= 0.0) {
                return;
            }
            const int32_t unit_space = Weapon_Space(MOX::PLAYER_NUM, type, 1, arc, ammo, (int16_t)mods);
            const int32_t unit_cost = Weapon_Cost(type, 1, arc, ammo, (int16_t)mods);
            const s_weapon_choice weapon = {type, arc, ammo, mods, 1, unit_space, unit_cost, firepower};
            const auto beats = [](const s_weapon_choice& a, const s_weapon_choice& b) {
                return a.unit_space <= b.unit_space && (a.firepower > b.firepower || (a.firepower == b.firepower && a.unit_cost <= b.unit_cost));
            };
            if (std::any_of(table->begin(), table->end(), [&](const s_weapon_choice& other) { return beats(other, weapon); })) {
                return;
            }
            std::erase_if(*table, [&](const s_weapon_choice& other) { return beats(weapon, other); });
            table->push_back(weapon);
        }

        const t_weapon_table& Weapon_Table(const s_mirror_opponent* opponent, bool beams) {
            uint32_t key = beams ? 1 : 0;
            for (const int16_t special_idx : FIREPOWER_SPECIALS) {
                key = key << 1 | (Has_Special(special_idx) ? 1 : 0);
            }
            const auto [entry, is_new] = weapon_tables.try_emplace(key);
            t_weapon_table* table = &entry->second;
            if (!is_new) {
                return *table;
            }
            for (int16_t type = 1; type <= WEAPON_TRACTOR_BEAM; ++type) {
                const s_tech_weapon_data& weapon = TECHDATA::weapons[type];
                const bool beam = weapon.type == WEAPON_TYPE_BEAM;
                if (beam != beams || !Is_Researched((int16_t)weapon.tech_app_id) ||
                    (!beam && weapon.type != WEAPON_TYPE_MISSILE && weapon.type != WEAPON_TYPE_TORPEDO)) {
                    continue;
                }

                const uint16_t allowed = Researched_Mods(type) & ~WEAPON_MOD_FLAG_POINT_DEFENSE;
                uint16_t mods = allowed;
                while (true) {
                    if (beam) {
                        Consider_Weapon(opponent, type, mods, WEAPON_FIRING_ARC_FORWARD, 0, table);
                    } else if (weapon.type == WEAPON_TYPE_TORPEDO) {
                        Consider_Weapon(opponent, type, mods, WEAPON_FIRING_ARC_360, 0, table);
                    } else {
                        for (int16_t rack = 0; rack < MISSILE_RACK_COUNT; ++rack) {
                            Consider_Weapon(opponent, type, mods, WEAPON_FIRING_ARC_360, Missile_Rack_Quantity(rack), table);
                        }
                    }
                    if (mods == 0) {
                        break;
                    }
                    mods = (uint16_t)((mods - 1) & allowed);
                }
            }
            return *table;
        }

        s_weapon_choice Best_Battery(const s_mirror_opponent* opponent, int32_t space, bool beams) {
            s_weapon_choice best = {};
            for (const s_weapon_choice& weapon : Weapon_Table(opponent, beams)) {
                const int32_t count = space / weapon.unit_space;
                const double firepower = weapon.firepower * count;
                if (count <= 0 || firepower < best.firepower ||
                    (firepower == best.firepower && weapon.unit_cost * count >= best.unit_cost * best.count)) {
                    continue;
                }
                best = weapon;
                best.count = count;
                best.firepower = firepower;
            }
            return best;
        }

        s_weapon_choice Weapon_Without_Count(int16_t type, uint16_t mods) {
            s_weapon_choice weapon = {};
            weapon.type = type;
            weapon.arc = WEAPON_FIRING_ARC_360;
            weapon.mods = mods;
            weapon.unit_space = Weapon_Space(MOX::PLAYER_NUM, type, 1, weapon.arc, 0, (int16_t)mods);
            return weapon;
        }

        s_weapon_choice Point_Defense_Weapon() {
            const int16_t type = INITSHIP::Best_Point_Defense_Weapon_By_Size(MOX::PLAYER_NUM);
            // The lookup falls back to lasers even when they have not been researched.
            if (!Is_Researched((int16_t)TECHDATA::weapons[type].tech_app_id) ||
                (Researched_Mods(type) & WEAPON_MOD_FLAG_POINT_DEFENSE) == 0) {
                return {};
            }
            return Weapon_Without_Count(type, WEAPON_MOD_FLAG_POINT_DEFENSE);
        }

        // Picks the bomb that does most for its space against a planet behind the best
        // shield the player could build. Biological weapons are left to the player: they
        // spare buildings and carry a diplomatic price.
        s_weapon_choice Bomb_Weapon() {
            int32_t planet_shield = 0;
            for (const auto& shield : TECHDATA::planetary_shields) {
                if (Is_Researched((int16_t)shield.tech_app_id)) {
                    planet_shield = std::max<int32_t>(planet_shield, shield.absorption);
                }
            }

            s_weapon_choice best = {};
            for (int16_t type = 1; type <= WEAPON_TRACTOR_BEAM; ++type) {
                const s_tech_weapon_data& bomb = TECHDATA::weapons[type];
                if (bomb.type != WEAPON_TYPE_BOMB || (bomb.natural_mods & WEAPON_NATURAL_FLAG_BIOLOGICAL) != 0 ||
                    !Is_Researched((int16_t)bomb.tech_app_id)) {
                    continue;
                }
                int32_t damage = 0;
                for (int32_t roll = bomb.min_damage; roll <= bomb.max_damage; ++roll) {
                    damage += std::max(0, roll - planet_shield);
                }
                s_weapon_choice candidate = Weapon_Without_Count(type, 0);
                candidate.firepower = (double)damage / (bomb.max_damage - bomb.min_damage + 1) / candidate.unit_space;
                if (best.type == WEAPON_NO_WEAPONS || candidate.firepower >= best.firepower) {
                    best = candidate;
                }
            }
            return best;
        }

        int32_t Mount_(s_weapon_choice* weapon, int32_t space) {
            if (weapon->type == WEAPON_NO_WEAPONS || space < weapon->unit_space) {
                return 0;
            }
            const int32_t count = space / weapon->unit_space;
            weapon->count += count;
            return count * weapon->unit_space;
        }

        int32_t Role_Space(const s_weapon_choice& weapon, int32_t free_space, int32_t share_percent, int32_t single_percent) {
            const int32_t share = free_space * share_percent / 100;
            return weapon.unit_space <= free_space * single_percent / 100 ? std::max(share, weapon.unit_space) : share;
        }

        // Which weapons pay off depends on the specials and the reverse, so each kind of main
        // battery gets its own search for specials.
        enum MAIN_BATTERY {
            MAIN_BATTERY_ANY,
            MAIN_BATTERY_BEAMS,
            MAIN_BATTERY_MISSILES,
            MAIN_BATTERY_COUNT,
        };

        // Shares out the free space and returns the firepower against ships.
        double Arm_(const s_mirror_opponent* opponent, int32_t free_space, AUTO_DESIGN purpose, MAIN_BATTERY kind, s_loadout* loadout) {
            loadout->main = {};
            loadout->second = {};
            loadout->bombs.count = 0;
            loadout->point_defense.count = 0;

            const bool offense = purpose == AUTO_DESIGN_OFFENSE;
            const bool large = MOX::design->ship_size >= SHIP_SIZE_LARGE;
            int32_t space = free_space;
            if (large) {
                space -= Mount_(&loadout->point_defense, Role_Space(loadout->point_defense, free_space, POINT_DEFENSE_SPACE_PERCENT, SINGLE_POINT_DEFENSE_SPACE_PERCENT));
            }
            const int32_t space_without_bombs = space;
            if (offense) {
                space -= Mount_(&loadout->bombs, Role_Space(loadout->bombs, free_space, BOMB_SPACE_PERCENT, SINGLE_BOMB_SPACE_PERCENT));
            }

            s_weapon_choice beam = Best_Battery(opponent, space, true);
            s_weapon_choice missile = Best_Battery(opponent, space, false);
            if (beam.count == 0 && missile.count == 0 && loadout->bombs.count > 0) {
                // Too small for both: a ship that can only bomb would not survive to do it.
                loadout->bombs.count = 0;
                space = space_without_bombs;
                beam = Best_Battery(opponent, space, true);
                missile = Best_Battery(opponent, space, false);
            }
            const bool beams_lead = kind == MAIN_BATTERY_ANY ? beam.firepower >= missile.firepower : kind == MAIN_BATTERY_BEAMS;
            loadout->main = beams_lead ? beam : missile;
            const s_weapon_choice& other = beams_lead ? missile : beam;
            if (offense && large && other.firepower >= loadout->main.firepower * SECOND_BATTERY_MINIMUM_EFFICIENCY) {
                const s_weapon_choice second = Best_Battery(opponent, free_space * SECOND_BATTERY_SPACE_PERCENT / 100, !beams_lead);
                if (second.count > 0) {
                    loadout->second = second;
                    loadout->main = Best_Battery(opponent, space - second.count * second.unit_space, beams_lead);
                }
            }

            space -= loadout->main.count * loadout->main.unit_space + loadout->second.count * loadout->second.unit_space;
            space -= Mount_(&loadout->point_defense, space);
            if (offense) {
                Mount_(&loadout->bombs, space);
            }
            return loadout->main.firepower + loadout->second.firepower;
        }

        double Survivability(const s_mirror_opponent* opponent) {
            const auto& bonus = CMBTFIR2::combat_bonus;
            const auto& missile_defense = CMBTMIS::missile_defense;

            double hull = Current_Design_Armor_Absorption() + Current_Design_Structural_Points();
            if (Has_Special(SPECIAL_AUTOMATED_REPAIR_UNIT)) {
                hull *= 1.0 + COMBINIT::repair_rate.aru * BATTLE_TURNS / 200.0;
            }
            const uint32_t recharge = Has_Special(SPECIAL_SHIELD_CAPACITOR)
                ? COMBINIT::shield_recharge_rate.capacitor
                : COMBINIT::shield_recharge_rate.standard;
            const double shield = Shield_Strength() * (1.0 + BATTLE_TURNS * recharge / 10.0);
            const int32_t shield_class = Current_Shield_Damage_Points_Blocked();

            int32_t beam_defense = Current_Design_Min_Combat_Speed(MOX::design) * 5;
            int32_t missile_evasion = 0;
            double missiles_through = 1.0;
            if (Has_Special(SPECIAL_AUGMENTED_ENGINES)) beam_defense += augmented_engines_speed_bonus * 5;
            if (Has_Special(SPECIAL_INERTIAL_STABILIZER)) {
                beam_defense += bonus.inertial_stabilizer_beam_defense;
                missile_evasion += missile_defense.inertial_stabilizer_missile_defense;
            }
            if (Has_Special(SPECIAL_INERTIAL_NULLIFIER)) {
                beam_defense += bonus.inertial_nullifier_beam_defense;
                missile_evasion += missile_defense.inertial_nullifier_missile_defense;
            }
            if (Has_Special(SPECIAL_PHASING_CLOAK)) beam_defense += bonus.phasing_cloak_beam_defense;
            if (Has_Special(SPECIAL_CLOAKING_DEVICE)) {
                // Firing drops the cloak, so a fighting ship enjoys it about half the time.
                beam_defense += bonus.cloaking_device_beam_defense / 2;
                missiles_through *= 1.0 - missile_defense.cloaking_device_missile_miss_percent / 200.0;
            }
            if (Has_Special(SPECIAL_ECM_JAMMER)) missile_evasion += missile_defense.ecm_jammer_missile_defense;
            if (Has_Special(SPECIAL_MULTI_WAVE_ECM_JAMMER)) missile_evasion += missile_defense.multi_wave_jammer_missile_defense;
            if (Has_Special(SPECIAL_WIDE_AREA_JAMMER)) missile_evasion += missile_defense.wide_area_jammer_missile_defense;
            if (Has_Special(SPECIAL_LIGHTNING_FIELD)) missiles_through *= 1.0 - CMBTMIS::lightning_field_ratio / 100.0;

            const s_tech_weapon_data& beam = TECHDATA::weapons[opponent->beam];
            const int32_t threshold = CMBTFIRE::hit_threshold_fixed_value;
            const double full_hit = Average_Beam_Hit(beam.min_damage, beam.max_damage, opponent->beam_attack, threshold, 0, false);
            double beams_through = Average_Beam_Hit(beam.min_damage, beam.max_damage, opponent->beam_attack - beam_defense, threshold, shield_class, false) / full_hit;
            if (Has_Special(SPECIAL_REFLECTION_FIELD)) {
                beams_through *= full_hit / (full_hit + bonus.reflection_field_strength);
            }

            const double missile_damage = TECHDATA::weapons[opponent->missile].max_damage;
            missiles_through *= std::max(0.0, missile_damage - shield_class) / missile_damage *
                (100 - std::clamp(missile_evasion, 0, 95)) / 100.0;

            if (Has_Special(SPECIAL_DISPLACEMENT_DEVICE)) {
                beams_through *= 1.0 - bonus.displacement_device_beam_miss_percent / 100.0;
                missiles_through *= 1.0 - missile_defense.displacement_device_missiles_miss_percent / 100.0;
            }

            double damage_taken = (1.0 - MISSILE_THREAT_SHARE) * beams_through + MISSILE_THREAT_SHARE * missiles_through;
            if (Has_Special(SPECIAL_ENERGY_ABSORBER)) damage_taken *= 1.0 - CMBTFIRE::absorber_damage_reduction / 100.0;
            if (Has_Special(SPECIAL_DAMPER_FIELD)) damage_taken *= CMBTFIRE::damper_field_ratio / 100.0;
            return (hull + shield) / std::max(MINIMUM_DAMAGE_TAKEN, damage_taken);
        }

        // Rates the specials on the design together with the best weapons for the space left.
        // Returns a negative value when they do not fit.
        double Rate_Specials(const s_mirror_opponent* opponent, int16_t best_shield, AUTO_DESIGN purpose, MAIN_BATTERY kind, s_loadout* loadout) {
            MOX::design->shield = best_shield;
            Has_Damper_Field(); // Removes the shield when the two cannot be combined.
            const int32_t free_space = Free_Space();
            if (free_space < 0) {
                return -1.0;
            }
            double firepower = Arm_(opponent, free_space, purpose, kind, loadout);
            if (loadout->needs_bomb && loadout->bombs.count == 0) {
                return -1.0;
            }
            if (Has_Special(SPECIAL_TIME_WARP_FACILITATOR)) {
                firepower *= 2.0;
            }
            return (1.0 + firepower) * Survivability(opponent);
        }

        struct s_candidate {
            double rating;
            s_loadout loadout;
            std::array<int16_t, 8> specials;
        };

        // Makes the one change of special in the slots from first_slot on that helps most.
        // With only_add, the specials already chosen stay.
        bool Improve_Specials_(const s_mirror_opponent* opponent, int16_t best_shield, AUTO_DESIGN purpose, MAIN_BATTERY kind, int first_slot, bool only_add, s_candidate* best) {
            s_current_design* design = MOX::design;
            const std::array<int16_t, 8> current = best->specials;
            const s_loadout weapons = best->loadout;
            bool improved = false;
            bool empty_slot_tried = false;
            for (int slot = first_slot; slot < 8; ++slot) {
                if (current[slot] == SPECIAL_NO_SPECIAL) {
                    if (empty_slot_tried) {
                        continue;
                    }
                    empty_slot_tried = true;
                } else if (only_add) {
                    continue;
                }
                design->special_devices[slot] = SPECIAL_NO_SPECIAL;
                const auto consider = [&](int16_t special_idx) {
                    s_loadout loadout = weapons;
                    design->special_devices[slot] = special_idx;
                    const double rating = Rate_Specials(opponent, best_shield, purpose, kind, &loadout);
                    design->special_devices[slot] = SPECIAL_NO_SPECIAL;
                    if (rating > best->rating) {
                        best->rating = rating;
                        best->loadout = loadout;
                        best->specials = current;
                        best->specials[slot] = special_idx;
                        improved = true;
                    }
                };
                consider(SPECIAL_NO_SPECIAL);
                for (const int16_t special_idx : COMBAT_SPECIALS) {
                    if (Special_Can_Be_Added(special_idx)) {
                        consider(special_idx);
                    }
                }
                design->special_devices[slot] = current[slot];
            }
            return improved;
        }

        s_candidate Best_Specials(const s_mirror_opponent* opponent, int16_t best_shield, AUTO_DESIGN purpose, MAIN_BATTERY kind, const s_candidate& start) {
            s_candidate best = start;
            for (int slot = 0; slot < 8; ++slot) {
                MOX::design->special_devices[slot] = best.specials[slot];
            }
            const int first_slot = best.specials[0] == SPECIAL_BATTLE_PODS ? 1 : 0;
            best.rating = Rate_Specials(opponent, best_shield, purpose, kind, &best.loadout);
            best.loadout.needs_bomb = best.loadout.bombs.count > 0;
            while (Improve_Specials_(opponent, best_shield, purpose, kind, first_slot, true, &best) ||
                Improve_Specials_(opponent, best_shield, purpose, kind, first_slot, false, &best)) {
                for (int slot = first_slot; slot < 8; ++slot) {
                    MOX::design->special_devices[slot] = best.specials[slot];
                }
            }
            return best;
        }

        void Add_Weapon_(const s_weapon_choice& weapon) {
            s_current_design* design = MOX::design;
            int32_t count = weapon.count;
            for (int i = 0; i < 8 && count > 0; ++i) {
                if (design->weapon_type[i] != WEAPON_NO_WEAPONS) {
                    continue;
                }
                const int16_t mounted = (int16_t)std::min<int32_t>(count, MAX_WEAPONS_PER_SLOT);
                design->weapon_type[i] = weapon.type;
                design->weapon_count[i] = mounted;
                design->weapon_firing_arc[i] = (int8_t)weapon.arc;
                design->weapon_ammo[i] = (int8_t)weapon.ammo;
                design->weapon_specials[i] = weapon.mods;
                count -= mounted;
            }
        }

        s_mirror_opponent Mirror_Opponent() {
            const int16_t player_idx = MOX::PLAYER_NUM;
            s_mirror_opponent opponent = {};
            opponent.armor = Current_Design_Armor_Absorption();
            opponent.structure = Current_Design_Structural_Points();
            opponent.shield = Shield_Strength();
            // Ships outlive the technology they were built with. Assuming the next shield up
            // rejects weapons that only just get through today's.
            const int16_t own_shield = MOX::design->shield;
            MOX::design->shield = std::min<int16_t>(own_shield + 1, SHIELD_COUNT - 1);
            opponent.shield_class = Current_Shield_Damage_Points_Blocked();
            MOX::design->shield = own_shield;
            opponent.beam_attack = TECHDATA::computers[MOX::design->computer_type].bonus;
            opponent.beam_defense = Current_Design_Min_Combat_Speed(MOX::design) * 5;
            // Both lookups fall back to the basic weapon, which suits an unknown enemy.
            opponent.beam = INITSHIP::Best_Beam_Weapon(player_idx, 0);
            opponent.missile = INITSHIP::Best_Missile_Weapon(player_idx);
            opponent.blocks_armor_piercing = MOX::design->armor_type == ARMOR_XENTRONIUM_ARMOR || Special_Is_Researched(SPECIAL_HEAVY_ARMOR);
            opponent.blocks_shield_piercing = Special_Is_Researched(SPECIAL_HARD_SHIELDS);
            if (Special_Is_Researched(SPECIAL_WIDE_AREA_JAMMER)) {
                opponent.missile_evasion = CMBTMIS::missile_defense.wide_area_jammer_missile_defense;
            } else if (Special_Is_Researched(SPECIAL_MULTI_WAVE_ECM_JAMMER)) {
                opponent.missile_evasion = CMBTMIS::missile_defense.multi_wave_jammer_missile_defense;
            } else if (Special_Is_Researched(SPECIAL_ECM_JAMMER)) {
                opponent.missile_evasion = CMBTMIS::missile_defense.ecm_jammer_missile_defense;
            }
            // Jammers cost space, so only some of the ships met will carry one.
            opponent.missile_evasion /= 2;
            return opponent;
        }
    } // namespace

    void __cdecl Auto_Design(AUTO_DESIGN purpose) {
        const int16_t player_idx = MOX::PLAYER_NUM;
        s_current_design* design = MOX::design;

        design->ftl_type = INITSHIP::Best_Warp_Drive(player_idx);
        design->drive_speed = TECHDATA::drives[design->ftl_type].warp_speed;
        design->computer_type = INITSHIP::Best_Computer(player_idx);
        design->armor_type = INITSHIP::Best_Armor(player_idx);
        design->fuel_type = INITSHIP::Best_Ship_Fuel(player_idx);
        const int16_t best_shield = INITSHIP::Best_Ship_Shield(player_idx);
        design->shield = best_shield;
        Clear_Weapons_();
        Clear_Specials_();

        const s_mirror_opponent opponent = Mirror_Opponent();
        weapon_tables.clear();
        s_loadout loadout = {};
        loadout.bombs = Bomb_Weapon();
        loadout.point_defense = Point_Defense_Weapon();

        s_candidate empty = {};
        empty.loadout = loadout;
        empty.specials.fill(SPECIAL_NO_SPECIAL);
        if (Special_Is_Researched(SPECIAL_BATTLE_PODS)) {
            empty.specials[0] = SPECIAL_BATTLE_PODS;
        }
        s_candidate best = {};
        best.rating = -1.0;
        for (int kind = MAIN_BATTERY_ANY; kind < MAIN_BATTERY_COUNT; ++kind) {
            s_candidate candidate = Best_Specials(&opponent, best_shield, purpose, (MAIN_BATTERY)kind, empty);
            if (candidate.rating > best.rating) {
                best = candidate;
            }
            if (purpose == AUTO_DESIGN_DEFENSE) {
                // The tighter space of an offensive design can lead to a better set of specials.
                s_candidate start = empty;
                start.specials = Best_Specials(&opponent, best_shield, AUTO_DESIGN_OFFENSE, (MAIN_BATTERY)kind, empty).specials;
                candidate = Best_Specials(&opponent, best_shield, purpose, (MAIN_BATTERY)kind, start);
                if (candidate.rating > best.rating) {
                    best = candidate;
                }
            }
        }
        loadout = best.loadout;
        Clear_Specials_();
        // Removals can leave gaps.
        int slot = 0;
        for (const int16_t special_idx : best.specials) {
            if (special_idx != SPECIAL_NO_SPECIAL) {
                design->special_devices[slot++] = special_idx;
            }
        }
        design->shield = best_shield;
        Has_Damper_Field();

        Add_Weapon_(loadout.main);
        Add_Weapon_(loadout.second);
        Add_Weapon_(loadout.bombs);
        Add_Weapon_(loadout.point_defense);

        Update_Calculated_Design_Data(player_idx);
    }
} // namespace DESIGN
