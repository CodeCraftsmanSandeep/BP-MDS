#include "Utils.h"
#include "Bucket_Partitioned_MDS.h"
#include <chrono>
#include <random>
#include <algorithm>
#include <cmath>
#include <limits>
#include <cstdint>
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <string>
#include <omp.h>

#ifdef BPMDS_USE_CUDA
#include "Cuda_Hotpath.h"
#endif

namespace Bucket_Partitioned_MDS
{
    void Solver::create_buckets(
        const CVRP& cvrp, 
        std::vector <std::vector <node_t>>& buckets) const 
    {
        const int num_buckets = static_cast<int>(buckets.size());
        const int N = cvrp.size();
        if(num_buckets == 1)
        {
            buckets[0].reserve(N);
            for(node_t u = 0; u < N; u++)
            {
                buckets[0].push_back(u);
            }
            return;
        }

        const node_t depot = cvrp.depot();
        for(int i = 0; i < num_buckets; i++)
        {
            buckets[i].push_back(depot);
            buckets[i].reserve(static_cast<size_t>(N) / static_cast<size_t>(num_buckets) + 8);
        }

        const Point& depot_pt = cvrp[depot];
        for(node_t u = 1; u < N; u++)
        {
            const double dx = cvrp[u].x - depot_pt.x;
            const double dy = cvrp[u].y - depot_pt.y;
            if (dx == 0.0 && dy == 0.0)
            {
                buckets[0].push_back(u);
                continue;
            }
            double deg = std::atan2(dy, dx) * 180.0 / PI;
            if (deg < 0.0)
            {
                deg += 360.0;
            }
            int idx = static_cast<int>(deg / alpha);
            if (idx >= num_buckets)
            {
                idx = num_buckets - 1;
            }
            if (idx < 0)
            {
                idx = 0;
            }
            buckets[idx].push_back(u);
        }
    }

    void Solver::get_bucket(
        const CVRP&             cvrp, 
        const double            start_angle, 
        const double            end_angle, 
        std::vector <node_t>&   bucket) const
    {
        const int N = cvrp.size();
        const node_t depot = cvrp.depot();
        bucket.push_back(depot); 

        Unit_Vector_2D xaxis(1, 0);        
        Unit_Vector_2D start_vector(xaxis, start_angle);
        Unit_Vector_2D end_vector(xaxis, end_angle);

        for(node_t u = 1; u < N; u++)  
        {
            Unit_Vector_2D vec(cvrp[depot], cvrp[u]);
            if(vec.is_in_between(start_vector, end_vector))
            {
                bucket.push_back(u);
            }
        }
    }

    namespace {
        int env_int(const char* key, int fallback)
        {
            const char* v = std::getenv(key);
            if (!v || !*v) {
                return fallback;
            }
            return std::atoi(v);
        }

        const char* env_str(const char* key)
        {
            const char* v = std::getenv(key);
            if (!v || !*v) {
                return nullptr;
            }
            return v;
        }

        bool load_warm_sol(
            const char* path,
            const CVRP& cvrp,
            std::vector<std::vector<node_t>>& routes,
            distance_t& cost)
        {
            std::ifstream in(path);
            if (!in)
            {
                return false;
            }
            routes.clear();
            std::string line;
            while (std::getline(in, line))
            {
                if (line.rfind("Route #", 0) != 0)
                {
                    continue;
                }
                const auto colon = line.find(':');
                if (colon == std::string::npos)
                {
                    continue;
                }
                std::istringstream iss(line.substr(colon + 1));
                std::vector<node_t> r;
                int node = 0;
                while (iss >> node)
                {
                    r.push_back(static_cast<node_t>(node));
                }
                if (!r.empty())
                {
                    routes.push_back(std::move(r));
                }
            }
            if (routes.empty())
            {
                return false;
            }
            std::vector<char> seen(static_cast<size_t>(cvrp.size()), 0);
            seen[static_cast<size_t>(cvrp.depot())] = 1;
            cost = 0;
            for (const auto& r : routes)
            {
                capacity_t load = 0;
                const node_t depot = cvrp.depot();
                cost += cvrp.distance_fast(depot, r.front());
                for (size_t i = 0; i < r.size(); ++i)
                {
                    if (r[i] <= 0 || r[i] >= cvrp.size() || seen[static_cast<size_t>(r[i])])
                    {
                        return false;
                    }
                    seen[static_cast<size_t>(r[i])] = 1;
                    load += cvrp[r[i]].demand;
                    if (i + 1 < r.size())
                    {
                        cost += cvrp.distance_fast(r[i], r[i + 1]);
                    }
                }
                cost += cvrp.distance_fast(r.back(), depot);
                if (load > cvrp.capacity())
                {
                    return false;
                }
            }
            for (node_t u = 1; u < cvrp.size(); ++u)
            {
                if (!seen[static_cast<size_t>(u)])
                {
                    return false;
                }
            }
            return true;
        }

        bool cuda_enabled()
        {
#ifdef BPMDS_USE_CUDA
            const char* v = std::getenv("BPMDS_CUDA");
            if (v && (v[0] == '0') && v[1] == '\0') {
                return false;
            }
            return bpmds_cuda_available() != 0;
#else
            return false;
#endif
        }
    } // namespace

    void Solver::construct_mst(
        const CVRP&                         cvrp,
        const std::vector <node_t>&         bucket,
        std::vector <std::vector <node_t>>& adj) const
    {
        // Dense Prim on squared lengths (sqrt is monotone; ties use smallest index).
        // Memory is O(bucket) — never a full-instance N×N matrix.
        const int n = static_cast<int>(bucket.size());
        adj.assign(n, {});
        if (n <= 1)
        {
            return;
        }

        std::vector<double> xs(n), ys(n);
        for (int i = 0; i < n; ++i)
        {
            xs[i] = cvrp[bucket[i]].x;
            ys[i] = cvrp[bucket[i]].y;
        }

#ifdef BPMDS_USE_CUDA
        const int prim_min = env_int("BPMDS_CUDA_PRIM_MIN", 512);
        if (cuda_enabled() && n >= prim_min)
        {
            std::vector<int> parent(n, -1);
            if (bpmds_cuda_prim_mst(xs.data(), ys.data(), n, parent.data()) == 0)
            {
                bool ok = true;
                for (int i = 1; i < n; ++i)
                {
                    const int p = parent[i];
                    if (p < 0 || p >= n)
                    {
                        ok = false;
                        break;
                    }
                    adj[p].push_back(i);
                    adj[i].push_back(p);
                }
                int edges = 0;
                for (int i = 0; i < n; ++i)
                {
                    edges += static_cast<int>(adj[i].size());
                }
                if (ok && edges == 2 * (n - 1))
                {
                    return;
                }
                adj.assign(n, {});
            }
        }
#endif

        constexpr double kInf = std::numeric_limits<double>::infinity();
        std::vector<double> best(n, kInf);
        std::vector<int> parent(n, -1);
        std::vector<char> in_tree(n, 0);

        in_tree[0] = 1;
        for (int j = 1; j < n; ++j)
        {
            const double dx = xs[0] - xs[j];
            const double dy = ys[0] - ys[j];
            best[j] = dx * dx + dy * dy;
            parent[j] = 0;
        }

        for (int added = 1; added < n; ++added)
        {
            int v = -1;
            double best_w = kInf;
            for (int j = 1; j < n; ++j)
            {
                if (!in_tree[j] && best[j] < best_w)
                {
                    best_w = best[j];
                    v = j;
                }
            }
            if (v < 0)
            {
                break;
            }

            in_tree[v] = 1;
            adj[parent[v]].push_back(v);
            adj[v].push_back(parent[v]);

            const double xv = xs[v];
            const double yv = ys[v];
            for (int w = 0; w < n; ++w)
            {
                if (in_tree[w])
                {
                    continue;
                }
                const double dx = xv - xs[w];
                const double dy = yv - ys[w];
                const double dw = dx * dx + dy * dy;
                if (dw < best[w])
                {
                    best[w] = dw;
                    parent[w] = v;
                }
            }
        }
    }

    distance_t Solver::get_route_distance(
        const CVRP&                 cvrp,
        const std::vector <node_t>& route) const
    {
        node_t prev_node = cvrp.depot();
        distance_t cost = 0;

        for(auto& node: route)
        {
            cost += cvrp.distance_fast(prev_node, node);
            prev_node = node;
        }
        cost += cvrp.distance_fast(prev_node, cvrp.depot());

        return cost;
    }

    void Solver::tsp_approx(
        const CVRP&             cvrp, 
        std::vector<node_t>&    cities, 
        std::vector<node_t>&    tour, 
        const int               ncities) const 
    {
        node_t i, j;
        node_t ClosePt = 0;
        distance_t CloseDist;

        std::copy(cities.begin(), cities.end() - 1, tour.begin() + 1);
        tour[0] = cities.back();

        for (i = 1; i < ncities; i++) 
        {
            distance_t ThisX = cvrp[tour[i - 1]].x;
            distance_t ThisY = cvrp[tour[i - 1]].y;
            CloseDist = DBL_MAX;

            for (j = ncities - 1;; j--) 
            {
                distance_t ThisDist = (cvrp[tour[j]].x - ThisX) * (cvrp[tour[j]].x - ThisX);
                if (ThisDist <= CloseDist) 
                {
                    ThisDist += (cvrp[tour[j]].y - ThisY) * (cvrp[tour[j]].y - ThisY);
                    if (ThisDist <= CloseDist) 
                    {
                        if (j < i)
                        {
                            break;
                        }
                        CloseDist = ThisDist;
                        ClosePt = j;
                    }
                }
            }

            auto temp = tour[i];
            tour[i] = tour[ClosePt];
            tour[ClosePt] = temp;
        }
    }

    std::vector<std::vector<node_t>> Solver::process_tsp_approx(
        const CVRP&                             cvrp, 
        const std::vector<std::vector<node_t>>& sol_routes) const 
    {
        std::vector<std::vector<node_t>> modifiedRoutes;
        const int num_routes = sol_routes.size();
        modifiedRoutes.reserve(sol_routes.size());

        for(int i = 0; i < num_routes; i++)
        {
            int sz = sol_routes[i].size();
            std::vector<node_t> cities = sol_routes[i];
            cities.push_back(cvrp.depot()); 
            std::vector<node_t> tour(sz + 1);
            tsp_approx(cvrp, cities, tour, sz + 1);

            std::vector<node_t> curr_route; 
            curr_route.reserve(sz);
            for (int kk = 1; kk < sz + 1; ++kk) 
            { 
                curr_route.push_back(tour[kk]); 
            } 
            modifiedRoutes.push_back(std::move(curr_route));
        }
        return modifiedRoutes;
    }

    void Solver::tsp_2OPT(
        const CVRP&             cvrp, 
        std::vector <node_t>&   cities, 
        std::vector <node_t>&   /*tour*/, 
        int                     ncities) const
    {
        // O(1) edge-length delta; kMaxPasses caps rare FP oscillation.
        const node_t depot = cvrp.depot();

#ifdef BPMDS_USE_CUDA
        const int opt_min = env_int("BPMDS_CUDA_2OPT_MIN", 128);
        if (cuda_enabled() && ncities >= opt_min)
        {
            const int N = cvrp.size();
            std::vector<double> cx(N), cy(N);
            for (int i = 0; i < N; ++i)
            {
                cx[i] = cvrp[i].x;
                cy[i] = cvrp[i].y;
            }
            if (bpmds_cuda_tsp_2opt(
                    cities.data(), ncities, cx.data(), cy.data(), N, depot)
                == 0)
            {
                return;
            }
        }
#endif

        int improve = 0;
        int passes = 0;
        constexpr int kMaxPasses = 32;

        while (improve < 2 && passes < kMaxPasses) 
        {
            ++passes;
            for (int i = 0; i < ncities - 1; i++) 
            {
                for (int k = i + 1; k < ncities; k++) 
                {
                    const node_t left  = (i == 0) ? depot : cities[i - 1];
                    const node_t right = (k + 1 == ncities) ? depot : cities[k + 1];
                    const node_t a = cities[i];
                    const node_t b = cities[k];

                    const double delta =
                        cvrp.distance_fast(left, b) + cvrp.distance_fast(a, right)
                        - cvrp.distance_fast(left, a) - cvrp.distance_fast(b, right);

                    if (delta < -1e-12) 
                    {
                        std::reverse(cities.begin() + i, cities.begin() + k + 1);
                        improve = 0;
                    }
                }
            }
            improve++;
        }
    }

    void Solver::tsp_or_opt(
        const CVRP& cvrp,
        std::vector<node_t>& cities) const
    {
        // Or-opt: move a consecutive segment of length L∈{1,2,3} (L=1 ≡ relocate).
        const int n = static_cast<int>(cities.size());
        if (n < 2)
        {
            return;
        }
        const node_t depot = cvrp.depot();
        auto pred = [&](int idx) -> node_t {
            return idx <= 0 ? depot : cities[idx - 1];
        };

        int passes = 0;
        constexpr int kMaxPasses = 16;
        bool improved = true;
        while (improved && passes < kMaxPasses)
        {
            improved = false;
            ++passes;
            const int nn = static_cast<int>(cities.size());
            for (int L = 1; L <= 3 && L < nn; ++L)
            {
                for (int i = 0; i + L <= nn; ++i)
                {
                    const node_t left = pred(i);
                    const node_t right = (i + L < nn) ? cities[i + L] : depot;
                    const node_t seg_first = cities[i];
                    const node_t seg_last = cities[i + L - 1];
                    const double remove_delta =
                        cvrp.distance_fast(left, right)
                        - cvrp.distance_fast(left, seg_first)
                        - cvrp.distance_fast(seg_last, right);

                    for (int p = 0; p <= nn - L; ++p)
                    {
                        // p = insert index in the route after removal.
                        if (p == i || p == i + 1)
                        {
                            continue;
                        }
                        int orig_before;
                        int orig_after;
                        if (p <= i)
                        {
                            orig_before = p - 1;
                            orig_after = p;
                        }
                        else
                        {
                            orig_before = p + L - 1;
                            orig_after = p + L;
                        }
                        const node_t ins_left =
                            (orig_before < 0) ? depot : cities[orig_before];
                        const node_t ins_right =
                            (orig_after >= nn) ? depot : cities[orig_after];

                        const double insert_delta =
                            cvrp.distance_fast(ins_left, seg_first)
                            + cvrp.distance_fast(seg_last, ins_right)
                            - cvrp.distance_fast(ins_left, ins_right);
                        if (remove_delta + insert_delta < -1e-12)
                        {
                            std::vector<node_t> seg(
                                cities.begin() + i, cities.begin() + i + L);
                            cities.erase(
                                cities.begin() + i, cities.begin() + i + L);
                            cities.insert(
                                cities.begin() + p, seg.begin(), seg.end());
                            improved = true;
                            break;
                        }
                    }
                    if (improved)
                    {
                        break;
                    }
                }
                if (improved)
                {
                    break;
                }
            }
        }
    }

    void Solver::tsp_3opt(
        const CVRP& cvrp,
        std::vector<node_t>& cities) const
    {
        // Cheap span-limited 3-opt. Caps route length + span so ls=2 stays
        // near ls=1 wall time (full-route O(n·span²)·cost blew Toscana).
        // ls>=2 uses a slightly wider window for FILO2x gap hunts.
        const int n = static_cast<int>(cities.size());
        const int n_cap = (this->ls >= 2) ? 64 : 48;
        const int kSpan = (this->ls >= 2) ? 16 : 12;
        const int kMaxPasses = (this->ls >= 2) ? 5 : 3;
        if (n < 4 || n > n_cap)
        {
            return;
        }

        auto cost_of = [&](const std::vector<node_t>& r) {
            return get_route_distance(cvrp, r);
        };

        int passes = 0;
        bool improved = true;
        while (improved && passes < kMaxPasses)
        {
            improved = false;
            ++passes;
            double best_cost = cost_of(cities);
            std::vector<node_t> best = cities;
            const int nn = static_cast<int>(cities.size());

            for (int i = 1; i < nn - 2; ++i)
            {
                const int j_hi = std::min(nn - 1, i + kSpan);
                for (int j = i + 1; j < j_hi; ++j)
                {
                    const int k_hi = std::min(nn, i + kSpan);
                    for (int k = j + 1; k < k_hi; ++k)
                    {
                        // Segment swap only (no reverse fan-out).
                        std::vector<node_t> cand;
                        cand.reserve(nn);
                        cand.insert(
                            cand.end(), cities.begin(), cities.begin() + i);
                        cand.insert(
                            cand.end(), cities.begin() + j, cities.begin() + k);
                        cand.insert(
                            cand.end(), cities.begin() + i, cities.begin() + j);
                        cand.insert(
                            cand.end(), cities.begin() + k, cities.end());
                        const double c = cost_of(cand);
                        if (c + 1e-12 < best_cost)
                        {
                            best_cost = c;
                            best = std::move(cand);
                            improved = true;
                        }
                    }
                }
            }
            if (improved)
            {
                cities = std::move(best);
            }
        }
    }

    void Solver::polish_route(
        const CVRP& cvrp,
        std::vector<node_t>& cities) const
    {
        const int sz = static_cast<int>(cities.size());
        if (sz <= 2)
        {
            return;
        }
        std::vector<node_t> tour(sz);
        tsp_2OPT(cvrp, cities, tour, sz);
        if (this->ls >= 1)
        {
            tsp_or_opt(cvrp, cities);
        }
        if (this->ls >= 2)
        {
            tsp_3opt(cvrp, cities);
            // Re-tighten after 3-opt.
            tsp_or_opt(cvrp, cities);
            tsp_2OPT(cvrp, cities, tour, static_cast<int>(cities.size()));
        }
    }

    void Solver::inter_route_relocate(
        const CVRP& cvrp,
        std::vector<std::vector<node_t>>& routes) const
    {
        if (this->ls < 1 || routes.size() < 2)
        {
            return;
        }
        const node_t depot = cvrp.depot();
        const capacity_t Q = cvrp.capacity();

        auto route_load = [&](const std::vector<node_t>& r) {
            capacity_t load = 0;
            for (node_t u : r)
            {
                load += cvrp[u].demand;
            }
            return load;
        };

        int passes = 0;
        constexpr int kMaxPasses = 8;
        bool improved = true;
        while (improved && passes < kMaxPasses)
        {
            improved = false;
            ++passes;
            for (size_t r1 = 0; r1 < routes.size(); ++r1)
            {
                if (routes[r1].empty())
                {
                    continue;
                }
                for (size_t i = 0; i < routes[r1].size(); ++i)
                {
                    const node_t u = routes[r1][i];
                    const capacity_t dem = cvrp[u].demand;
                    const node_t left =
                        (i == 0) ? depot : routes[r1][i - 1];
                    const node_t right = (i + 1 == routes[r1].size())
                        ? depot
                        : routes[r1][i + 1];
                    const double remove_delta =
                        cvrp.distance_fast(left, right)
                        - cvrp.distance_fast(left, u)
                        - cvrp.distance_fast(u, right);

                    for (size_t r2 = 0; r2 < routes.size(); ++r2)
                    {
                        if (r2 == r1)
                        {
                            continue;
                        }
                        if (route_load(routes[r2]) + dem > Q + 1e-9)
                        {
                            continue;
                        }
                        for (size_t p = 0; p <= routes[r2].size(); ++p)
                        {
                            const node_t ins_left =
                                (p == 0) ? depot : routes[r2][p - 1];
                            const node_t ins_right =
                                (p == routes[r2].size()) ? depot
                                                         : routes[r2][p];
                            const double insert_delta =
                                cvrp.distance_fast(ins_left, u)
                                + cvrp.distance_fast(u, ins_right)
                                - cvrp.distance_fast(ins_left, ins_right);
                            if (remove_delta + insert_delta < -1e-12)
                            {
                                routes[r1].erase(routes[r1].begin() + static_cast<long>(i));
                                routes[r2].insert(
                                    routes[r2].begin() + static_cast<long>(p), u);
                                if (routes[r1].empty())
                                {
                                    routes.erase(routes.begin() + static_cast<long>(r1));
                                }
                                improved = true;
                                break;
                            }
                        }
                        if (improved)
                        {
                            break;
                        }
                    }
                    if (improved)
                    {
                        break;
                    }
                }
                if (improved)
                {
                    break;
                }
            }
        }
    }

    void Solver::inter_route_exchange(
        const CVRP& cvrp,
        std::vector<std::vector<node_t>>& routes) const
    {
        // Swap one customer from r1 with one from r2 (capacity-feasible).
        if (this->ls < 1 || routes.size() < 2)
        {
            return;
        }
        const node_t depot = cvrp.depot();
        const capacity_t Q = cvrp.capacity();
        constexpr int kMaxRouteLen = 80;

        auto route_load = [&](const std::vector<node_t>& r) {
            capacity_t load = 0;
            for (node_t u : r)
            {
                load += cvrp[u].demand;
            }
            return load;
        };

        std::vector<capacity_t> loads(routes.size());
        for (size_t r = 0; r < routes.size(); ++r)
        {
            loads[r] = route_load(routes[r]);
        }

        int passes = 0;
        constexpr int kMaxPasses = 4;
        bool improved = true;
        while (improved && passes < kMaxPasses)
        {
            improved = false;
            ++passes;
            for (size_t r1 = 0; r1 < routes.size(); ++r1)
            {
                if (static_cast<int>(routes[r1].size()) > kMaxRouteLen)
                {
                    continue;
                }
                for (size_t i = 0; i < routes[r1].size(); ++i)
                {
                    const node_t u = routes[r1][i];
                    const capacity_t du = cvrp[u].demand;
                    const node_t l1 = (i == 0) ? depot : routes[r1][i - 1];
                    const node_t rgt1 = (i + 1 == routes[r1].size())
                        ? depot
                        : routes[r1][i + 1];

                    for (size_t r2 = r1 + 1; r2 < routes.size(); ++r2)
                    {
                        if (static_cast<int>(routes[r2].size()) > kMaxRouteLen)
                        {
                            continue;
                        }
                        for (size_t j = 0; j < routes[r2].size(); ++j)
                        {
                            const node_t v = routes[r2][j];
                            const capacity_t dv = cvrp[v].demand;
                            if (loads[r1] - du + dv > Q + 1e-9)
                            {
                                continue;
                            }
                            if (loads[r2] - dv + du > Q + 1e-9)
                            {
                                continue;
                            }
                            const node_t l2 =
                                (j == 0) ? depot : routes[r2][j - 1];
                            const node_t rgt2 = (j + 1 == routes[r2].size())
                                ? depot
                                : routes[r2][j + 1];
                            const double delta =
                                cvrp.distance_fast(l1, v)
                                + cvrp.distance_fast(v, rgt1)
                                + cvrp.distance_fast(l2, u)
                                + cvrp.distance_fast(u, rgt2)
                                - cvrp.distance_fast(l1, u)
                                - cvrp.distance_fast(u, rgt1)
                                - cvrp.distance_fast(l2, v)
                                - cvrp.distance_fast(v, rgt2);
                            if (delta < -1e-12)
                            {
                                routes[r1][i] = v;
                                routes[r2][j] = u;
                                loads[r1] = loads[r1] - du + dv;
                                loads[r2] = loads[r2] - dv + du;
                                improved = true;
                                break;
                            }
                        }
                        if (improved)
                        {
                            break;
                        }
                    }
                    if (improved)
                    {
                        break;
                    }
                }
                if (improved)
                {
                    break;
                }
            }
        }
    }

    void Solver::inter_route_cross(
        const CVRP& cvrp,
        std::vector<std::vector<node_t>>& routes) const
    {
        // 2-opt*: swap tails. Strided cuts + route-size cap keep this cheap.
        if (this->ls < 1 || routes.size() < 2)
        {
            return;
        }
        const node_t depot = cvrp.depot();
        const capacity_t Q = cvrp.capacity();
        constexpr int kMaxRouteLen = 64;
        constexpr int kMaxPasses = 4;

        auto prefix_loads = [&](const std::vector<node_t>& r) {
            std::vector<capacity_t> pref(r.size() + 1, 0);
            for (size_t t = 0; t < r.size(); ++t)
            {
                pref[t + 1] = pref[t] + cvrp[r[t]].demand;
            }
            return pref;
        };

        auto cut_stride = [](int n) {
            // ~16 cut samples per route.
            return std::max(1, (n + 15) / 16);
        };

        int passes = 0;
        bool improved = true;
        while (improved && passes < kMaxPasses)
        {
            improved = false;
            ++passes;
            for (size_t r1 = 0; r1 < routes.size(); ++r1)
            {
                if (routes[r1].empty()
                    || static_cast<int>(routes[r1].size()) > kMaxRouteLen)
                {
                    continue;
                }
                auto pref1 = prefix_loads(routes[r1]);
                const capacity_t tot1 = pref1.back();
                const int n1 = static_cast<int>(routes[r1].size());
                const int s1 = cut_stride(n1);
                for (size_t r2 = r1 + 1; r2 < routes.size(); ++r2)
                {
                    if (routes[r2].empty()
                        || static_cast<int>(routes[r2].size()) > kMaxRouteLen)
                    {
                        continue;
                    }
                    auto pref2 = prefix_loads(routes[r2]);
                    const capacity_t tot2 = pref2.back();
                    const int n2 = static_cast<int>(routes[r2].size());
                    const int s2 = cut_stride(n2);

                    for (int i = -1; i < n1; i += (i < 0 ? 1 : s1))
                    {
                        const capacity_t head1 =
                            (i < 0) ? 0 : pref1[static_cast<size_t>(i) + 1];
                        const capacity_t tail1 = tot1 - head1;
                        const node_t a = (i < 0)
                            ? depot
                            : routes[r1][static_cast<size_t>(i)];
                        const node_t b =
                            (i + 1 >= n1)
                            ? depot
                            : routes[r1][static_cast<size_t>(i + 1)];

                        for (int j = -1; j < n2; j += (j < 0 ? 1 : s2))
                        {
                            const capacity_t head2 =
                                (j < 0) ? 0 : pref2[static_cast<size_t>(j) + 1];
                            const capacity_t tail2 = tot2 - head2;
                            if (tail1 == 0 && tail2 == 0)
                            {
                                continue;
                            }
                            if (head1 + tail2 > Q + 1e-9
                                || head2 + tail1 > Q + 1e-9)
                            {
                                continue;
                            }
                            const node_t c = (j < 0)
                                ? depot
                                : routes[r2][static_cast<size_t>(j)];
                            const node_t d =
                                (j + 1 >= n2)
                                ? depot
                                : routes[r2][static_cast<size_t>(j + 1)];

                            const double delta =
                                cvrp.distance_fast(a, d)
                                + cvrp.distance_fast(c, b)
                                - cvrp.distance_fast(a, b)
                                - cvrp.distance_fast(c, d);
                            if (delta >= -1e-12)
                            {
                                continue;
                            }

                            std::vector<node_t> new1;
                            std::vector<node_t> new2;
                            new1.reserve(routes[r1].size() + routes[r2].size());
                            new2.reserve(routes[r1].size() + routes[r2].size());
                            if (i >= 0)
                            {
                                new1.insert(
                                    new1.end(),
                                    routes[r1].begin(),
                                    routes[r1].begin() + i + 1);
                            }
                            if (j + 1 < n2)
                            {
                                new1.insert(
                                    new1.end(),
                                    routes[r2].begin() + j + 1,
                                    routes[r2].end());
                            }
                            if (j >= 0)
                            {
                                new2.insert(
                                    new2.end(),
                                    routes[r2].begin(),
                                    routes[r2].begin() + j + 1);
                            }
                            if (i + 1 < n1)
                            {
                                new2.insert(
                                    new2.end(),
                                    routes[r1].begin() + i + 1,
                                    routes[r1].end());
                            }
                            routes[r1] = std::move(new1);
                            routes[r2] = std::move(new2);
                            if (routes[r1].empty() || routes[r2].empty())
                            {
                                routes.erase(
                                    std::remove_if(
                                        routes.begin(),
                                        routes.end(),
                                        [](const std::vector<node_t>& r) {
                                            return r.empty();
                                        }),
                                    routes.end());
                            }
                            improved = true;
                            break;
                        }
                        if (improved)
                        {
                            break;
                        }
                    }
                    if (improved)
                    {
                        break;
                    }
                }
                if (improved)
                {
                    break;
                }
            }
        }
    }

    std::vector<std::vector<node_t>> Solver::process_2OPT(
        const CVRP&                             cvrp, 
        const std::vector<std::vector<node_t>>& routes) const
    {
        std::vector<std::vector<node_t>> processed_routes;
        int nroutes = routes.size();
        processed_routes.reserve(nroutes);

        for (int i = 0; i < nroutes; ++i) 
        {
            std::vector<node_t> cities = routes[i];
            polish_route(cvrp, cities);
            processed_routes.push_back(std::move(cities));
        }

        return processed_routes;
    }

    void Solver::process_routes(
        const CVRP& cvrp,
        std::vector<std::vector<node_t>>& routes, 
        distance_t& total_cost) const
    {
        auto processed_routes1  = process_tsp_approx(cvrp, routes);
        processed_routes1       = process_2OPT(cvrp, processed_routes1);
        auto processed_routes2  = process_2OPT(cvrp, routes);

        double min_cost = 0;
        for(size_t i = 0; i < routes.size(); i++)
        {
            auto route_cost     = get_route_distance(cvrp, routes[i]);
            auto route_cost1    = get_route_distance(cvrp, processed_routes1[i]);
            auto route_cost2    = get_route_distance(cvrp, processed_routes2[i]); 

            if(std::min(route_cost1, route_cost2) >= route_cost)
            {
                min_cost        += route_cost;
            }
            else if(std::min(route_cost1, route_cost) >= route_cost2)
            {
                routes[i]       = std::move(processed_routes2[i]);
                min_cost        += route_cost2;
            }
            else
            {
                routes[i]       = std::move(processed_routes1[i]);
                min_cost        += route_cost1;   
            }
        }

        if (this->ls >= 1)
        {
            // Outer rounds: inter-route suite can unlock further moves after
            // a polish pass. ls=1 keeps a single round (dual-constraint safe);
            // ls>=2 hunts gap with a few extra rounds under soft time budgets.
            const int outer = (this->ls >= 2) ? 4 : 1;
            for (int round = 0; round < outer; ++round)
            {
                const double before = min_cost;
                inter_route_relocate(cvrp, routes);
                inter_route_exchange(cvrp, routes);
                inter_route_cross(cvrp, routes);
                for (auto& r : routes)
                {
                    polish_route(cvrp, r);
                }
                min_cost = 0;
                for (const auto& r : routes)
                {
                    min_cost += get_route_distance(cvrp, r);
                }
                if (!(min_cost + 1e-9 < before))
                {
                    break;
                }
            }
        }

        total_cost = min_cost;
    }

    void Solver::ils_ruin_recreate(
        const CVRP& cvrp,
        std::vector<std::vector<node_t>>& routes,
        distance_t& total_cost,
        double time_budget_s,
        unsigned ils_seed) const
    {
        // Path A: subset ruin-recreate. Random global customer ruin never
        // accepts on ~8k-route FILO2/I solutions; instead pull 2–4 whole
        // routes, dump customers, cheapest-insert rebuild + intra-route LS,
        // keep only strict improvements.
        if (routes.size() < 2 || time_budget_s <= 0.0)
        {
            return;
        }

        const node_t depot = cvrp.depot();
        const capacity_t Q = cvrp.capacity();
        const int group_min = std::max(2, env_int("BPMDS_ILS_GROUP_MIN", 2));
        const int group_max = std::max(group_min, env_int("BPMDS_ILS_GROUP_MAX", 6));
        const int max_route_len = std::max(32, env_int("BPMDS_ILS_MAX_ROUTE_LEN", 120));

        auto route_load = [&](const std::vector<node_t>& r) {
            capacity_t load = 0;
            for (node_t u : r)
            {
                load += cvrp[u].demand;
            }
            return load;
        };

        auto insert_delta = [&](const std::vector<node_t>& r, size_t pos, node_t u) {
            const node_t left = (pos == 0) ? depot : r[pos - 1];
            const node_t right = (pos == r.size()) ? depot : r[pos];
            return cvrp.distance_fast(left, u) + cvrp.distance_fast(u, right)
                - cvrp.distance_fast(left, right);
        };

        auto polish_route = [&](std::vector<node_t>& r) {
            if (r.size() < 4)
            {
                return;
            }
            std::vector<node_t> tour(r.size());
            tsp_2OPT(cvrp, r, tour, static_cast<int>(r.size()));
            if (this->ls >= 1)
            {
                tsp_or_opt(cvrp, r);
                tsp_2OPT(cvrp, r, tour, static_cast<int>(r.size()));
            }
        };

        std::mt19937 rng(
            0xC0FFEEu ^ static_cast<unsigned>(routes.size()) ^ ils_seed
            ^ (static_cast<unsigned>(env_int("BPMDS_ILS_SEED", 0)) * 0x9e3779b9u));
        const auto t0 = std::chrono::high_resolution_clock::now();
        int accepted = 0;
        int iters = 0;
        distance_t best_cost = total_cost;
        // Split wall: subset rebuild then spatial relocate.
        const double phase1_frac =
            std::min(0.8, std::max(0.2, env_int("BPMDS_ILS_P1_PCT", 30) / 100.0));
        const double phase1_budget = time_budget_s * phase1_frac;

        std::cerr << "[bpmds] ILS subset-ruin budget=" << std::fixed
                  << std::setprecision(1) << phase1_budget
                  << "s (of " << time_budget_s << ")"
                  << " group=" << group_min << ".." << group_max << "\n"
                  << std::flush;

        while (true)
        {
            const auto now = std::chrono::high_resolution_clock::now();
            const double elapsed =
                std::chrono::duration<double>(now - t0).count();
            if (elapsed >= phase1_budget)
            {
                break;
            }
            ++iters;

            std::vector<size_t> nonempty;
            nonempty.reserve(routes.size());
            for (size_t i = 0; i < routes.size(); ++i)
            {
                if (!routes[i].empty())
                {
                    nonempty.push_back(i);
                }
            }
            if (static_cast<int>(nonempty.size()) < group_min)
            {
                break;
            }

            std::uniform_int_distribution<int> gdist(
                group_min,
                std::min(group_max, static_cast<int>(nonempty.size())));
            const int g = gdist(rng);

            // Mix: index-adjacent survivors, spatially near routes, random.
            std::vector<size_t> pick;
            pick.reserve(static_cast<size_t>(g));
            std::uniform_int_distribution<size_t> route_pick(0, nonempty.size() - 1);
            const size_t seed_ni = route_pick(rng);
            const size_t seed_ri = nonempty[seed_ni];
            pick.push_back(seed_ri);
            const node_t seed_u = routes[seed_ri][rng() % routes[seed_ri].size()];
            const unsigned mode = rng() % 3u;
            if (mode == 0u)
            {
                // Contiguous window in the nonempty list.
                const size_t start = (seed_ni + 1 > static_cast<size_t>(g - 1))
                    ? seed_ni - static_cast<size_t>(g - 1)
                    : 0;
                for (size_t k = start;
                     k < nonempty.size() && static_cast<int>(pick.size()) < g;
                     ++k)
                {
                    if (nonempty[k] == seed_ri)
                    {
                        continue;
                    }
                    pick.push_back(nonempty[k]);
                }
            }
            else if (mode == 1u)
            {
                // Spatially near: sample candidates, keep closest by depot-side node.
                struct Cand
                {
                    double d;
                    size_t ri;
                };
                std::vector<Cand> cands;
                cands.reserve(96);
                const int samples = std::min(96, static_cast<int>(nonempty.size()));
                for (int s = 0; s < samples; ++s)
                {
                    const size_t ri = nonempty[route_pick(rng)];
                    if (ri == seed_ri || routes[ri].empty())
                    {
                        continue;
                    }
                    const node_t v = routes[ri][0];
                    cands.push_back(Cand{cvrp.distance_fast(seed_u, v), ri});
                }
                if (!cands.empty())
                {
                    const size_t mid = std::min(cands.size(), static_cast<size_t>(g));
                    std::partial_sort(
                        cands.begin(),
                        cands.begin() + static_cast<std::ptrdiff_t>(mid),
                        cands.end(),
                        [](const Cand& a, const Cand& b) { return a.d < b.d; });
                    for (size_t i = 0;
                         i < cands.size() && static_cast<int>(pick.size()) < g;
                         ++i)
                    {
                        if (std::find(pick.begin(), pick.end(), cands[i].ri) == pick.end())
                        {
                            pick.push_back(cands[i].ri);
                        }
                    }
                }
            }
            while (static_cast<int>(pick.size()) < g)
            {
                const size_t cand = nonempty[route_pick(rng)];
                if (std::find(pick.begin(), pick.end(), cand) == pick.end())
                {
                    pick.push_back(cand);
                }
            }

            // Snapshot + collect customers; measure old subset cost.
            std::vector<std::pair<size_t, std::vector<node_t>>> snapshots;
            snapshots.reserve(pick.size());
            std::vector<node_t> customers;
            customers.reserve(64);
            distance_t old_sub = 0;
            for (size_t ri : pick)
            {
                snapshots.push_back({ri, routes[ri]});
                old_sub += get_route_distance(cvrp, routes[ri]);
                customers.insert(customers.end(), routes[ri].begin(), routes[ri].end());
                routes[ri].clear();
            }
            if (customers.size() < 2)
            {
                for (auto& s : snapshots)
                {
                    routes[s.first] = std::move(s.second);
                }
                continue;
            }

            std::shuffle(customers.begin(), customers.end(), rng);

            // Rebuild into the same route slots via cheapest insertion.
            bool failed = false;
            for (node_t u : customers)
            {
                const capacity_t du = cvrp[u].demand;
                double best_delta = std::numeric_limits<double>::infinity();
                size_t best_slot = 0;
                size_t best_p = 0;
                bool found = false;
                for (size_t si = 0; si < pick.size(); ++si)
                {
                    auto& r = routes[pick[si]];
                    if (static_cast<int>(r.size()) >= max_route_len)
                    {
                        continue;
                    }
                    if (route_load(r) + du > Q)
                    {
                        continue;
                    }
                    for (size_t p = 0; p <= r.size(); ++p)
                    {
                        const double d = insert_delta(r, p, u);
                        if (d + 1e-12 < best_delta)
                        {
                            best_delta = d;
                            best_slot = si;
                            best_p = p;
                            found = true;
                        }
                    }
                }
                if (!found)
                {
                    failed = true;
                    break;
                }
                auto& r = routes[pick[best_slot]];
                r.insert(r.begin() + static_cast<std::ptrdiff_t>(best_p), u);
            }

            if (failed)
            {
                for (auto& s : snapshots)
                {
                    routes[s.first] = std::move(s.second);
                }
                continue;
            }

            // Intra polish always; inter-route only on near/better candidates
            // so most reject iters stay cheap.
            std::vector<std::vector<node_t>> sub;
            sub.reserve(pick.size());
            for (size_t ri : pick)
            {
                sub.push_back(std::move(routes[ri]));
            }
            for (auto& r : sub)
            {
                if (!r.empty())
                {
                    polish_route(r);
                }
            }
            auto sub_cost = [&]() {
                distance_t c = 0;
                for (const auto& r : sub)
                {
                    c += get_route_distance(cvrp, r);
                }
                return c;
            };
            distance_t new_sub = sub_cost();
            const bool near = (new_sub <= old_sub * 1.002);
            if (near && this->ls >= 1 && sub.size() >= 2)
            {
                inter_route_relocate(cvrp, sub);
                inter_route_exchange(cvrp, sub);
                inter_route_cross(cvrp, sub);
                for (auto& r : sub)
                {
                    if (!r.empty())
                    {
                        polish_route(r);
                    }
                }
                new_sub = sub_cost();
            }
            if (!(new_sub + 1e-9 < old_sub))
            {
                for (auto& s : snapshots)
                {
                    routes[s.first] = std::move(s.second);
                }
                continue;
            }
            for (size_t i = 0; i < pick.size(); ++i)
            {
                routes[pick[i]] = std::move(sub[i]);
            }

            total_cost += (new_sub - old_sub);
            ++accepted;
            if (total_cost + 1e-9 < best_cost)
            {
                best_cost = total_cost;
                std::cerr << "[bpmds] ILS accept#" << accepted
                          << " iters=" << iters
                          << " cost=" << std::setprecision(4) << total_cost
                          << " elapsed=" << std::setprecision(1) << elapsed
                          << "s\n"
                          << std::flush;
            }
        }

        // Phase 2: spatial relocate + swap, improving-only (RRT regressed).
        {
            const auto t1 = std::chrono::high_resolution_clock::now();
            const double used =
                std::chrono::duration<double>(t1 - t0).count();
            const double remain_after_p1 = std::max(0.0, time_budget_s - used);
            const bool deep = env_int("BPMDS_ILS_DEEP", 1) != 0;
            const double p2_frac =
                std::min(0.8, std::max(0.1, env_int("BPMDS_ILS_P2_PCT", 25) / 100.0));
            const double phase2 = deep
                ? std::min(remain_after_p1, time_budget_s * p2_frac)
                : remain_after_p1;
            const int knn = std::max(8, env_int("BPMDS_ILS_KNN", 48));
            const int sample_n = std::max(knn * 2, env_int("BPMDS_ILS_KNN_SAMPLE", 192));
            int p2_acc = 0;
            int p2_iters = 0;
            if (phase2 > 1.0)
            {
                std::cerr << "[bpmds] ILS spatial+swap budget="
                          << std::setprecision(1) << phase2
                          << "s knn=" << knn << "\n"
                          << std::flush;
                const auto p2t0 = std::chrono::high_resolution_clock::now();
                while (true)
                {
                    const auto now = std::chrono::high_resolution_clock::now();
                    if (std::chrono::duration<double>(now - p2t0).count() >= phase2)
                    {
                        break;
                    }
                    ++p2_iters;

                    std::vector<size_t> nonempty;
                    nonempty.reserve(routes.size());
                    for (size_t i = 0; i < routes.size(); ++i)
                    {
                        if (!routes[i].empty())
                        {
                            nonempty.push_back(i);
                        }
                    }
                    if (nonempty.size() < 2)
                    {
                        break;
                    }
                    std::uniform_int_distribution<size_t> rp(0, nonempty.size() - 1);
                    const size_t r1 = nonempty[rp(rng)];
                    if (routes[r1].empty())
                    {
                        continue;
                    }
                    std::uniform_int_distribution<size_t> pp(0, routes[r1].size() - 1);
                    const size_t i1 = pp(rng);
                    const node_t u = routes[r1][i1];
                    const capacity_t du = cvrp[u].demand;

                    struct Cand { double d; size_t ri; };
                    std::vector<Cand> cands;
                    cands.reserve(static_cast<size_t>(sample_n));
                    const int samples = std::min(sample_n, static_cast<int>(nonempty.size()));
                    for (int s = 0; s < samples; ++s)
                    {
                        const size_t ri = nonempty[rp(rng)];
                        if (ri == r1 || routes[ri].empty())
                        {
                            continue;
                        }
                        cands.push_back(Cand{cvrp.distance_fast(u, routes[ri][0]), ri});
                    }
                    if (cands.empty())
                    {
                        continue;
                    }
                    const size_t mid = std::min(cands.size(), static_cast<size_t>(knn));
                    std::partial_sort(
                        cands.begin(),
                        cands.begin() + static_cast<std::ptrdiff_t>(mid),
                        cands.end(),
                        [](const Cand& a, const Cand& b) { return a.d < b.d; });

                    enum class MoveKind { Relocate, Swap };
                    MoveKind kind = MoveKind::Relocate;
                    double best_delta = 0.0; // improving only
                    size_t best_r = 0;
                    size_t best_p = 0;
                    size_t best_j = 0;
                    bool found = false;

                    const node_t left1 = (i1 == 0) ? depot : routes[r1][i1 - 1];
                    const node_t right1 = (i1 + 1 == routes[r1].size())
                        ? depot
                        : routes[r1][i1 + 1];
                    const double remove_gain =
                        cvrp.distance_fast(left1, right1)
                        - cvrp.distance_fast(left1, u)
                        - cvrp.distance_fast(u, right1);

                    for (size_t ci = 0; ci < mid; ++ci)
                    {
                        const size_t r2 = cands[ci].ri;
                        auto& dest = routes[r2];
                        if (static_cast<int>(dest.size()) < max_route_len
                            && route_load(dest) + du <= Q)
                        {
                            for (size_t p = 0; p <= dest.size(); ++p)
                            {
                                const double d = insert_delta(dest, p, u) + remove_gain;
                                if (d + 1e-12 < best_delta)
                                {
                                    best_delta = d;
                                    best_r = r2;
                                    best_p = p;
                                    kind = MoveKind::Relocate;
                                    found = true;
                                }
                            }
                        }
                        const capacity_t load1 = route_load(routes[r1]);
                        const capacity_t load2 = route_load(dest);
                        for (size_t j = 0; j < dest.size(); ++j)
                        {
                            const node_t v = dest[j];
                            const capacity_t dv = cvrp[v].demand;
                            if (load1 - du + dv > Q || load2 - dv + du > Q)
                            {
                                continue;
                            }
                            const node_t l2 = (j == 0) ? depot : dest[j - 1];
                            const node_t rgt2 = (j + 1 == dest.size()) ? depot : dest[j + 1];
                            const double d =
                                (cvrp.distance_fast(left1, v)
                                 + cvrp.distance_fast(v, right1)
                                 - cvrp.distance_fast(left1, u)
                                 - cvrp.distance_fast(u, right1))
                                + (cvrp.distance_fast(l2, u)
                                   + cvrp.distance_fast(u, rgt2)
                                   - cvrp.distance_fast(l2, v)
                                   - cvrp.distance_fast(v, rgt2));
                            if (d + 1e-12 < best_delta)
                            {
                                best_delta = d;
                                best_r = r2;
                                best_j = j;
                                kind = MoveKind::Swap;
                                found = true;
                            }
                        }
                    }
                    if (!found)
                    {
                        continue;
                    }

                    const std::vector<node_t> snap1 = routes[r1];
                    const std::vector<node_t> snap2 = routes[best_r];
                    const distance_t old1 = get_route_distance(cvrp, snap1);
                    const distance_t old2 = get_route_distance(cvrp, snap2);
                    if (kind == MoveKind::Relocate)
                    {
                        routes[r1].erase(
                            routes[r1].begin() + static_cast<std::ptrdiff_t>(i1));
                        routes[best_r].insert(
                            routes[best_r].begin() + static_cast<std::ptrdiff_t>(best_p),
                            u);
                    }
                    else
                    {
                        std::swap(routes[r1][i1], routes[best_r][best_j]);
                    }
                    if (routes[r1].size() >= 4)
                    {
                        polish_route(routes[r1]);
                    }
                    if (routes[best_r].size() >= 4)
                    {
                        polish_route(routes[best_r]);
                    }
                    const distance_t new1 = get_route_distance(cvrp, routes[r1]);
                    const distance_t new2 = get_route_distance(cvrp, routes[best_r]);
                    const distance_t delta = (new1 + new2) - (old1 + old2);
                    if (!(delta + 1e-9 < 0.0))
                    {
                        routes[r1] = snap1;
                        routes[best_r] = snap2;
                        continue;
                    }
                    total_cost += delta;
                    ++p2_acc;
                    ++accepted;
                    if (total_cost + 1e-9 < best_cost)
                    {
                        best_cost = total_cost;
                        const double elapsed =
                            std::chrono::duration<double>(
                                std::chrono::high_resolution_clock::now() - t0)
                                .count();
                        std::cerr << "[bpmds] ILS-p2 accept#" << p2_acc
                                  << " cost=" << std::setprecision(4) << total_cost
                                  << " elapsed=" << std::setprecision(1) << elapsed
                                  << "s\n"
                                  << std::flush;
                    }
                }
                std::cerr << "[bpmds] ILS-p2 done iters=" << p2_iters
                          << " accepted=" << p2_acc << "\n"
                          << std::flush;
            }
        }

        // Phase 3: string relocate, 2-opt*, related (Shaw) ruin-recreate.
        if (env_int("BPMDS_ILS_DEEP", 1) != 0)
        {
            const auto t2 = std::chrono::high_resolution_clock::now();
            const double used =
                std::chrono::duration<double>(t2 - t0).count();
            const double phase3 = std::max(0.0, time_budget_s - used);
            const int knn = std::max(8, env_int("BPMDS_ILS_KNN", 48));
            const int sample_n = std::max(knn * 2, env_int("BPMDS_ILS_KNN_SAMPLE", 192));
            const int shaw_k = std::max(8, env_int("BPMDS_ILS_SHAW_K", 28));
            int p3_acc = 0;
            int p3_iters = 0;
            if (phase3 > 1.0)
            {
                std::cerr << "[bpmds] ILS deep budget="
                          << std::setprecision(1) << phase3
                          << "s knn=" << knn
                          << " shaw_k=" << shaw_k << "\n"
                          << std::flush;
                const auto p3t0 = std::chrono::high_resolution_clock::now();
                const int N = cvrp.size();
                while (true)
                {
                    const auto now = std::chrono::high_resolution_clock::now();
                    if (std::chrono::duration<double>(now - p3t0).count() >= phase3)
                    {
                        break;
                    }
                    ++p3_iters;

                    std::vector<size_t> nonempty;
                    nonempty.reserve(routes.size());
                    for (size_t i = 0; i < routes.size(); ++i)
                    {
                        if (!routes[i].empty())
                        {
                            nonempty.push_back(i);
                        }
                    }
                    if (nonempty.size() < 2)
                    {
                        break;
                    }
                    std::uniform_int_distribution<size_t> rp(0, nonempty.size() - 1);
                    const unsigned op = rng() % 3u;

                    auto knn_routes = [&](node_t u, size_t skip) {
                        struct Cand { double d; size_t ri; };
                        std::vector<Cand> cands;
                        cands.reserve(static_cast<size_t>(sample_n));
                        const int samples = std::min(sample_n, static_cast<int>(nonempty.size()));
                        for (int s = 0; s < samples; ++s)
                        {
                            const size_t ri = nonempty[rp(rng)];
                            if (ri == skip || routes[ri].empty())
                            {
                                continue;
                            }
                            cands.push_back(Cand{cvrp.distance_fast(u, routes[ri][0]), ri});
                        }
                        const size_t mid = std::min(cands.size(), static_cast<size_t>(knn));
                        if (mid > 0)
                        {
                            std::partial_sort(
                                cands.begin(),
                                cands.begin() + static_cast<std::ptrdiff_t>(mid),
                                cands.end(),
                                [](const Cand& a, const Cand& b) { return a.d < b.d; });
                            cands.resize(mid);
                        }
                        return cands;
                    };

                    auto accept_pair = [&](size_t a, size_t b,
                                           const std::vector<node_t>& snap_a,
                                           const std::vector<node_t>& snap_b,
                                           distance_t old_a, distance_t old_b) -> bool {
                        if (routes[a].size() >= 4)
                        {
                            polish_route(routes[a]);
                        }
                        if (b != a && routes[b].size() >= 4)
                        {
                            polish_route(routes[b]);
                        }
                        const distance_t new_a = get_route_distance(cvrp, routes[a]);
                        const distance_t new_b = (b == a) ? 0 : get_route_distance(cvrp, routes[b]);
                        const distance_t delta = (new_a + new_b) - (old_a + old_b);
                        if (!(delta + 1e-9 < 0.0))
                        {
                            routes[a] = snap_a;
                            if (b != a)
                            {
                                routes[b] = snap_b;
                            }
                            return false;
                        }
                        total_cost += delta;
                        ++p3_acc;
                        ++accepted;
                        if (total_cost + 1e-9 < best_cost)
                        {
                            best_cost = total_cost;
                            const double elapsed =
                                std::chrono::duration<double>(
                                    std::chrono::high_resolution_clock::now() - t0)
                                    .count();
                            std::cerr << "[bpmds] ILS-p3 accept#" << p3_acc
                                      << " cost=" << std::setprecision(4) << total_cost
                                      << " elapsed=" << std::setprecision(1) << elapsed
                                      << "s\n"
                                      << std::flush;
                        }
                        return true;
                    };

                    if (op == 0u)
                    {
                        // String relocate length 2..3, optional reverse.
                        const size_t r1 = nonempty[rp(rng)];
                        if (routes[r1].size() < 2)
                        {
                            continue;
                        }
                        const int L = 2 + static_cast<int>(rng() % 2u);
                        if (static_cast<int>(routes[r1].size()) < L)
                        {
                            continue;
                        }
                        std::uniform_int_distribution<size_t> sp(
                            0, routes[r1].size() - static_cast<size_t>(L));
                        const size_t i0 = sp(rng);
                        capacity_t dem = 0;
                        for (int t = 0; t < L; ++t)
                        {
                            dem += cvrp[routes[r1][i0 + static_cast<size_t>(t)]].demand;
                        }
                        const node_t seed_u = routes[r1][i0];
                        auto cands = knn_routes(seed_u, r1);
                        double best_delta = 0.0;
                        size_t best_r = 0;
                        size_t best_p = 0;
                        bool best_rev = false;
                        bool found = false;
                        std::vector<node_t> piece(
                            routes[r1].begin() + static_cast<std::ptrdiff_t>(i0),
                            routes[r1].begin() + static_cast<std::ptrdiff_t>(i0 + L));
                        for (const auto& c : cands)
                        {
                            auto& dest = routes[c.ri];
                            if (route_load(dest) + dem > Q)
                            {
                                continue;
                            }
                            for (int rev = 0; rev < 2; ++rev)
                            {
                                if (rev)
                                {
                                    std::reverse(piece.begin(), piece.end());
                                }
                                for (size_t p = 0; p <= dest.size(); ++p)
                                {
                                    const node_t left = (p == 0) ? depot : dest[p - 1];
                                    const node_t right = (p == dest.size()) ? depot : dest[p];
                                    double d = cvrp.distance_fast(left, piece.front())
                                        + cvrp.distance_fast(piece.back(), right)
                                        - cvrp.distance_fast(left, right);
                                    const node_t l1 = (i0 == 0) ? depot : routes[r1][i0 - 1];
                                    const node_t rgt1 =
                                        (i0 + static_cast<size_t>(L) == routes[r1].size())
                                        ? depot
                                        : routes[r1][i0 + static_cast<size_t>(L)];
                                    d += cvrp.distance_fast(l1, rgt1);
                                    for (int t = 0; t < L; ++t)
                                    {
                                        const node_t prev = (t == 0)
                                            ? l1
                                            : routes[r1][i0 + static_cast<size_t>(t - 1)];
                                        d -= cvrp.distance_fast(
                                            prev, routes[r1][i0 + static_cast<size_t>(t)]);
                                    }
                                    d -= cvrp.distance_fast(
                                        routes[r1][i0 + static_cast<size_t>(L - 1)], rgt1);
                                    // Removal uses original orientation; piece may be reversed.
                                    // Use exact trial instead if reverse.
                                    if (!rev && d + 1e-12 < best_delta)
                                    {
                                        best_delta = d;
                                        best_r = c.ri;
                                        best_p = p;
                                        best_rev = false;
                                        found = true;
                                    }
                                }
                                if (rev)
                                {
                                    std::reverse(piece.begin(), piece.end());
                                }
                            }
                            // Reverse insert: evaluate by temporary apply later only if needed.
                            for (size_t p = 0; p <= dest.size(); ++p)
                            {
                                std::vector<node_t> trial = dest;
                                std::vector<node_t> revp = piece;
                                std::reverse(revp.begin(), revp.end());
                                trial.insert(
                                    trial.begin() + static_cast<std::ptrdiff_t>(p),
                                    revp.begin(), revp.end());
                                std::vector<node_t> src = routes[r1];
                                src.erase(
                                    src.begin() + static_cast<std::ptrdiff_t>(i0),
                                    src.begin() + static_cast<std::ptrdiff_t>(i0 + L));
                                const double d =
                                    get_route_distance(cvrp, trial)
                                    + get_route_distance(cvrp, src)
                                    - get_route_distance(cvrp, dest)
                                    - get_route_distance(cvrp, routes[r1]);
                                if (d + 1e-12 < best_delta)
                                {
                                    best_delta = d;
                                    best_r = c.ri;
                                    best_p = p;
                                    best_rev = true;
                                    found = true;
                                }
                            }
                        }
                        if (!found)
                        {
                            continue;
                        }
                        const std::vector<node_t> snap1 = routes[r1];
                        const std::vector<node_t> snap2 = routes[best_r];
                        const distance_t old1 = get_route_distance(cvrp, snap1);
                        const distance_t old2 = get_route_distance(cvrp, snap2);
                        std::vector<node_t> moved(
                            routes[r1].begin() + static_cast<std::ptrdiff_t>(i0),
                            routes[r1].begin() + static_cast<std::ptrdiff_t>(i0 + L));
                        if (best_rev)
                        {
                            std::reverse(moved.begin(), moved.end());
                        }
                        routes[r1].erase(
                            routes[r1].begin() + static_cast<std::ptrdiff_t>(i0),
                            routes[r1].begin() + static_cast<std::ptrdiff_t>(i0 + L));
                        routes[best_r].insert(
                            routes[best_r].begin() + static_cast<std::ptrdiff_t>(best_p),
                            moved.begin(), moved.end());
                        accept_pair(r1, best_r, snap1, snap2, old1, old2);
                    }
                    else if (op == 1u)
                    {
                        // 2-opt*: swap tails between nearby routes.
                        const size_t r1 = nonempty[rp(rng)];
                        if (routes[r1].empty())
                        {
                            continue;
                        }
                        auto cands = knn_routes(routes[r1][rng() % routes[r1].size()], r1);
                        double best_delta = 0.0;
                        size_t best_r = 0;
                        int best_i = -1;
                        int best_j = -1;
                        bool found = false;
                        const int n1 = static_cast<int>(routes[r1].size());
                        auto load_pref = [&](const std::vector<node_t>& r) {
                            std::vector<capacity_t> pref(r.size() + 1, 0);
                            for (size_t t = 0; t < r.size(); ++t)
                            {
                                pref[t + 1] = pref[t] + cvrp[r[t]].demand;
                            }
                            return pref;
                        };
                        auto pref1 = load_pref(routes[r1]);
                        for (const auto& c : cands)
                        {
                            const int n2 = static_cast<int>(routes[c.ri].size());
                            auto pref2 = load_pref(routes[c.ri]);
                            const int s1 = std::max(1, n1 / 12);
                            const int s2 = std::max(1, n2 / 12);
                            for (int i = -1; i < n1; i += (i < 0 ? 1 : s1))
                            {
                                const capacity_t head1 =
                                    (i < 0) ? 0 : pref1[static_cast<size_t>(i) + 1];
                                const capacity_t tail1 = pref1.back() - head1;
                                const node_t a = (i < 0) ? depot : routes[r1][static_cast<size_t>(i)];
                                const node_t b = (i + 1 >= n1)
                                    ? depot
                                    : routes[r1][static_cast<size_t>(i + 1)];
                                for (int j = -1; j < n2; j += (j < 0 ? 1 : s2))
                                {
                                    const capacity_t head2 =
                                        (j < 0) ? 0 : pref2[static_cast<size_t>(j) + 1];
                                    const capacity_t tail2 = pref2.back() - head2;
                                    if (tail1 == 0 && tail2 == 0)
                                    {
                                        continue;
                                    }
                                    if (head1 + tail2 > Q || head2 + tail1 > Q)
                                    {
                                        continue;
                                    }
                                    const node_t cnode = (j < 0)
                                        ? depot
                                        : routes[c.ri][static_cast<size_t>(j)];
                                    const node_t dnode = (j + 1 >= n2)
                                        ? depot
                                        : routes[c.ri][static_cast<size_t>(j + 1)];
                                    const double d =
                                        cvrp.distance_fast(a, dnode)
                                        + cvrp.distance_fast(cnode, b)
                                        - cvrp.distance_fast(a, b)
                                        - cvrp.distance_fast(cnode, dnode);
                                    if (d + 1e-12 < best_delta)
                                    {
                                        best_delta = d;
                                        best_r = c.ri;
                                        best_i = i;
                                        best_j = j;
                                        found = true;
                                    }
                                }
                            }
                        }
                        if (!found)
                        {
                            continue;
                        }
                        const std::vector<node_t> snap1 = routes[r1];
                        const std::vector<node_t> snap2 = routes[best_r];
                        const distance_t old1 = get_route_distance(cvrp, snap1);
                        const distance_t old2 = get_route_distance(cvrp, snap2);
                        std::vector<node_t> nroute1;
                        std::vector<node_t> nroute2;
                        nroute1.insert(
                            nroute1.end(), snap1.begin(),
                            snap1.begin() + (best_i + 1));
                        nroute1.insert(
                            nroute1.end(),
                            snap2.begin() + (best_j + 1), snap2.end());
                        nroute2.insert(
                            nroute2.end(), snap2.begin(),
                            snap2.begin() + (best_j + 1));
                        nroute2.insert(
                            nroute2.end(),
                            snap1.begin() + (best_i + 1), snap1.end());
                        routes[r1] = std::move(nroute1);
                        routes[best_r] = std::move(nroute2);
                        accept_pair(r1, best_r, snap1, snap2, old1, old2);
                    }
                    else
                    {
                        // Shaw ruin: remove K spatially related customers, cheapest reinsert.
                        std::vector<int> loc_r(static_cast<size_t>(N), -1);
                        std::vector<int> loc_p(static_cast<size_t>(N), -1);
                        std::vector<node_t> pool;
                        pool.reserve(static_cast<size_t>(N));
                        for (size_t ri : nonempty)
                        {
                            for (size_t p = 0; p < routes[ri].size(); ++p)
                            {
                                const node_t u = routes[ri][p];
                                loc_r[static_cast<size_t>(u)] = static_cast<int>(ri);
                                loc_p[static_cast<size_t>(u)] = static_cast<int>(p);
                                pool.push_back(u);
                            }
                        }
                        if (static_cast<int>(pool.size()) < shaw_k + 1)
                        {
                            continue;
                        }
                        const node_t seed = pool[rng() % pool.size()];
                        struct Near { double d; node_t u; };
                        std::vector<Near> near;
                        near.reserve(pool.size());
                        for (node_t u : pool)
                        {
                            if (u == seed)
                            {
                                continue;
                            }
                            near.push_back(Near{cvrp.distance_fast(seed, u), u});
                        }
                        const size_t take = std::min(
                            near.size(), static_cast<size_t>(shaw_k - 1));
                        std::partial_sort(
                            near.begin(),
                            near.begin() + static_cast<std::ptrdiff_t>(take),
                            near.end(),
                            [](const Near& a, const Near& b) { return a.d < b.d; });
                        std::vector<node_t> removed;
                        removed.push_back(seed);
                        for (size_t t = 0; t < take; ++t)
                        {
                            removed.push_back(near[t].u);
                        }
                        // Snapshot touched routes.
                        std::vector<char> touched(routes.size(), 0);
                        std::vector<std::pair<size_t, std::vector<node_t>>> snaps;
                        distance_t old_sub = 0;
                        for (node_t u : removed)
                        {
                            const int ri = loc_r[static_cast<size_t>(u)];
                            if (ri < 0 || touched[static_cast<size_t>(ri)])
                            {
                                continue;
                            }
                            touched[static_cast<size_t>(ri)] = 1;
                            snaps.push_back({static_cast<size_t>(ri), routes[static_cast<size_t>(ri)]});
                            old_sub += get_route_distance(cvrp, routes[static_cast<size_t>(ri)]);
                        }
                        // Remove high positions first per route.
                        std::sort(
                            removed.begin(), removed.end(),
                            [&](node_t a, node_t b) {
                                if (loc_r[static_cast<size_t>(a)] != loc_r[static_cast<size_t>(b)])
                                {
                                    return loc_r[static_cast<size_t>(a)] < loc_r[static_cast<size_t>(b)];
                                }
                                return loc_p[static_cast<size_t>(a)] > loc_p[static_cast<size_t>(b)];
                            });
                        for (node_t u : removed)
                        {
                            const int ri = loc_r[static_cast<size_t>(u)];
                            const int p = loc_p[static_cast<size_t>(u)];
                            if (ri < 0 || p < 0
                                || p >= static_cast<int>(routes[static_cast<size_t>(ri)].size())
                                || routes[static_cast<size_t>(ri)][static_cast<size_t>(p)] != u)
                            {
                                continue;
                            }
                            routes[static_cast<size_t>(ri)].erase(
                                routes[static_cast<size_t>(ri)].begin() + p);
                        }
                        std::shuffle(removed.begin(), removed.end(), rng);
                        bool failed = false;
                        std::vector<size_t> insert_routes;
                        for (const auto& s : snaps)
                        {
                            insert_routes.push_back(s.first);
                        }
                        for (node_t u : removed)
                        {
                            const capacity_t du = cvrp[u].demand;
                            double best_d = std::numeric_limits<double>::infinity();
                            size_t best_r = 0;
                            size_t best_p = 0;
                            bool found = false;
                            for (size_t ri : insert_routes)
                            {
                                auto& r = routes[ri];
                                if (route_load(r) + du > Q)
                                {
                                    continue;
                                }
                                for (size_t p = 0; p <= r.size(); ++p)
                                {
                                    const double d = insert_delta(r, p, u);
                                    if (d + 1e-12 < best_d)
                                    {
                                        best_d = d;
                                        best_r = ri;
                                        best_p = p;
                                        found = true;
                                    }
                                }
                            }
                            if (!found)
                            {
                                failed = true;
                                break;
                            }
                            routes[best_r].insert(
                                routes[best_r].begin() + static_cast<std::ptrdiff_t>(best_p), u);
                        }
                        if (failed)
                        {
                            for (auto& s : snaps)
                            {
                                routes[s.first] = std::move(s.second);
                            }
                            continue;
                        }
                        distance_t new_sub = 0;
                        for (auto& s : snaps)
                        {
                            if (routes[s.first].size() >= 4)
                            {
                                polish_route(routes[s.first]);
                            }
                            new_sub += get_route_distance(cvrp, routes[s.first]);
                        }
                        if (!(new_sub + 1e-9 < old_sub))
                        {
                            for (auto& s : snaps)
                            {
                                routes[s.first] = std::move(s.second);
                            }
                            continue;
                        }
                        total_cost += (new_sub - old_sub);
                        ++p3_acc;
                        ++accepted;
                        if (total_cost + 1e-9 < best_cost)
                        {
                            best_cost = total_cost;
                            const double elapsed =
                                std::chrono::duration<double>(
                                    std::chrono::high_resolution_clock::now() - t0)
                                    .count();
                            std::cerr << "[bpmds] ILS-p3 accept#" << p3_acc
                                      << " cost=" << std::setprecision(4) << total_cost
                                      << " elapsed=" << std::setprecision(1) << elapsed
                                      << "s\n"
                                      << std::flush;
                        }
                    }
                }
                std::cerr << "[bpmds] ILS-p3 done iters=" << p3_iters
                          << " accepted=" << p3_acc << "\n"
                          << std::flush;
            }
        }

        // Drop empties + exact recompute.
        routes.erase(
            std::remove_if(
                routes.begin(),
                routes.end(),
                [](const std::vector<node_t>& r) { return r.empty(); }),
            routes.end());
        total_cost = 0;
        for (const auto& r : routes)
        {
            if (!r.empty())
            {
                total_cost += get_route_distance(cvrp, r);
            }
        }

        std::cerr << "[bpmds] ILS done iters=" << iters
                  << " accepted=" << accepted
                  << " cost=" << std::setprecision(4) << total_cost << "\n"
                  << std::flush;
    }

    void Solver::get_routes(
        const CVRP&                                 cvrp, 
        const std::vector <std::vector <node_t>>&   mst_adj, 
        const std::vector <node_t>&                 bucket, 
        std::vector <std::vector <node_t>>&         routes, 
        distance_t&                                 cost,
        distance_t                                  cost_bound,
        unsigned                                    seed) const
    {
        const int num_nodes = static_cast<int>(bucket.size());
        routes.clear();
        cost = 0.0;
        if(num_nodes == 1)
        {
            return;
        }

        const node_t depot          = cvrp.depot();
        const node_t depot_index    = 0;
        std::vector<char> visited(num_nodes, 0);
        std::mt19937 rng(seed);

        std::vector<node_t> curr_route;
        curr_route.reserve(16);

        // One neighbor buffer for all DFS frames (avoids per-node alloc).
        std::vector<node_t> neigh_buf;
        neigh_buf.reserve(static_cast<size_t>(num_nodes) * 2);
        // stack entry: (next index to try, start offset in neigh_buf)
        std::vector<std::pair<int, int>> stack;
        stack.reserve(64);

        auto push_frame = [&](node_t v_idx)
        {
            const auto& neigh = mst_adj[v_idx];
            const int start = static_cast<int>(neigh_buf.size());
            neigh_buf.insert(neigh_buf.end(), neigh.begin(), neigh.end());
            std::shuffle(neigh_buf.begin() + start, neigh_buf.end(), rng);
            stack.push_back({static_cast<int>(neigh_buf.size()) - 1, start});
        };

        // Rupesh: optionally open each route at the farthest remaining customer,
        // then grow by nearest feasible customer. Default remains depot DFS.
        const bool farthest_seed = env_int("BPMDS_FARTHEST_SEED", 0) != 0;
        if (farthest_seed)
        {
            std::vector<char> used(num_nodes, 0);
            used[depot_index] = 1;
            std::vector<distance_t> depot_dist(static_cast<size_t>(num_nodes), 0.0);
            for (int i = 1; i < num_nodes; ++i)
            {
                depot_dist[static_cast<size_t>(i)] =
                    cvrp.distance_fast(depot, bucket[static_cast<size_t>(i)]);
            }

            auto pick_farthest = [&]() -> int
            {
                int best = -1;
                distance_t best_d = -1.0;
                for (int i = 1; i < num_nodes; ++i)
                {
                    if (used[static_cast<size_t>(i)])
                    {
                        continue;
                    }
                    const distance_t d = depot_dist[static_cast<size_t>(i)];
                    if (d > best_d || (d == best_d && (best < 0 || i < best)))
                    {
                        best_d = d;
                        best = i;
                    }
                }
                return best;
            };

            const int grow_k = 3;
            while (true)
            {
                const int seed_idx = pick_farthest();
                if (seed_idx < 0)
                {
                    break;
                }

                curr_route.clear();
                curr_route.reserve(16);

                used[static_cast<size_t>(seed_idx)] = 1;
                const node_t seed_node = bucket[static_cast<size_t>(seed_idx)];
                if (cvrp[seed_node].demand > cvrp.capacity())
                {
                    routes.clear();
                    cost = std::numeric_limits<distance_t>::infinity();
                    return;
                }
                curr_route.push_back(seed_node);
                cost += cvrp.distance_fast(depot, seed_node);
                capacity_t residue_capacity =
                    cvrp.capacity() - cvrp[seed_node].demand;
                node_t prev_node = seed_node;

                if (cost >= cost_bound)
                {
                    routes.clear();
                    cost = std::numeric_limits<distance_t>::infinity();
                    return;
                }

                while (true)
                {
                    int best_idx[3] = {-1, -1, -1};
                    distance_t best_d[3] = {
                        std::numeric_limits<distance_t>::infinity(),
                        std::numeric_limits<distance_t>::infinity(),
                        std::numeric_limits<distance_t>::infinity()
                    };
                    int nbest = 0;
                    for (int i = 1; i < num_nodes; ++i)
                    {
                        if (used[static_cast<size_t>(i)])
                        {
                            continue;
                        }
                        const node_t v = bucket[static_cast<size_t>(i)];
                        if (residue_capacity < cvrp[v].demand)
                        {
                            continue;
                        }
                        const distance_t d = cvrp.distance_fast(prev_node, v);
                        if (nbest < grow_k)
                        {
                            best_idx[nbest] = i;
                            best_d[nbest] = d;
                            ++nbest;
                        }
                        else
                        {
                            int worst = 0;
                            if (best_d[1] > best_d[worst]) worst = 1;
                            if (best_d[2] > best_d[worst]) worst = 2;
                            if (d < best_d[worst] || (d == best_d[worst] && i < best_idx[worst]))
                            {
                                best_idx[worst] = i;
                                best_d[worst] = d;
                            }
                        }
                    }
                    if (nbest == 0)
                    {
                        break;
                    }
                    const int pick = best_idx[static_cast<int>(rng() % static_cast<unsigned>(nbest))];
                    used[static_cast<size_t>(pick)] = 1;
                    const node_t v = bucket[static_cast<size_t>(pick)];
                    curr_route.push_back(v);
                    cost += cvrp.distance_fast(prev_node, v);
                    residue_capacity -= cvrp[v].demand;
                    prev_node = v;
                    if (cost >= cost_bound)
                    {
                        routes.clear();
                        cost = std::numeric_limits<distance_t>::infinity();
                        return;
                    }
                }

                routes.push_back(std::move(curr_route));
                cost += cvrp.distance_fast(prev_node, depot);
                if (cost >= cost_bound)
                {
                    routes.clear();
                    cost = std::numeric_limits<distance_t>::infinity();
                    return;
                }
            }
            return;
        }

        visited[depot_index] = 1;
        push_frame(depot_index);

        node_t prev_node = depot;
        capacity_t residue_capacity = cvrp.capacity();

        while(!stack.empty()) 
        {
            int index = stack.back().first;
            const int start = stack.back().second;
            bool pushed_child = false;

            while(index >= start) 
            {
                const node_t v_index = neigh_buf[index];
                --index;

                if(visited[v_index])
                {
                    continue;
                }

                visited[v_index] = 1;
                const node_t v = bucket[v_index];

                if (residue_capacity < cvrp[v].demand)
                {
                    routes.push_back(std::move(curr_route));
                    curr_route.clear();
                    curr_route.reserve(16);
                    cost += cvrp.distance_fast(prev_node, depot);
                    residue_capacity = cvrp.capacity();
                    prev_node = depot;
                    if (cost >= cost_bound)
                    {
                        routes.clear();
                        cost = std::numeric_limits<distance_t>::infinity();
                        return;
                    }
                }

                curr_route.push_back(v);
                cost += cvrp.distance_fast(prev_node, v);
                residue_capacity -= cvrp[v].demand;
                prev_node = v;

                if (cost >= cost_bound)
                {
                    routes.clear();
                    cost = std::numeric_limits<distance_t>::infinity();
                    return;
                }

                stack.back().first = index;
                push_frame(v_index);
                pushed_child = true;
                break;
            }

            if (!pushed_child)
            {
                neigh_buf.resize(static_cast<size_t>(start));
                stack.pop_back();
            }
        }

        if(!curr_route.empty()) 
        { 
            routes.push_back(std::move(curr_route));
            cost += cvrp.distance_fast(prev_node, depot); 
            if (cost >= cost_bound)
            {
                routes.clear();
                cost = std::numeric_limits<distance_t>::infinity();
            }
        }
    }

    Solver::Solver(
        const double _alpha, 
        const int _rho,
        const int _topk,
        const int _ls) 
        : alpha(_alpha), rho(_rho), topk(_topk), ls(_ls) 
    {
    }

    Solution Solver::solve(
        const CVRP& cvrp) const
    {
        double maxMB_before_execution = get_curr_rss_mb();
        auto start = std::chrono::high_resolution_clock::now();

        distance_t final_cost   = 0.0;
        std::vector <std::vector<node_t>> final_routes;

        const bool ils =
            (this->ls >= 4) || (env_int("BPMDS_ILS", 0) != 0);
        const double ils_budget =
            static_cast<double>(std::max(30, env_int("BPMDS_ILS_TIME", 120)));
        const char* warm_path = env_str("BPMDS_WARM_SOL");
        if (ils && warm_path)
        {
            if (!load_warm_sol(warm_path, cvrp, final_routes, final_cost))
            {
                std::cerr << "[bpmds] warm sol failed: " << warm_path << "\n"
                          << std::flush;
                return Solution(0.0, 0.0, std::numeric_limits<distance_t>::infinity(), {});
            }
            final_cost = 0;
            for (const auto& r : final_routes)
            {
                final_cost += get_route_distance(cvrp, r);
            }
            std::cerr << "[bpmds] warm start routes=" << final_routes.size()
                      << " cost=" << std::fixed << std::setprecision(4) << final_cost
                      << " path=" << warm_path << "\n"
                      << std::flush;
            ils_ruin_recreate(cvrp, final_routes, final_cost, ils_budget, 0x51A7u);

            auto end = std::chrono::high_resolution_clock::now();
            double maxMB_after_execution = get_peak_rss_mb();
            double execution_time = std::chrono::duration<double>(end - start).count();
            double maxMB_difference = maxMB_after_execution - maxMB_before_execution;
            std::cerr << "[bpmds] solve finished in " << std::fixed << std::setprecision(4)
                      << execution_time << "s"
                      << " cost=" << final_cost
                      << " routes=" << final_routes.size()
                      << " adjacent_ls=0"
                      << " ils=1"
                      << " warm=1"
                      << " mem_delta_mb=" << maxMB_difference
                      << "\n" << std::flush;
            return Solution(execution_time, maxMB_difference, final_cost, final_routes);
        }

        const int num_buckets = static_cast<int>(std::ceil(360.00 / alpha)); 
        std::vector <std::vector<node_t>> buckets(num_buckets);
        // Per-bucket route lists so adjacent-bucket LS (ls=3) can mix boundaries.
        std::vector<std::vector<std::vector<node_t>>> bucket_routes(
            static_cast<size_t>(num_buckets));
        create_buckets(cvrp, buckets);

        int nonempty = 0;
        int max_bucket = 0;
        long long sum_bucket = 0;
        for (int i = 0; i < num_buckets; ++i)
        {
            const int sz = static_cast<int>(buckets[i].size());
            if (sz > 1)
            {
                ++nonempty;
                sum_bucket += sz;
                if (sz > max_bucket)
                {
                    max_bucket = sz;
                }
            }
        }

        std::cerr << "[bpmds] buckets=" << num_buckets
                  << " nonempty=" << nonempty
                  << " max_bucket_size=" << max_bucket
                  << " avg_bucket_size=" << (nonempty ? (double)sum_bucket / nonempty : 0.0)
                  << " threads=" << omp_get_max_threads()
                  << " rho=" << rho
                  << " topk=" << topk
                  << " ls=" << ls
                  << " farthest_seed=" << env_int("BPMDS_FARTHEST_SEED", 0)
#ifdef BPMDS_USE_CUDA
                  << " cuda=" << (cuda_enabled() ? 1 : 0)
                  << " cuda_prim_min=" << env_int("BPMDS_CUDA_PRIM_MIN", 512)
                  << " cuda_2opt_min=" << env_int("BPMDS_CUDA_2OPT_MIN", 128)
#endif
                  << "\n" << std::flush;

        // Construction multi-start (Path A): different DFS seeds → diversify
        // assembled solutions before ILS. BPMDS_MULTISTART=1 keeps old path.
        const int nstarts = std::max(1, env_int("BPMDS_MULTISTART", 1));
        std::vector<std::vector<node_t>> champ_routes;
        distance_t champ_cost = std::numeric_limits<distance_t>::infinity();
        int champ_start = -1;

        const bool adjacent_ls =
            (this->ls >= 3) || (env_int("BPMDS_GLOBAL_LS", 0) != 0);

        std::atomic<int> buckets_done{0};
        const int log_every = std::max(1, nonempty / 20);

        for (int start_i = 0; start_i < nstarts; ++start_i)
        {
        const uint32_t seed_base =
            0x9e3779b9u ^ (static_cast<uint32_t>(start_i) * 0x85ebca6bu)
                        ^ (static_cast<uint32_t>(start_i) * 0xc2b2ae35u);
        for (auto& br : bucket_routes)
        {
            br.clear();
        }
        final_cost = 0;
        buckets_done.store(0);
        if (nstarts > 1)
        {
            std::cerr << "[bpmds] multistart " << (start_i + 1) << "/" << nstarts
                      << " seed_base=0x" << std::hex << seed_base << std::dec
                      << "\n"
                      << std::flush;
        }

        // Nested OpenMP: buckets outer, rho trials inner.
        #pragma omp parallel for schedule(dynamic, 1)
        for (int bucket_id = 0; bucket_id < num_buckets; ++bucket_id)
        {
            const std::vector<node_t>& bucket = buckets[bucket_id];
            if (bucket.size() <= 1)
            {
                continue;
            }

            // Keep top-K DFS tours, then pick best *after* 2-opt/TSP polish.
            // Pre-LS DFS cost ≠ post-LS cost; ranking only on DFS left gap on the table.
            // K=1 ≡ original single-winner path; larger K improves gap but loosens DFS prune.
            const int kTopK = std::max(1, this->topk);
            struct DfsCand
            {
                distance_t dfs_cost = DBL_MAX;
                std::vector<std::vector<node_t>> routes;
            };
            std::vector<DfsCand> topk_pool;
            topk_pool.reserve(static_cast<size_t>(kTopK));

            std::vector<std::vector<node_t>> mst_adj(bucket.size());
            construct_mst(cvrp, bucket, mst_adj);

            auto consider = [&](std::vector<DfsCand>& pool, distance_t c,
                                std::vector<std::vector<node_t>>& routes)
            {
                if (!(c < DBL_MAX))
                {
                    return;
                }
                if (static_cast<int>(pool.size()) < kTopK)
                {
                    pool.push_back(DfsCand{c, std::move(routes)});
                    return;
                }
                auto worst = std::max_element(
                    pool.begin(), pool.end(),
                    [](const DfsCand& a, const DfsCand& b)
                    {
                        return a.dfs_cost < b.dfs_cost;
                    });
                if (c < worst->dfs_cost)
                {
                    worst->dfs_cost = c;
                    worst->routes = std::move(routes);
                }
            };

            #pragma omp parallel
            {
                std::vector<DfsCand> local_topk;
                local_topk.reserve(static_cast<size_t>(kTopK));
                // Tight DFS prune on *best* so far (as in K=1). Admission to the
                // polish pool still uses worst-of-K; do not loosen get_routes abort.
                distance_t dfs_prune = DBL_MAX;

                #pragma omp for nowait schedule(static)
                for (int trial = 0; trial < rho; ++trial)
                {
                    std::vector<std::vector<node_t>> routes;
                    distance_t cost = 0.0;
                    const unsigned seed =
                        seed_base ^ (static_cast<unsigned>(bucket_id) * 0x85ebca6bu)
                                   ^ (static_cast<unsigned>(trial) * 0xc2b2ae35u);
                    get_routes(cvrp, mst_adj, bucket, routes, cost, dfs_prune, seed);
                    if (!(cost < DBL_MAX))
                    {
                        continue;
                    }
                    if (cost < dfs_prune)
                    {
                        dfs_prune = cost;
                    }
                    distance_t admit = DBL_MAX;
                    if (static_cast<int>(local_topk.size()) >= kTopK)
                    {
                        admit = 0.0;
                        for (const auto& cand : local_topk)
                        {
                            if (cand.dfs_cost > admit)
                            {
                                admit = cand.dfs_cost;
                            }
                        }
                    }
                    if (static_cast<int>(local_topk.size()) < kTopK || cost < admit)
                    {
                        consider(local_topk, cost, routes);
                    }
                }

                #pragma omp critical
                {
                    for (auto& cand : local_topk)
                    {
                        consider(topk_pool, cand.dfs_cost, cand.routes);
                    }
                }
            }

            std::vector<std::vector<node_t>> low_cost_routes;
            distance_t low_cost = DBL_MAX;
            for (auto& cand : topk_pool)
            {
                if (cand.routes.empty())
                {
                    continue;
                }
                distance_t polished = cand.dfs_cost;
                process_routes(cvrp, cand.routes, polished);
                if (polished < low_cost)
                {
                    low_cost = polished;
                    low_cost_routes = std::move(cand.routes);
                }
            }

            if (!low_cost_routes.empty())
            {
                #pragma omp critical
                {
                    bucket_routes[static_cast<size_t>(bucket_id)] =
                        std::move(low_cost_routes);
                    final_cost += low_cost;
                }
            }

            const int done = ++buckets_done;
            if (done == 1 || done == nonempty || done % log_every == 0)
            {
                const auto now = std::chrono::high_resolution_clock::now();
                const double elapsed = std::chrono::duration<double>(now - start).count();
                #pragma omp critical(bpmds_log)
                {
                    std::cerr << "[bpmds] progress " << done << "/" << nonempty
                              << " buckets (" << std::fixed << std::setprecision(1)
                              << (100.0 * done / std::max(1, nonempty)) << "%)"
                              << " elapsed=" << std::setprecision(2) << elapsed << "s"
                              << " last_bucket=" << bucket_id
                              << " size=" << bucket.size()
                              << "\n" << std::flush;
                }
            }
        }

        // Adjacent-bucket LS: polish routes across sector boundaries only.
        // Gate: --ls=3 or BPMDS_GLOBAL_LS=1 (keeps ls≤2 dual-constraint wins intact).
        if (adjacent_ls && this->ls >= 1)
        {
            auto polish_pair = [&](int b0, int b1) {
                auto& left = bucket_routes[static_cast<size_t>(b0)];
                auto& right = bucket_routes[static_cast<size_t>(b1)];
                if (left.empty() && right.empty())
                {
                    return;
                }
                std::vector<std::vector<node_t>> uni;
                uni.reserve(left.size() + right.size());
                for (auto& r : left)
                {
                    if (!r.empty())
                    {
                        uni.push_back(std::move(r));
                    }
                }
                for (auto& r : right)
                {
                    if (!r.empty())
                    {
                        uni.push_back(std::move(r));
                    }
                }
                left.clear();
                right.clear();
                if (uni.size() < 2)
                {
                    if (!uni.empty())
                    {
                        left = std::move(uni);
                    }
                    return;
                }
                distance_t pair_cost = 0;
                process_routes(cvrp, uni, pair_cost);
                // Split back so the next staggered pass can rematch neighbors.
                const size_t mid = (uni.size() + 1) / 2;
                for (size_t i = 0; i < uni.size(); ++i)
                {
                    if (uni[i].empty())
                    {
                        continue;
                    }
                    if (i < mid)
                    {
                        left.push_back(std::move(uni[i]));
                    }
                    else
                    {
                        right.push_back(std::move(uni[i]));
                    }
                }
            };

            std::cerr << "[bpmds] adjacent-bucket LS pass1 (even pairs)\n"
                      << std::flush;
            for (int b = 0; b + 1 < num_buckets; b += 2)
            {
                polish_pair(b, b + 1);
            }
            std::cerr << "[bpmds] adjacent-bucket LS pass2 (odd pairs)\n"
                      << std::flush;
            for (int b = 1; b + 1 < num_buckets; b += 2)
            {
                polish_pair(b, b + 1);
            }
            // Wrap-around: last sector ↔ first (angular circle).
            if (num_buckets >= 2)
            {
                polish_pair(num_buckets - 1, 0);
            }
        }

        std::vector<std::vector<node_t>> trial_routes;
        distance_t trial_cost = 0;
        for (int b = 0; b < num_buckets; ++b)
        {
            for (auto& r : bucket_routes[static_cast<size_t>(b)])
            {
                if (r.empty())
                {
                    continue;
                }
                trial_cost += get_route_distance(cvrp, r);
                trial_routes.push_back(std::move(r));
            }
        }

        // Optional short probe ILS per start (default 0) — pick best
        // construction, then one full ILS on the champion below.
        const double probe_budget = static_cast<double>(
            std::max(0, env_int("BPMDS_ILS_MS_PROBE", 0)));
        if (ils && probe_budget > 0.0)
        {
            ils_ruin_recreate(
                cvrp, trial_routes, trial_cost, probe_budget,
                seed_base ^ 0xA5A5A5A5u);
        }

        std::cerr << "[bpmds] multistart " << (start_i + 1) << "/" << nstarts
                  << " construct cost=" << std::fixed << std::setprecision(4)
                  << trial_cost
                  << " routes=" << trial_routes.size() << "\n"
                  << std::flush;

        if (trial_cost + 1e-9 < champ_cost)
        {
            champ_cost = trial_cost;
            champ_routes = std::move(trial_routes);
            champ_start = start_i;
            std::cerr << "[bpmds] multistart new champion start=" << champ_start
                      << " cost=" << champ_cost << "\n"
                      << std::flush;
        }
        } // multistart

        final_routes = std::move(champ_routes);
        final_cost = champ_cost;

        // Full Path A ILS once on the best construction.
        if (ils && !final_routes.empty())
        {
            std::cerr << "[bpmds] multistart champ ILS start=" << champ_start
                      << " budget=" << std::setprecision(1) << ils_budget << "s\n"
                      << std::flush;
            ils_ruin_recreate(
                cvrp, final_routes, final_cost, ils_budget,
                static_cast<unsigned>(champ_start) ^ 0xC0FFEEu);
        }

        auto end = std::chrono::high_resolution_clock::now();
        double maxMB_after_execution = get_peak_rss_mb();
        double execution_time = std::chrono::duration<double>(end - start).count();
        double maxMB_difference = maxMB_after_execution - maxMB_before_execution;

        std::cerr << "[bpmds] solve finished in " << std::fixed << std::setprecision(4)
                  << execution_time << "s"
                  << " cost=" << final_cost
                  << " routes=" << final_routes.size()
                  << " adjacent_ls=" << (adjacent_ls ? 1 : 0)
                  << " ils=" << (ils ? 1 : 0)
                  << " multistart=" << nstarts
                  << " champ_start=" << champ_start
                  << " mem_delta_mb=" << maxMB_difference
                  << "\n" << std::flush;

        return Solution(execution_time, maxMB_difference, final_cost, final_routes);
    }
}
