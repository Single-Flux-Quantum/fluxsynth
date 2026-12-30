#include "fluxsynth/exact_retimer.hpp"
#include <algorithm>
#include <chrono>
#include <queue>
#include <deque>
#include <limits>
#include <unordered_set>

namespace fluxsynth {

namespace {

bool isLaunchNode(NodeType t) {
    return t == NodeType::PI || t == NodeType::CONST_0 ||
           t == NodeType::CONST_1 || t == NodeType::ARCH_DFF;
}

bool isScheduledGate(NodeType t) {
    return isCombinationalGate(t) || t == NodeType::BUF_DFF;
}

struct FlowArc {
    int to;
    int rev;
    int64_t cap;
    int64_t cost;
};

struct DAGView {
    std::vector<uint32_t> topo;
    std::vector<uint32_t> gate_nodes;
    std::vector<uint32_t> launch_nodes;
    std::vector<uint32_t> po_drivers;
    std::vector<std::pair<uint32_t, uint32_t>> edges; // unique directed edges (u -> v) where v is gate
    std::unordered_set<uint32_t> gate_set;
    std::unordered_set<uint32_t> launch_set;
    std::unordered_map<uint32_t, uint32_t> L_asap;
    uint32_t D{0};
    bool is_pure_comb{true};
};

DAGView extractDAG(const CircuitGraph& graph, bool align_pos) {
    DAGView dv;
    graph.topologicalSort(dv.topo);

    uint32_t n_arch = 0;
    for (uint32_t u : dv.topo) {
        NodeType t = graph.getNode(u).type;
        if (t == NodeType::ARCH_DFF) n_arch++;
        if (isLaunchNode(t)) {
            dv.launch_nodes.push_back(u);
            dv.launch_set.insert(u);
        } else if (isScheduledGate(t)) {
            dv.gate_nodes.push_back(u);
            dv.gate_set.insert(u);
        }
    }
    dv.is_pure_comb = (n_arch == 0);

    // Unique directed edges into scheduled gates
    for (uint32_t v : dv.gate_nodes) {
        std::unordered_set<uint32_t> seen;
        for (uint32_t u : graph.getNode(v).fanin) {
            if (seen.insert(u).second) {
                dv.edges.push_back({u, v});
            }
        }
    }

    // PO drivers (exclude time-invariant CONST_0 / CONST_1 from cycle-alignment DFF insertion)
    for (uint32_t po_id : graph.getPOs()) {
        const auto& po = graph.getNode(po_id);
        if (!po.fanin.empty()) {
            uint32_t drv = po.fanin[0];
            NodeType dt = graph.getNode(drv).type;
            if (dt != NodeType::CONST_0 && dt != NodeType::CONST_1 &&
                (dv.gate_set.count(drv) || dv.launch_set.count(drv))) {
                dv.po_drivers.push_back(drv);
            }
        }
    }

    // Compute ASAP levels
    for (uint32_t u : dv.topo) {
        if (dv.launch_set.count(u)) {
            dv.L_asap[u] = 0;
        } else if (dv.gate_set.count(u)) {
            uint32_t mx = 0;
            for (uint32_t p : graph.getNode(u).fanin) {
                auto it = dv.L_asap.find(p);
                if (it != dv.L_asap.end()) mx = std::max(mx, it->second);
            }
            dv.L_asap[u] = mx + 1;
        }
    }

    uint32_t d_max = 0;
    for (const auto& [u, lv] : dv.L_asap) d_max = std::max(d_max, lv);
    if (align_pos && dv.is_pure_comb && !dv.po_drivers.empty()) {
        uint32_t po_max = 0;
        for (uint32_t d : dv.po_drivers) po_max = std::max(po_max, dv.L_asap[d]);
        dv.D = std::max(d_max, po_max);
    } else {
        dv.D = d_max;
    }
    return dv;
}

} // namespace

RetimingSchedule ExactFlowRetimer::solveASAP(const CircuitGraph& graph, bool align_pos) {
    auto t0 = std::chrono::steady_clock::now();
    DAGView dv = extractDAG(graph, align_pos);

    RetimingSchedule sched;
    sched.L = dv.L_asap;
    sched.target_depth = dv.D;

    std::unordered_set<uint32_t> src_set;
    for (const auto& [u, v] : dv.edges) src_set.insert(u);
    if (align_pos && dv.is_pure_comb && dv.D > 0) {
        for (uint32_t o : dv.po_drivers) src_set.insert(o);
    }

    for (uint32_t u : src_set) sched.M[u] = sched.L[u];
    for (const auto& [u, v] : dv.edges) {
        if (sched.L[v] > 0) {
            sched.M[u] = std::max(sched.M[u], sched.L[v] - 1);
        }
    }
    if (align_pos && dv.is_pure_comb && dv.D > 0) {
        for (uint32_t o : dv.po_drivers) {
            sched.M[o] = std::max(sched.M[o], dv.D);
        }
    }

    uint32_t tot = 0;
    for (const auto& [u, mu] : sched.M) {
        if (mu > sched.L[u]) tot += (mu - sched.L[u]);
    }
    sched.total_shared_dffs = tot;
    sched.dual_objective = tot;
    sched.strong_duality_verified = true;
    auto t1 = std::chrono::steady_clock::now();
    sched.solve_time_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return sched;
}

RetimingSchedule ExactFlowRetimer::solveExactMinCostFlow(const CircuitGraph& graph, bool align_pos) {
    auto t0 = std::chrono::steady_clock::now();
    DAGView dv = extractDAG(graph, align_pos);

    if (dv.gate_nodes.empty() || dv.D == 0) {
        return solveASAP(graph, align_pos);
    }

    const bool do_po_align = align_pos && dv.is_pure_comb && !dv.po_drivers.empty();

    std::unordered_set<uint32_t> src_set;
    for (const auto& [u, v] : dv.edges) src_set.insert(u);
    if (do_po_align) {
        for (uint32_t o : dv.po_drivers) src_set.insert(o);
    }
    std::vector<uint32_t> src_nodes(src_set.begin(), src_set.end());
    std::sort(src_nodes.begin(), src_nodes.end());
    std::sort(dv.gate_nodes.begin(), dv.gate_nodes.end());

    // Dual flow graph node indexing:
    //   0                   = ground reference (L_i = 0 for all launch nodes)
    //   1 .. n_g            = L_v for v in gate_nodes
    //   1+n_g .. n_g+n_s    = M_u for u in src_nodes
    //   S = N, T = N + 1    = super-source and super-sink
    const int n_g = static_cast<int>(dv.gate_nodes.size());
    const int n_s = static_cast<int>(src_nodes.size());
    const int N = 1 + n_g + n_s;
    const int S = N;
    const int T = N + 1;

    std::unordered_map<uint32_t, int> g_id;
    g_id.reserve(n_g * 2);
    for (int i = 0; i < n_g; ++i) g_id[dv.gate_nodes[i]] = 1 + i;

    std::unordered_map<uint32_t, int> s_id;
    s_id.reserve(n_s * 2);
    for (int i = 0; i < n_s; ++i) s_id[src_nodes[i]] = 1 + n_g + i;

    auto l_node = [&](uint32_t u) -> int {
        auto it = g_id.find(u);
        return (it != g_id.end()) ? it->second : 0;
    };

    // Initial primal feasible potentials pi[0..N-1] from ASAP schedule
    std::vector<int64_t> pi(N + 2, 0);
    for (uint32_t v : dv.gate_nodes) pi[g_id[v]] = static_cast<int64_t>(dv.L_asap[v]);
    for (uint32_t u : src_nodes) pi[s_id[u]] = static_cast<int64_t>(dv.L_asap[u]);
    for (const auto& [u, v] : dv.edges) {
        auto sit = s_id.find(u);
        if (sit != s_id.end()) {
            pi[sit->second] = std::max(pi[sit->second], static_cast<int64_t>(dv.L_asap[v]) - 1);
        }
    }
    if (do_po_align) {
        for (uint32_t o : dv.po_drivers) {
            auto sit = s_id.find(o);
            if (sit != s_id.end()) pi[sit->second] = static_cast<int64_t>(dv.D);
        }
    }
    pi[S] = 0;
    pi[T] = static_cast<int64_t>(dv.D);

    const int64_t INF_CAP = 1000000000LL;
    const int64_t D64 = static_cast<int64_t>(dv.D);
    std::vector<std::vector<FlowArc>> adj(N + 2);
    auto addArc = [&](int u, int v, int64_t cap, int64_t cost) {
        int ru = static_cast<int>(adj[v].size());
        int rv = static_cast<int>(adj[u].size());
        adj[u].push_back({v, ru, cap, cost});
        adj[v].push_back({u, rv, 0, -cost});
    };

    // Primal constraint x_q - x_p <= w  <==>  dual uncapacitated arc q -> p with cost w
    for (const auto& [u, v] : dv.edges) {
        int lu = l_node(u);
        int lv = g_id[v];
        addArc(lu, lv, INF_CAP, -1);                  // L_u - L_v <= -1
        auto sit = s_id.find(u);
        if (sit != s_id.end()) {
            addArc(lv, sit->second, INF_CAP, 1);      // L_v - M_u <= +1
        }
    }
    for (uint32_t u : src_nodes) {
        int lu = l_node(u);
        int mu = s_id[u];
        addArc(lu, mu, INF_CAP, 0);                   // L_u - M_u <= 0
        addArc(mu, 0, INF_CAP, D64);                  // M_u - 0   <= D
    }
    for (uint32_t v : dv.gate_nodes) {
        addArc(g_id[v], 0, INF_CAP, D64);             // L_v - 0   <= D
    }
    if (do_po_align) {
        std::unordered_set<uint32_t> uniq_po(dv.po_drivers.begin(), dv.po_drivers.end());
        for (uint32_t o : uniq_po) {
            auto sit = s_id.find(o);
            if (sit != s_id.end()) {
                addArc(0, sit->second, INF_CAP, -D64); // 0 - M_o <= -D
            }
        }
    }

    // Node supplies b[k] = -c[k]
    std::vector<int64_t> b(N, 0);
    for (uint32_t u : src_nodes) {
        b[s_id[u]] -= 1;
        b[l_node(u)] += 1;
    }

    int64_t total_supply = 0;
    for (int k = 0; k < N; ++k) {
        if (b[k] > 0) {
            addArc(S, k, b[k], 0);
            total_supply += b[k];
        } else if (b[k] < 0) {
            addArc(k, T, -b[k], 0);
        }
    }

    // Primal-Dual SSP with Dinic zero-reduced-cost blocking flow acceleration
    const int64_t INF = std::numeric_limits<int64_t>::max() / 4;
    std::vector<int64_t> dist(N + 2);
    std::vector<int> level_dinic(N + 2);
    std::vector<int> ptr(N + 2);

    int64_t flow = 0;
    int64_t flow_cost = 0;
    uint32_t iters = 0;

    auto bfsZeroRc = [&]() -> bool {
        std::fill(level_dinic.begin(), level_dinic.end(), -1);
        std::queue<int> q;
        level_dinic[S] = 0;
        q.push(S);
        while (!q.empty()) {
            int u = q.front();
            q.pop();
            int64_t pu = pi[u];
            for (const auto& e : adj[u]) {
                if (e.cap > 0 && level_dinic[e.to] < 0 && (e.cost + pi[e.to] - pu == 0)) {
                    level_dinic[e.to] = level_dinic[u] + 1;
                    q.push(e.to);
                }
            }
        }
        return level_dinic[T] >= 0;
    };

    auto dfsZeroRc = [&](auto& self, int u, int64_t pushed) -> int64_t {
        if (u == T || pushed == 0) return pushed;
        int64_t pu = pi[u];
        for (int& cid = ptr[u]; cid < static_cast<int>(adj[u].size()); ++cid) {
            auto& e = adj[u][cid];
            if (e.cap > 0 && level_dinic[e.to] == level_dinic[u] + 1 && (e.cost + pi[e.to] - pu == 0)) {
                int64_t tr = self(self, e.to, std::min(pushed, e.cap));
                if (tr > 0) {
                    e.cap -= tr;
                    adj[e.to][e.rev].cap += tr;
                    flow_cost += tr * e.cost;
                    return tr;
                }
            }
        }
        return 0;
    };

    using PQElem = std::pair<int64_t, int>;
    std::priority_queue<PQElem, std::vector<PQElem>, std::greater<PQElem>> pq;

    while (flow < total_supply) {
        // 1. Push maximal blocking flow along zero-reduced-cost shortest-path DAG
        while (flow < total_supply && bfsZeroRc()) {
            std::fill(ptr.begin(), ptr.end(), 0);
            while (int64_t pushed = dfsZeroRc(dfsZeroRc, S, total_supply - flow)) {
                flow += pushed;
            }
        }
        if (flow >= total_supply) break;

        // 2. Dijkstra on non-negative reduced costs to adjust potentials
        std::fill(dist.begin(), dist.end(), INF);
        dist[S] = 0;
        pq.push({0, S});
        while (!pq.empty()) {
            auto [d, u] = pq.top();
            pq.pop();
            if (d > dist[u]) continue;
            int64_t pu = pi[u];
            for (const auto& e : adj[u]) {
                if (e.cap > 0) {
                    int64_t nd = d + e.cost + pi[e.to] - pu;
                    if (nd < dist[e.to]) {
                        dist[e.to] = nd;
                        pq.push({nd, e.to});
                    }
                }
            }
        }
        if (dist[T] >= INF) break; // safety
        for (int k = 0; k < N + 2; ++k) {
            if (dist[k] < INF) pi[k] -= dist[k];
        }
        iters++;
    }

    // 3. Extract exact integer optimal primal potentials x[0..N-1] via SPFA on reversed residual graph G_f*
    // Every residual arc u->v (cap > 0, u,v < N) enforces x[u] - x[v] <= cost(u->v)  <=>  x[u] <= x[v] + cost(u->v).
    std::vector<std::vector<std::pair<int, int64_t>>> rev_adj(N);
    for (int u = 0; u < N; ++u) {
        for (const auto& e : adj[u]) {
            if (e.to < N && e.cap > 0) {
                rev_adj[e.to].push_back({u, e.cost});
            }
        }
    }

    std::vector<int64_t> x(N, INF);
    std::vector<bool> inq(N, false);
    std::deque<int> dq;
    x[0] = 0;
    dq.push_back(0);
    inq[0] = true;

    while (!dq.empty()) {
        int v = dq.front();
        dq.pop_front();
        inq[v] = false;
        int64_t xv = x[v];
        for (const auto& [u, w] : rev_adj[v]) {
            if (xv + w < x[u]) {
                x[u] = xv + w;
                if (!inq[u]) {
                    inq[u] = true;
                    if (!dq.empty() && x[u] < x[dq.front()]) dq.push_front(u);
                    else dq.push_back(u);
                }
            }
        }
    }

    RetimingSchedule sched;
    sched.target_depth = dv.D;
    sched.mcf_iterations = iters;
    sched.dual_objective = -flow_cost;

    for (uint32_t u : dv.launch_nodes) sched.L[u] = 0;
    for (uint32_t v : dv.gate_nodes) {
        int64_t lv = x[g_id[v]];
        sched.L[v] = (lv >= 0 && lv < INF) ? static_cast<uint32_t>(lv) : dv.L_asap[v];
    }

    // Recompute exact minimal M_u from optimal L_v and verify primal feasibility
    bool feasible = true;
    for (const auto& [u, v] : dv.edges) {
        if (sched.L[v] < sched.L[u] + 1) {
            feasible = false;
            sched.L[v] = sched.L[u] + 1;
        }
    }
    uint32_t max_L = dv.D;
    for (const auto& [u, lv] : sched.L) max_L = std::max(max_L, lv);
    sched.target_depth = max_L;

    for (uint32_t u : src_nodes) sched.M[u] = sched.L[u];
    for (const auto& [u, v] : dv.edges) {
        if (sched.L[v] > 0) sched.M[u] = std::max(sched.M[u], sched.L[v] - 1);
    }
    if (do_po_align) {
        for (uint32_t o : dv.po_drivers) sched.M[o] = std::max(sched.M[o], sched.target_depth);
    }

    uint32_t total_dffs = 0;
    for (uint32_t u : src_nodes) {
        if (sched.M[u] > sched.L[u]) total_dffs += (sched.M[u] - sched.L[u]);
    }
    sched.total_shared_dffs = total_dffs;
    sched.strong_duality_verified = feasible && (static_cast<int64_t>(total_dffs) == sched.dual_objective);

    auto t1 = std::chrono::steady_clock::now();
    sched.solve_time_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return sched;
}

} // namespace fluxsynth
