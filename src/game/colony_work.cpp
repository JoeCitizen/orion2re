#include "pch.h"

#include "build_queue.h"
#include "colony_work.h"
#include "one_turn_builds.h"

namespace COLONY_WORK {
    namespace {
        constexpr int QUEUE_CAPACITY = 7;

        int32_t Turns_(int32_t work, int32_t capacity) {
            return work <= 0 ? 0 : (work + capacity - 1) / capacity;
        }

        int32_t Work_(const s_site& site, int32_t cost) {
            return site.one_turn_jobs ? 1 : cost;
        }

        int32_t Finish_Turns_(const s_site& site, const s_job& job, int16_t arrival) {
            const int32_t start = std::max<int32_t>(arrival, Turns_(site.backlog, site.capacity));
            return start + std::max(1, Turns_(Work_(site, job.cost), site.capacity));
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

        int Queue_Length_(const s_colony* colony) {
            int length = 0;
            while (length < QUEUE_CAPACITY && colony->producing[length] != COLONY_PRODUCTION_NONE) ++length;
            return length;
        }

        bool Is_Better_(const s_site& site, int32_t finish, const s_site& best, int32_t best_finish) {
            if (site.idle != best.idle) return site.idle;
            if (site.idle && site.capacity != best.capacity) return site.capacity > best.capacity;
            if (finish != best_finish) return finish < best_finish;
            return site.capacity > best.capacity;
        }

        // latest_finish turns the soonest possible finish of a job into the latest acceptable one.
        template <typename t_latest_finish>
        void Assign_(std::vector<s_site> sites, const std::vector<s_job>& jobs, bool needs_slot, t_latest_finish latest_finish,
            std::vector<s_assignment>* assignments) {
            assignments->assign(jobs.size(), {});
            std::vector<size_t> order(jobs.size());
            for (size_t i = 0; i < order.size(); ++i) order[i] = i;
            std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return jobs[a].cost > jobs[b].cost; });

            for (size_t job_idx : order) {
                const s_job& job = jobs[job_idx];
                const auto can_take = [&](size_t i) { return job.arrival[i] >= 0 && (!needs_slot || sites[i].free_slots > 0); };
                int32_t soonest = INT32_MAX;
                for (size_t i = 0; i < sites.size(); ++i) {
                    if (can_take(i)) soonest = std::min(soonest, Finish_Turns_(sites[i], job, job.arrival[i]));
                }
                if (soonest == INT32_MAX) continue;

                const int32_t latest = latest_finish(soonest);
                int best = -1;
                int32_t best_finish = 0;
                for (size_t i = 0; i < sites.size(); ++i) {
                    if (!can_take(i)) continue;
                    const int32_t finish = Finish_Turns_(sites[i], job, job.arrival[i]);
                    if (finish > latest) continue;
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

        struct s_outcome {
            int assigned;
            int32_t finish_turns;
        };

        s_outcome Outcome_(const std::vector<s_assignment>& assignments) {
            s_outcome outcome = {};
            for (const s_assignment& assignment : assignments) {
                if (assignment.site < 0) continue;
                ++outcome.assigned;
                outcome.finish_turns = std::max(outcome.finish_turns, assignment.finish_turns);
            }
            return outcome;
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
            if (ONE_TURN_BUILDS::Applies_To(player_idx)) {
                site.one_turn_jobs = true;
                site.capacity = 1;
            }
            if (site.capacity <= 0) continue;

            const int jobs_ahead = Work_Ahead_(colony);
            site.idle = colony->producing[0] == COLONY_PRODUCTION_NONE ||
                BUILD_QUEUE::Colony_Production_Is_Continuous_Project(colony->producing[0]);
            for (int slot = 0; slot < jobs_ahead; ++slot) {
                site.backlog += Work_(site, COLCALC::Colony_Product_Cost(colony, colony->producing[slot]));
            }
            if (!site.one_turn_jobs) {
                site.backlog = std::max(0, site.backlog - colony->production_spent - colony->bought_outright);
            }
            if (Insertion_Slot(colony) >= 0) {
                site.free_slots = (int16_t)(QUEUE_CAPACITY - Queue_Length_(colony));
            }
            sites->push_back(site);
        }
    }

    void Add_Backlog(s_site* site, int32_t cost) {
        site->idle = false;
        site->backlog += Work_(*site, cost);
        if (site->free_slots > 0) --site->free_slots;
    }

    void Assign_Jobs(std::vector<s_site> sites, const std::vector<s_job>& jobs, std::vector<s_assignment>* assignments) {
        Assign_(std::move(sites), jobs, false, Latest_Reasonable_Finish_, assignments);
    }

    void Assign_To_Queues(const std::vector<s_site>& sites, const std::vector<s_job>& jobs, std::vector<s_assignment>* assignments) {
        std::vector<s_assignment> fastest;
        Assign_(sites, jobs, true, [](int32_t soonest) { return soonest; }, &fastest);
        const s_outcome target = Outcome_(fastest);
        const int32_t latest = target.finish_turns + std::max(1, target.finish_turns / 4);

        Assign_(sites, jobs, true, [&](int32_t soonest) { return std::max(soonest, latest); }, assignments);
        const s_outcome outcome = Outcome_(*assignments);
        if (outcome.assigned < target.assigned || outcome.finish_turns > latest) *assignments = fastest;
    }

    std::string Colony_List_Text(std::span<const int16_t> colonies) {
        std::vector<std::pair<int16_t, int>> counts;
        for (int16_t colony_idx : colonies) {
            auto it = std::find_if(counts.begin(), counts.end(), [&](const auto& entry) { return entry.first == colony_idx; });
            if (it == counts.end()) {
                counts.push_back({colony_idx, 1});
            } else {
                ++it->second;
            }
        }
        std::string text;
        for (const auto& [colony_idx, count] : counts) {
            if (!text.empty()) text += ", ";
            text += HACCESS::Get_Planet_Name(MOX::colony[colony_idx].planet);
            text += " (" + std::to_string(count) + ")";
        }
        return text;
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
