#include "pch.h"

#include "build_queue.h"
#include "colony_work.h"

namespace COLONY_WORK {
    namespace {
        constexpr int QUEUE_CAPACITY = 7;

        int32_t Turns_(int32_t work, int32_t capacity) {
            return work <= 0 ? 0 : (work + capacity - 1) / capacity;
        }

        int32_t Finish_Turns_(const s_site& site, const s_job& job, int16_t arrival) {
            const int32_t start = std::max<int32_t>(arrival, Turns_(site.backlog, site.capacity));
            return start + std::max(1, Turns_(job.cost, site.capacity));
        }

        int32_t Latest_Reasonable_Finish_(int32_t best_finish) {
            return best_finish * 2 + 5;
        }

        bool Is_Endless_(const s_colony* colony, int slot) {
            return BUILD_QUEUE::Colony_Production_Is_Continuous_Project(colony->producing[slot]) ||
                (slot + 1 < QUEUE_CAPACITY && colony->producing[slot + 1] == COLONY_PRODUCTION_REPEAT);
        }

        // Where a job belongs in the queue, whether or not there is room for it now.
        int Work_Ahead_(const s_colony* colony) {
            int slot = 0;
            while (slot < QUEUE_CAPACITY && colony->producing[slot] != COLONY_PRODUCTION_NONE && !Is_Endless_(colony, slot)) {
                ++slot;
            }
            return slot;
        }

        bool Is_Better_(const s_site& site, int32_t finish, const s_site& best, int32_t best_finish) {
            if (site.idle != best.idle) return site.idle;
            if (site.idle && site.capacity != best.capacity) return site.capacity > best.capacity;
            if (finish != best_finish) return finish < best_finish;
            return site.capacity > best.capacity;
        }
    } // namespace

    void Find_Sites(int16_t player_idx, std::vector<s_site>* sites) {
        sites->clear();
        for (int16_t colony_idx = 0; colony_idx < MOX::NUM_COLONIES; ++colony_idx) {
            s_colony* colony = &MOX::colony[colony_idx];
            if (colony->owner != player_idx || colony->outpost_flag != 0 || colony->planet < 0 ||
                COLCALC::Colony_Is_Blockaded(colony)) {
                continue;
            }
            s_site site = {};
            site.colony_idx = colony_idx;
            site.capacity = (int32_t)colony->production[ECON_INDUSTRY] -
                (int32_t)colony->maintenance[ECON_INDUSTRY];
            if (site.capacity <= 0) continue;

            const int jobs_ahead = Work_Ahead_(colony);
            site.idle = colony->producing[0] == COLONY_PRODUCTION_NONE ||
                BUILD_QUEUE::Colony_Production_Is_Continuous_Project(colony->producing[0]);
            for (int slot = 0; slot < jobs_ahead; ++slot) {
                site.backlog += COLCALC::Colony_Product_Cost(colony, colony->producing[slot]);
            }
            site.backlog = std::max(0, site.backlog - colony->production_spent - colony->bought_outright);
            sites->push_back(site);
        }
    }

    void Add_Backlog(s_site* site, int32_t cost) {
        site->idle = false;
        site->backlog += cost;
    }

    void Assign_Jobs(std::vector<s_site> sites, const std::vector<s_job>& jobs, std::vector<s_assignment>* assignments) {
        assignments->assign(jobs.size(), {});
        std::vector<size_t> order(jobs.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return jobs[a].cost > jobs[b].cost; });

        for (size_t job_idx : order) {
            const s_job& job = jobs[job_idx];
            int32_t soonest = INT32_MAX;
            for (size_t i = 0; i < sites.size(); ++i) {
                if (job.arrival[i] >= 0) soonest = std::min(soonest, Finish_Turns_(sites[i], job, job.arrival[i]));
            }
            if (soonest == INT32_MAX) continue;

            int best = -1;
            int32_t best_finish = 0;
            for (size_t i = 0; i < sites.size(); ++i) {
                if (job.arrival[i] < 0) continue;
                const int32_t finish = Finish_Turns_(sites[i], job, job.arrival[i]);
                if (finish > Latest_Reasonable_Finish_(soonest)) continue;
                if (best < 0 || Is_Better_(sites[i], finish, sites[best], best_finish)) {
                    best = (int)i;
                    best_finish = finish;
                }
            }
            (*assignments)[job_idx] = {(int16_t)best, best_finish};
            s_site* site = &sites[best];
            site->backlog = std::max(site->backlog, (int32_t)job.arrival[best] * site->capacity);
            Add_Backlog(site, job.cost);
        }
    }

    int Insertion_Slot(const s_colony* colony) {
        if (colony->producing[QUEUE_CAPACITY - 1] != COLONY_PRODUCTION_NONE) return -1;
        const int slot = Work_Ahead_(colony);
        // The item in front has been paid for, so it has to stay in front.
        if (slot == 0 && colony->bought_outright != 0) return -1;
        return slot;
    }

    bool Add_To_Queue(int16_t colony_idx, int16_t product) {
        s_colony* colony = &MOX::colony[colony_idx];
        const int slot = Insertion_Slot(colony);
        if (slot < 0) return false;
        for (int i = QUEUE_CAPACITY - 1; i > slot; --i) {
            colony->producing[i] = colony->producing[i - 1];
        }
        colony->producing[slot] = product;
        return true;
    }
} // namespace COLONY_WORK
