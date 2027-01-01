#include "pch.h"

#include "fleet_refit.h"

// The Refit Fleet window: one line for each ship size in the selection, and a summary of
// where the ships will go.
namespace FLEET_REFIT {
    namespace {
        constexpr int DESIGN_SLOTS = 6;
        constexpr int16_t PANEL_ENTRY = 0x4E;
        constexpr int16_t CANCEL_ENTRY = 0x4C;
        constexpr int16_t ACCEPT_ENTRY = 0x4D;
        constexpr int16_t TEXT_LEFT = 20;
        constexpr int16_t TEXT_RIGHT = 316;
        constexpr int16_t DESIGN_LEFT = 136;
        constexpr int16_t ROWS_TOP = 50;
        constexpr int16_t ROW_HEIGHT = 16;
        constexpr int16_t SUMMARY_GAP = 6;
        constexpr int16_t BUTTONS_TOP = 226;

        struct s_row {
            int8_t size;
            int ship_count;
            int16_t field;
        };

        struct s_popup {
            std::span<const int16_t> ships;
            s_plan* plan;
            std::vector<s_row> rows;
            int8_t choice[SHIP_SIZE_COUNT];
            s_animation_header* panel;
            s_animation_header* accept;
            s_animation_header* cancel;
            int16_t accept_field;
            int16_t cancel_field;
        };
        s_popup* popup; // The draw function takes no arguments.

        bool Is_Choice_(int slot, int8_t size) {
            const s_ship_design& design = MOX::player[MOX::PLAYER_NUM].ship_designs[slot];
            return design.name[0] != '\0' && design.size == size && design.ship_type == SHIP_TYPE_COMBAT;
        }

        int8_t Newest_Design_(int8_t size) {
            int8_t best = KEEP_SHIPS;
            for (int8_t slot = 0; slot < DESIGN_SLOTS; ++slot) {
                if (!Is_Choice_(slot, size)) continue;
                const s_ship_design* designs = MOX::player[MOX::PLAYER_NUM].ship_designs;
                if (best == KEEP_SHIPS || designs[slot].date_of_design > designs[best].date_of_design) best = slot;
            }
            return best;
        }

        // Steps through the designs of this size and then "keep as is".
        int8_t Next_Choice_(int8_t current, int8_t size) {
            for (int8_t slot = (int8_t)(current + 1); slot < DESIGN_SLOTS; ++slot) {
                if (Is_Choice_(slot, size)) return slot;
            }
            return KEEP_SHIPS;
        }

        void Append_(std::string* text, const std::string& line) {
            if (!text->empty()) *text += "\n";
            *text += line;
        }

        std::string Summary_(const s_plan* plan) {
            std::string text;
            if (plan->refits.empty()) {
                Append_(&text, "No ships will be refitted.");
            } else {
                std::vector<std::pair<int16_t, int>> colonies;
                int32_t cost = 0;
                int32_t last_finish = 0;
                for (const s_planned_refit& refit : plan->refits) {
                    cost += refit.cost;
                    last_finish = std::max(last_finish, refit.finish_turns);
                    auto it = std::find_if(colonies.begin(), colonies.end(), [&](const auto& entry) { return entry.first == refit.colony_idx; });
                    if (it == colonies.end()) {
                        colonies.push_back({refit.colony_idx, 1});
                    } else {
                        ++it->second;
                    }
                }
                const int count = (int)plan->refits.size();
                Append_(&text, std::to_string(count) + (count == 1 ? " ship" : " ships") + " to refit for " + std::to_string(cost) +
                        " production. All done in about " + std::to_string(last_finish) + (last_finish == 1 ? " turn." : " turns."));
                std::string list;
                for (const auto& [colony_idx, ship_count] : colonies) {
                    if (!list.empty()) list += ", ";
                    list += HACCESS::Get_Planet_Name(MOX::colony[colony_idx].planet);
                    list += " (" + std::to_string(ship_count) + ")";
                }
                Append_(&text, list);
            }
            const int special = plan->skipped[REFIT_CAPTURED] + plan->skipped[REFIT_SPECIAL_SHIP];
            if (special > 0) Append_(&text, std::to_string(special) + " captured or special: can't be refitted.");
            if (plan->skipped[REFIT_UP_TO_DATE] > 0) Append_(&text, std::to_string(plan->skipped[REFIT_UP_TO_DATE]) + " already built to this design.");
            if (plan->skipped[REFIT_NO_COLONY] > 0) Append_(&text, std::to_string(plan->skipped[REFIT_NO_COLONY]) + " with no colony in reach that can do the work.");
            return text;
        }

        void Set_Font_(int16_t style, bool bright) {
            s_colors colors;
            MISC::Get_Mox_Font_Colors(style, bright ? 0x70 : 0x45, bright ? 0x73 : 0x48, &colors);
            fonts::Set_Font_Style_Shadow_Down(style, &colors);
        }

        int16_t Row_Y_(size_t row) {
            return (int16_t)(MAINPUPS::g_y + ROWS_TOP + (int)row * ROW_HEIGHT);
        }

        void Draw_() {
            if (COLONY::full_draw == 0 && MOX::FULL_DRAW_SCREEN_FLAG == 0) return;
            const int16_t x = MAINPUPS::g_x;
            const int16_t y = MAINPUPS::g_y;
            MOX::draw_main_screen_to_back = 1;
            MAINPUPS::Mainpups_Tested_Execute_Autofunction();
            animate::Draw(x, y, popup->panel);

            Set_Font_(5, true);
            fonts::Print_Centered((int16_t)(x + animate::Get_Width(popup->panel) / 2), (int16_t)(y + 17), "Refit Fleet");
            for (size_t i = 0; i < popup->rows.size(); ++i) {
                const s_row& row = popup->rows[i];
                const int8_t choice = popup->choice[row.size];
                char text[100];
                snprintf(text, sizeof(text), "%d x %s", row.ship_count, TECHDATA::hull_data[row.size].name);
                Set_Font_(3, false);
                fonts::Print((int16_t)(x + TEXT_LEFT), Row_Y_(i), text);
                const char* design_name = "Keep as is";
                if (choice != KEEP_SHIPS) {
                    design_name = MOX::player[MOX::PLAYER_NUM].ship_designs[choice].name;
                } else if (Newest_Design_(row.size) == KEEP_SHIPS) {
                    design_name = "No design of this size";
                }
                Set_Font_(3, choice != KEEP_SHIPS);
                fonts::Print((int16_t)(x + DESIGN_LEFT), Row_Y_(i), design_name);
            }

            const int16_t summary_y = (int16_t)(Row_Y_(popup->rows.size()) + SUMMARY_GAP);
            std::string summary = Summary_(popup->plan);
            Set_Font_(2, false);
            BILL::Squeeze_Print_Formatted_Paragraph((int16_t)(x + TEXT_LEFT), summary_y, TEXT_RIGHT - TEXT_LEFT,
                (int16_t)(y + BUTTONS_TOP - 4 - summary_y), summary.data(), 0);

            fonts::Print_Centered((int16_t)(x + animate::Get_Width(popup->panel) / 2), (int16_t)(y + BUTTONS_TOP + 6), "Click a design to change it");

            video::Copy_Off_To_Back();
            COLONY::full_draw = 0;
            MOX::FULL_DRAW_SCREEN_FLAG = 0;
        }

        void Add_Fields_() {
            MAINPUPS::Eric_Push_Fields();
            const int16_t x = MAINPUPS::g_x;
            const int16_t y = MAINPUPS::g_y;
            popup->cancel_field = fields::Add_Button_Field((int16_t)(x + TEXT_LEFT), (int16_t)(y + BUTTONS_TOP), "", popup->cancel, "\x1b", 0x28);
            popup->accept_field = -1000;
            if (!popup->plan->refits.empty()) {
                popup->accept_field = fields::Add_Button_Field((int16_t)(x + TEXT_RIGHT - animate::Get_Width(popup->accept)), (int16_t)(y + BUTTONS_TOP), "", popup->accept, "\r", 0x28);
            }
            for (size_t i = 0; i < popup->rows.size(); ++i) {
                popup->rows[i].field = fields::Add_Hidden_Field((int16_t)(x + TEXT_LEFT), (int16_t)(Row_Y_(i) - 2),
                    (int16_t)(x + TEXT_RIGHT), (int16_t)(Row_Y_(i) + ROW_HEIGHT - 3), "", 0x29);
            }
        }

        void Refresh_Fields_() {
            MAINPUPS::Eric_Pop_Fields();
            Add_Fields_();
            COLONY::full_draw = 1;
        }

        void Show_Design_(s_ship_design* design) {
            char buffer[2000];
            STRBUILD::s_builder builder = STRBUILD::Init(buffer, sizeof(buffer));
            COLBLDG::Build_Ship_Design_Info_Formatted_Paragraph(design, &builder);
            TEXTBOX::Text_Box(design->name, buffer);
            fields::Deactivate_Auto_Function();
            fields::Assign_Auto_Function(Draw_, 1);
            Refresh_Fields_();
        }
    } // namespace

    bool Refit_Fleet_Popup(std::span<const int16_t> ships, s_plan* plan) {
        s_popup state = {};
        state.ships = ships;
        state.plan = plan;
        for (int8_t size = 0; size < SHIP_SIZE_COUNT; ++size) {
            state.choice[size] = KEEP_SHIPS;
            const int count = (int)std::count_if(ships.begin(), ships.end(), [&](int16_t ship_idx) {
                return MOX::ship[ship_idx].d.ship_type == SHIP_TYPE_COMBAT && MOX::ship[ship_idx].d.size == size;
            });
            if (count == 0) continue;
            state.rows.push_back({size, count, -1000});
            state.choice[size] = Newest_Design_(size);
        }
        Make_Plan(ships, state.choice, plan);
        popup = &state;

        allocate::Push_Block(MOX::screen_seg);
        state.panel = (s_animation_header*)farload::Far_Reload_Next(COLONY::MAINPUPS_LBX, PANEL_ENTRY, MOX::screen_seg);
        state.accept = (s_animation_header*)farload::Far_Reload_Next(COLONY::MAINPUPS_LBX, ACCEPT_ENTRY, MOX::screen_seg);
        state.cancel = (s_animation_header*)farload::Far_Reload_Next(COLONY::MAINPUPS_LBX, CANCEL_ENTRY, MOX::screen_seg);
        MAINPUPS::explode_flag = 0; // Otherwise the map jumps to the home star.
        MAINPUPS::Do_Popup_Setup(-1, state.panel);
        fields::Deactivate_Help_List();
        fields::Deactivate_Auto_Function();
        fields::Assign_Auto_Function(Draw_, 1);
        Add_Fields_();
        Draw_();
        RUSS::Mox_Sync_Update();
        video::Set_Refresh_Differential();

        bool accepted = false;
        bool done = false;
        while (!done && MOX::global_esc == 0) {
            const int16_t input = fields::Get_Input();
            if (input == state.accept_field) {
                accepted = true;
                done = true;
            } else if (input == state.cancel_field) {
                done = true;
            }
            for (const s_row& row : state.rows) {
                int8_t* choice = &state.choice[row.size];
                if (input == row.field) {
                    *choice = Next_Choice_(*choice, row.size);
                    Make_Plan(ships, state.choice, plan);
                    Refresh_Fields_();
                    break;
                }
                if (input == -row.field && *choice != KEEP_SHIPS) {
                    Show_Design_(&MOX::player[MOX::PLAYER_NUM].ship_designs[*choice]);
                    break;
                }
            }
            Draw_();
            RUSS::Mox_Sync_Update();
        }

        MAINPUPS::Do_Popup_Cleanup();
        popup = nullptr;
        return accepted;
    }
} // namespace FLEET_REFIT
