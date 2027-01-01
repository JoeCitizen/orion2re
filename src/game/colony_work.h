#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

// Shares one-off jobs, such as ship refits or new ships, between an empire's colonies.
namespace COLONY_WORK {
    struct s_site {
        int16_t colony_idx;
        bool idle;        // Nothing is being built except housing or trade goods.
        int32_t capacity; // Production per turn after maintenance.
        int32_t backlog;  // Production to finish before a new job can start.
        int16_t free_slots = 0; // Room for new jobs in the build queue.
        bool one_turn_jobs = false; // Each job takes a turn whatever it costs. Capacity is 1 and the backlog counts jobs.
    };

    struct s_job {
        int32_t cost;
        // For each site, the turns before the job can start there, or -1 if it can't be done there.
        std::vector<int16_t> arrival;
    };

    struct s_assignment {
        int16_t site = -1;
        int32_t finish_turns = 0;
    };

    // Lists the player's colonies that can take on work.
    void Find_Sites(int16_t player_idx, std::vector<s_site>* sites);

    // Records work that is already promised to a site but not yet in its build queue.
    void Add_Backlog(s_site* site, int32_t cost);

    // Gives each job a site, most expensive job first. Idle colonies come first, then higher
    // capacity. A colony that would finish far later than the best one is passed over.
    void Assign_Jobs(std::vector<s_site> sites, const std::vector<s_job>& jobs, std::vector<s_assignment>* assignments);

    // The same for jobs that enter the build queues at once, so each needs a free slot. Idle
    // colonies still come first, but only as far as that hardly delays the whole order.
    void Assign_To_Queues(const std::vector<s_site>& sites, const std::vector<s_job>& jobs, std::vector<s_assignment>* assignments);

    // Lists colonies by name with the number of times each occurs.
    std::string Colony_List_Text(std::span<const int16_t> colonies);

    // The queue position a new one-off job would take, or -1 if it has to wait.
    // Jobs go ahead of housing, trade goods and repeat builds, because those never end.
    int Insertion_Slot(const s_colony* colony);

    bool Add_To_Queue(int16_t colony_idx, int16_t product);
} // namespace COLONY_WORK
