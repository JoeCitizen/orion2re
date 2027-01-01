#include "pch.h"

#include <set>

#include "colony_work.h"
#include "fleet_create.h"

// The Create Fleet window: one line for each warship design with the number to build, and a
// summary of where and when the ships will be built.
namespace FLEET_CREATE {
    namespace {
        constexpr int16_t PANEL_ENTRY = 0x4E;
        constexpr int16_t CANCEL_ENTRY = 0x4C;
        constexpr int16_t ACCEPT_ENTRY = 0x4D;
        constexpr int16_t TEXT_LEFT = 20;
        constexpr int16_t TEXT_RIGHT = 316;
        constexpr int16_t SIZE_LEFT = 136;
        constexpr int16_t COST_RIGHT = 242;
        constexpr int16_t LESS_CENTER = 260;
        constexpr int16_t COUNT_CENTER = 282;
        constexpr int16_t MORE_CENTER = 304;
        constexpr int16_t STEP_REACH = 10; // Half the width of a minus or plus button.
        constexpr int16_t ROWS_TOP = 50;
        constexpr int16_t ROW_HEIGHT = 16;
        constexpr int16_t SUMMARY_GAP = 6;
        constexpr int16_t BUTTONS_TOP = 226;
        constexpr int LARGE_STEP = 5;
        constexpr int32_t BC_PER_MISSING_POINT = 10; // For human players.
        constexpr size_t MAX_LISTED_COLONIES = 12;

        struct s_row {
            int design_idx;
            int16_t name_field;
            int16_t less_field;
            int16_t more_field;
        };

        struct s_popup {
            s_plan* plan;
            std::vector<s_row> rows;
            int counts[DESIGN_SLOTS];
            s_animation_header* panel;
            s_animation_header* accept;
            s_animation_header* cancel;
            int16_t accept_field;
            int16_t cancel_field;
        };
        s_popup* popup; // The draw function takes no arguments.

        s_ship_design* Design_(int design_idx) {
            return &MOX::player[MOX::PLAYER_NUM].ship_designs[design_idx];
        }

        std::string Count_Text_(int count, const char* noun) {
            return std::to_string(count) + " " + noun + (count == 1 ? "" : "s");
        }

        // Names the colonies unless there are too many to read.
        std::string Colonies_Text_(const std::vector<int16_t>& colonies) {
            const size_t count = std::set<int16_t>(colonies.begin(), colonies.end()).size();
            if (count > MAX_LISTED_COLONIES) return "Shared between " + std::to_string(count) + " colonies.";
            return COLONY_WORK::Colony_List_Text(colonies);
        }

        std::string Summary_() {
            const s_plan* plan = popup->plan;
            if (popup->rows.empty()) return "You have no warship designs.";
            std::string text;
            if (!plan->builds.empty()) {
                std::vector<int16_t> colonies;
                int32_t cost = 0;
                int32_t first_finish = INT32_MAX;
                int32_t last_finish = 0;
                for (const s_planned_build& build : plan->builds) {
                    colonies.push_back(build.colony_idx);
                    cost += build.cost;
                    first_finish = std::min(first_finish, build.finish_turns);
                    last_finish = std::max(last_finish, build.finish_turns);
                }
                text = Count_Text_((int)plan->builds.size(), "ship") + " for " + std::to_string(cost) + " production. ";
                if (first_finish < last_finish) text += "The first is done in about " + Count_Text_(first_finish, "turn") + ". ";
                text += "All done in about " + Count_Text_(last_finish, "turn") + ".\n" + Colonies_Text_(colonies);

                const int32_t free_points = std::max(0, plan->free_command_points);
                text += "\nCommand points: " + std::to_string(plan->command_points) + " needed, " + std::to_string(free_points) + " free after current builds.";
                if (plan->command_points > free_points) {
                    text += " The shortage will cost " + std::to_string((plan->command_points - free_points) * BC_PER_MISSING_POINT) + " BC more per turn.";
                }
            } else if (plan->no_colony == 0 && plan->no_room == 0) {
                return "Choose how many ships to build. Your colonies will share the work.";
            }
            const auto append = [&](const std::string& line) { text += (text.empty() ? "" : "\n") + line; };
            if (plan->no_colony > 0) append(Count_Text_(plan->no_colony, "ship") + " that no colony can build now.");
            if (plan->no_room > 0) append(Count_Text_(plan->no_room, "ship") + " too many for the build queues.");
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
            MOX::draw_fleet_screen_to_back = 1;
            MAINPUPS::Mainpups_Tested_Execute_Autofunction();
            animate::Draw(x, y, popup->panel);

            const int16_t center = (int16_t)(x + animate::Get_Width(popup->panel) / 2);
            Set_Font_(5, true);
            fonts::Print_Centered(center, (int16_t)(y + 17), "Create Fleet");
            for (size_t i = 0; i < popup->rows.size(); ++i) {
                const int design_idx = popup->rows[i].design_idx;
                const s_ship_design* design = Design_(design_idx);
                const int count = popup->counts[design_idx];
                const int16_t row_y = Row_Y_(i);
                Set_Font_(3, count > 0);
                fonts::Print((int16_t)(x + TEXT_LEFT), row_y, design->name);
                fonts::Print_Centered((int16_t)(x + COUNT_CENTER), row_y, std::to_string(count).c_str());
                Set_Font_(3, false);
                fonts::Print_Centered((int16_t)(x + LESS_CENTER), row_y, "-");
                fonts::Print_Centered((int16_t)(x + MORE_CENTER), row_y, "+");
                Set_Font_(2, false);
                fonts::Print((int16_t)(x + SIZE_LEFT), (int16_t)(row_y + 1), TECHDATA::hull_data[design->size].name);
                fonts::Print_Right((int16_t)(x + COST_RIGHT), (int16_t)(row_y + 1), std::to_string(design->cost).c_str());
            }

            const int16_t summary_y = (int16_t)(Row_Y_(popup->rows.size()) + SUMMARY_GAP);
            std::string summary = Summary_();
            Set_Font_(2, false);
            BILL::Squeeze_Print_Formatted_Paragraph((int16_t)(x + TEXT_LEFT), summary_y, TEXT_RIGHT - TEXT_LEFT,
                (int16_t)(y + BUTTONS_TOP - 4 - summary_y), summary.data(), 0);
            fonts::Print_Centered(center, (int16_t)(y + BUTTONS_TOP + 6), "Right-click + for five more");

            video::Copy_Off_To_Back();
            COLONY::full_draw = 0;
            MOX::FULL_DRAW_SCREEN_FLAG = 0;
        }

        int16_t Add_Row_Field_(size_t row, int left, int right) {
            return fields::Add_Hidden_Field((int16_t)(MAINPUPS::g_x + left), (int16_t)(Row_Y_(row) - 2),
                (int16_t)(MAINPUPS::g_x + right), (int16_t)(Row_Y_(row) + ROW_HEIGHT - 3), "", 0x29);
        }

        void Add_Fields_() {
            MAINPUPS::Eric_Push_Fields();
            const int16_t x = MAINPUPS::g_x;
            const int16_t y = MAINPUPS::g_y;
            popup->cancel_field = fields::Add_Button_Field((int16_t)(x + TEXT_LEFT), (int16_t)(y + BUTTONS_TOP), "", popup->cancel, "\x1b", 0x28);
            popup->accept_field = -1000;
            if (!popup->plan->builds.empty()) {
                popup->accept_field = fields::Add_Button_Field((int16_t)(x + TEXT_RIGHT - animate::Get_Width(popup->accept)), (int16_t)(y + BUTTONS_TOP), "", popup->accept, "\r", 0x28);
            }
            for (size_t i = 0; i < popup->rows.size(); ++i) {
                popup->rows[i].name_field = Add_Row_Field_(i, TEXT_LEFT, COST_RIGHT);
                popup->rows[i].less_field = Add_Row_Field_(i, LESS_CENTER - STEP_REACH, LESS_CENTER + STEP_REACH);
                popup->rows[i].more_field = Add_Row_Field_(i, MORE_CENTER - STEP_REACH, MORE_CENTER + STEP_REACH);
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

        // How far an input changes the number of ships in a row.
        int Step_(const s_row& row, int16_t input) {
            if (input == row.more_field || input == row.name_field) return 1;
            if (input == row.less_field) return -1;
            if (input == -row.more_field) return LARGE_STEP;
            if (input == -row.less_field) return -LARGE_STEP;
            return 0;
        }
    } // namespace

    bool Create_Fleet_Popup(s_plan* plan) {
        *plan = {};
        s_popup state = {};
        state.plan = plan;
        for (int design_idx = 0; design_idx < DESIGN_SLOTS; ++design_idx) {
            if (Is_Design_Buildable(MOX::PLAYER_NUM, design_idx)) state.rows.push_back({design_idx, -1000, -1000, -1000});
        }
        popup = &state;

        allocate::Push_Block(MOX::screen_seg);
        state.panel = (s_animation_header*)farload::Far_Reload_Next(COLONY::MAINPUPS_LBX, PANEL_ENTRY, MOX::screen_seg);
        state.accept = (s_animation_header*)farload::Far_Reload_Next(COLONY::MAINPUPS_LBX, ACCEPT_ENTRY, MOX::screen_seg);
        state.cancel = (s_animation_header*)farload::Far_Reload_Next(COLONY::MAINPUPS_LBX, CANCEL_ENTRY, MOX::screen_seg);
        MAINPUPS::Do_Popup_Setup(-1, state.panel);
        fields::Deactivate_Help_List();
        fields::Deactivate_Auto_Function();
        fields::Assign_Auto_Function(Draw_, 1);
        Add_Fields_();
        COLONY::full_draw = 1;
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
                if (input == -row.name_field) {
                    Show_Design_(Design_(row.design_idx));
                    break;
                }
                const int step = Step_(row, input);
                if (step != 0) {
                    int* count = &state.counts[row.design_idx];
                    *count = std::clamp(*count + step, 0, MAX_PER_DESIGN);
                    Make_Plan(MOX::PLAYER_NUM, state.counts, plan);
                    Refresh_Fields_();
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
} // namespace FLEET_CREATE
