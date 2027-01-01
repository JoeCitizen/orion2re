#pragma once

// A cheat for testing: everything that a human player's colonies build takes one turn.
namespace ONE_TURN_BUILDS {
    inline bool enabled = false; // Lasts until the game is closed. Not part of saved games.

    // Network games would go out of step, because the other computers don't know about it.
    inline bool Is_Available() {
        return MOX::game_type == 0 || MOX::game_type == 1;
    }

    inline bool Applies_To(int player_idx) {
        return enabled && Is_Available() && player_idx >= 0 && player_idx < MAX_PLAYERS &&
            MOX::player[player_idx].objectives == PLAYER_OBJECTIVE_HUMAN;
    }
} // namespace ONE_TURN_BUILDS
