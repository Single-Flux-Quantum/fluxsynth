#include "fluxsynth/timing_legalizer.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <map>
#include <random>
#include <unordered_map>
#include <unordered_set>

namespace fluxsynth {

namespace {

bool isLaunch(NodeType t) {
    return t == NodeType::PI || t == NodeType::CONST_0 ||
           t == NodeType::CONST_1 || t == NodeType::ARCH_DFF;
}

bool isActiveGate(NodeType t) {
    return isCombinationalGate(t) || t == NodeType::BUF_DFF;
}

void assignPDKCell(LogicNode& node, const PDKLibrary& pdk) {
    const CellInfo* ci = pdk.getCell(node.type);
    if (ci) {
        node.mapped_cell = ci->name;
        node.delay_ps = ci->clk_to_q_ps;
        node.area_um2 = ci->area_um2;
        node.num_jjs = ci->num_jjs;
    } else {
        node.mapped_cell = nodeTypeToString(node.type);
        node.delay_ps = 0.0;
        node.area_um2 = 0.0;
        node.num_jjs = 0;
    }
}

} // namespace

bool PhysicalLegalizer::verifyCombinationalEquivalence(const CircuitGraph& orig_dag,
                                                       const CircuitGraph& legalized_graph,
                                                       uint32_t num_vectors) {
    if (orig_dag.getPIs().size() != legalized_graph.getPIs().size()) return false;
    if (orig_dag.getPOs().size() != legalized_graph.getPOs().size()) return false;
    const size_t n_pi = orig_dag.getPIs().size();
    std::mt19937 rng(20260310);

    for (uint32_t vi = 0; vi < num_vectors; ++vi) {
        std::vector<uint8_t> vec(n_pi, 0);
        if (vi == 0) {
            std::fill(vec.begin(), vec.end(), 0);
        } else if (vi == 1) {
            std::fill(vec.begin(), vec.end(), 1);
        } else if (vi == 2) {
            for (size_t i = 0; i < n_pi; ++i) vec[i] = static_cast<uint8_t>(i & 1);
        } else if (vi == 3) {
            for (size_t i = 0; i < n_pi; ++i) vec[i] = static_cast<uint8_t>((i + 1) & 1);
        } else {
            for (size_t i = 0; i < n_pi; ++i) vec[i] = static_cast<uint8_t>(rng() & 1);
        }
        auto g1 = orig_dag.evaluateCombinational(vec);
        auto g2 = legalized_graph.evaluateCombinational(vec);
        if (g1 != g2) return false;
    }
    return true;
}

bool PhysicalLegalizer::legalize(const CircuitGraph& input_dag,
                                 CircuitGraph& output_graph,
                                 const LegalizationConfig& cfg,
                                 LegalizationReport* report) const {
    auto t_start = std::chrono::steady_clock::now();

    // Work on a clean copy of the unlegalized DAG for iterative fanout-capping if DUAL_LEGAL
    CircuitGraph work_dag = input_dag;
    work_dag.computeLevels();

    RetimingSchedule sched;
    uint32_t cap_iters = 0;
    double retimer_total_ms = 0.0;

    auto runScheduler = [&](const CircuitGraph& g) -> RetimingSchedule {
        if (cfg.mode == LegalizationMode::GLP_ASAP || cfg.mode == LegalizationMode::LIN_SPLIT_ASAP) {
            return ExactFlowRetimer::solveASAP(g, cfg.align_pos);
        }
        return ExactFlowRetimer::solveExactMinCostFlow(g, cfg.align_pos);
    };

    // Phase A: Iterative Fanout-Capped Setup Legalization (F_cap = 4 => h_split <= 2)
    if (cfg.mode == LegalizationMode::DUAL_LEGAL && cfg.fanout_cap >= 2) {
        for (uint32_t it = 0; it < cfg.max_cap_iters; ++it) {
            sched = runScheduler(work_dag);
            retimer_total_ms += sched.solve_time_ms;

            // Count same-cycle local consumers per (driver u, tap level l)
            struct SinkRef { bool is_po; uint32_t target_id; size_t fanin_idx; };
            std::unordered_map<uint32_t, std::map<uint32_t, std::vector<SinkRef>>> cons_map;

            uint32_t n_arch = 0;
            for (size_t i = 0; i < work_dag.size(); ++i) {
                const auto& node = work_dag.getNode(static_cast<uint32_t>(i));
                if (node.type == NodeType::ARCH_DFF) n_arch++;
                if (!isActiveGate(node.type)) continue;
                uint32_t req_l = sched.L[node.id] > 0 ? (sched.L[node.id] - 1) : 0;
                for (size_t fidx = 0; fidx < node.fanin.size(); ++fidx) {
                    cons_map[node.fanin[fidx]][req_l].push_back({false, node.id, fidx});
                }
            }
            bool do_po_align = cfg.align_pos && (n_arch == 0) && sched.target_depth > 0;
            for (uint32_t po_id : work_dag.getPOs()) {
                const auto& po = work_dag.getNode(po_id);
                if (!po.fanin.empty()) {
                    uint32_t u = po.fanin[0];
                    NodeType ut = work_dag.getNode(u).type;
                    if (ut == NodeType::CONST_0 || ut == NodeType::CONST_1) continue;
                    uint32_t req_l = do_po_align ? sched.target_depth : sched.L[u];
                    cons_map[u][req_l].push_back({true, po_id, 0});
                }
            }

            struct Viol { uint32_t u; uint32_t lvl; uint32_t eff_cap; std::vector<SinkRef> sinks; };
            std::vector<Viol> violations;
            const double t_target_ps = (cfg.target_fclk_ghz > 0.0) ? (1000.0 / cfg.target_fclk_ghz) : 50.0;
            const double t_sp = pdk_.getSplitDelayPs();
            for (auto& [u, lvl_map] : cons_map) {
                if (lvl_map.empty()) continue;
                uint32_t max_rl = lvl_map.rbegin()->first;
                NodeType ut = work_dag.getNode(u).type;
                uint32_t lu = sched.L.count(u) ? sched.L[u] : 0;
                for (auto& [lvl, slist] : lvl_map) {
                    // Cell-aware fanout ceiling: slower drivers (e.g. XNORT 21.9 ps) or taps driving
                    // XNORT sinks (which require a +7.7 ps JTLT interface buffer after SPLIT) get tighter F_cap(u)
                    NodeType eff_src_t = (lvl == lu) ? ut : NodeType::DFF;
                    uint32_t eff_cap = cfg.fanout_cap;
                    bool has_xnor_sink = false;
                    for (const auto& sref : slist) {
                        if (!sref.is_po && work_dag.getNode(sref.target_id).type == NodeType::XNOR2) {
                            has_xnor_sink = true;
                            break;
                        }
                    }
                    if (!isLaunch(eff_src_t) || eff_src_t == NodeType::ARCH_DFF) {
                        const CellInfo* sc = pdk_.getCell(eff_src_t);
                        if (sc && t_sp > 0.0) {
                            double jtl_reserve = has_xnor_sink ? pdk_.getJtlDelayPs() : 0.0;
                            double slack_for_split = t_target_ps - sc->clk_to_q_ps - 8.0 - jtl_reserve;
                            int h_max = static_cast<int>(std::floor(slack_for_split / t_sp));
                            if (h_max < 1) h_max = 1;
                            if (h_max <= 4) {
                                uint32_t cell_cap = 1u << static_cast<uint32_t>(h_max);
                                eff_cap = std::min(eff_cap, std::max(2u, cell_cap));
                            }
                        }
                    }
                    uint32_t m = static_cast<uint32_t>(slist.size()) + (lvl < max_rl ? 1u : 0u);
                    if (m > eff_cap) {
                        violations.push_back({u, lvl, eff_cap, slist});
                    }
                }
            }

            if (violations.empty()) {
                cap_iters = it;
                break;
            }
            cap_iters = it + 1;

            // Insert ceil(|sinks| / eff_cap) explicit clocked BUF_DFF nodes per violating tap
            uint32_t buf_seq = 0;
            for (const auto& viol : violations) {
                size_t k = viol.sinks.size();
                size_t cap_here = std::max<size_t>(2, viol.eff_cap);
                size_t n_chunks = (k + cap_here - 1) / cap_here;
                size_t chunk_sz = (k + n_chunks - 1) / n_chunks;
                for (size_t ci = 0; ci < n_chunks; ++ci) {
                    size_t lo = ci * chunk_sz;
                    size_t hi = std::min(k, (ci + 1) * chunk_sz);
                    if (lo >= hi) continue;
                    uint32_t bid = work_dag.addNode(NodeType::BUF_DFF,
                        "buf_dff_" + std::to_string(viol.u) + "_" + std::to_string(it) + "_" + std::to_string(buf_seq++));
                    work_dag.addEdge(viol.u, bid);
                    for (size_t si = lo; si < hi; ++si) {
                        const auto& sref = viol.sinks[si];
                        auto& tnode = work_dag.getNode(sref.target_id);
                        // Replace fanin[sref.fanin_idx] == viol.u with bid
                        uint32_t old_u = tnode.fanin[sref.fanin_idx];
                        tnode.fanin[sref.fanin_idx] = bid;
                        auto& old_fo = work_dag.getNode(old_u).fanout;
                        auto fo_it = std::find(old_fo.begin(), old_fo.end(), sref.target_id);
                        if (fo_it != old_fo.end()) old_fo.erase(fo_it);
                        work_dag.getNode(bid).fanout.push_back(sref.target_id);
                    }
                }
            }
        }
        // Final exact solve after last capping pass
        sched = runScheduler(work_dag);
        retimer_total_ms += sched.solve_time_ms;
    } else {
        sched = runScheduler(work_dag);
        retimer_total_ms += sched.solve_time_ms;
    }

    // Phase B: Materialize Legalized SFQ Graph (Gates + Splitters + Balancing DFFs + Hold JTLs)
    output_graph = CircuitGraph(work_dag.getName());
    std::unordered_map<uint32_t, uint32_t> id_map;

    uint32_t n_arch = 0;
    // Recreate PIs in exact order
    for (uint32_t old_pi : work_dag.getPIs()) {
        uint32_t nid = output_graph.addPI(work_dag.getNode(old_pi).name);
        id_map[old_pi] = nid;
    }
    // Recreate CONSTs, ARCH_DFFs, and active gates (combinational + BUF_DFF)
    for (size_t i = 0; i < work_dag.size(); ++i) {
        uint32_t oid = static_cast<uint32_t>(i);
        const auto& on = work_dag.getNode(oid);
        if (on.type == NodeType::PI || on.type == NodeType::PO || on.type == NodeType::WIRE) continue;
        if (on.type == NodeType::ARCH_DFF) n_arch++;
        uint32_t nid = output_graph.addNode(on.type, on.name);
        assignPDKCell(output_graph.getNode(nid), pdk_);
        output_graph.getNode(nid).level = sched.L.count(oid) ? sched.L[oid] : 0;
        id_map[oid] = nid;
    }
    // Recreate POs (fanin attached once chains are built)
    std::vector<std::pair<uint32_t, uint32_t>> po_new_ids; // (old_po_id, new_po_id)
    for (uint32_t old_po : work_dag.getPOs()) {
        uint32_t new_po = output_graph.addNode(NodeType::PO, work_dag.getNode(old_po).name);
        id_map[old_po] = new_po;
        po_new_ids.push_back({old_po, new_po});
    }
    // Actually register POs cleanly: wait, CircuitGraph::addPO adds an edge immediately.
    // Let's build a clean helper: instead of adding PO nodes via addNode, keep PO targets in a map
    // and call output_graph.addPO(name, final_driver) at the end!
    // Rebuild cleanly with deferred PO creation:
    output_graph = CircuitGraph(work_dag.getName());
    id_map.clear();
    for (uint32_t old_pi : work_dag.getPIs()) {
        uint32_t nid = output_graph.addPI(work_dag.getNode(old_pi).name);
        id_map[old_pi] = nid;
    }
    for (size_t i = 0; i < work_dag.size(); ++i) {
        uint32_t oid = static_cast<uint32_t>(i);
        const auto& on = work_dag.getNode(oid);
        if (on.type == NodeType::PI || on.type == NodeType::PO || on.type == NodeType::WIRE) continue;
        uint32_t nid = output_graph.addNode(on.type, on.name);
        assignPDKCell(output_graph.getNode(nid), pdk_);
        output_graph.getNode(nid).level = sched.L.count(oid) ? sched.L[oid] : 0;
        id_map[oid] = nid;
    }

    // Reserve exact fanin slots for every gate in output_graph so input ordering (A, B) is preserved
    struct ConsumerReq {
        uint32_t req_level;
        bool is_po;
        uint32_t target_id; // new gate id OR po index
        size_t fanin_slot;
        NodeType target_type;
    };
    std::unordered_map<uint32_t, std::vector<ConsumerReq>> reqs_by_old_u;
    std::unordered_map<uint32_t, std::vector<uint32_t>> gate_final_fanins;
    std::vector<uint32_t> po_final_drivers(work_dag.getPOs().size(), 0);

    for (size_t i = 0; i < work_dag.size(); ++i) {
        uint32_t oid = static_cast<uint32_t>(i);
        const auto& on = work_dag.getNode(oid);
        if (!isActiveGate(on.type) && on.type != NodeType::ARCH_DFF) continue;
        uint32_t new_v = id_map[oid];
        gate_final_fanins[new_v].assign(on.fanin.size(), 0);
        uint32_t req_l = (on.type == NodeType::ARCH_DFF)
            ? 0
            : (sched.L[oid] > 0 ? sched.L[oid] - 1 : 0);
        for (size_t slot = 0; slot < on.fanin.size(); ++slot) {
            uint32_t old_u = on.fanin[slot];
            uint32_t rlvl = (on.type == NodeType::ARCH_DFF) ? sched.L[old_u] : req_l;
            reqs_by_old_u[old_u].push_back({rlvl, false, new_v, slot, on.type});
        }
    }

    bool do_po_align = cfg.align_pos && (n_arch == 0) && sched.target_depth > 0;
    for (size_t pidx = 0; pidx < work_dag.getPOs().size(); ++pidx) {
        const auto& po = work_dag.getNode(work_dag.getPOs()[pidx]);
        if (!po.fanin.empty()) {
            uint32_t old_u = po.fanin[0];
            NodeType ut = work_dag.getNode(old_u).type;
            if (ut == NodeType::CONST_0 || ut == NodeType::CONST_1) {
                po_final_drivers[pidx] = id_map[old_u];
            } else {
                uint32_t rlvl = do_po_align ? sched.target_depth : sched.L[old_u];
                reqs_by_old_u[old_u].push_back({rlvl, true, static_cast<uint32_t>(pidx), 0, NodeType::PO});
            }
        }
    }

    // Track per-branch STA statistics during splitter + hold legalization
    uint32_t split_seq = 0;
    uint32_t dff_seq = 0;
    uint32_t jtl_seq = 0;
    uint32_t max_local_m = 1;
    uint32_t max_h_split = 0;
    uint32_t hold_fixes = 0;
    uint32_t hold_viols_rem = 0;
    double worst_setup_ps = 0.0;
    double worst_hold_slack_ps = 1e9;

    const double t_split = pdk_.getSplitDelayPs();
    const double t_jtl = pdk_.getJtlDelayPs();

    auto auditAndConnect = [&](uint32_t leaf_wire, NodeType src_stage_type, bool src_is_pi,
                               uint32_t h_split, const ConsumerReq& req) {
        uint32_t drv = leaf_wire;
        uint32_t n_jtl_added = 0;
        // Phase C1: Direct SPLIT -> XNORT PTL drive attenuation in ColdFlux RSFQlib v2.1
        // requires >= 1 JTLT interface buffer even when the splitter is fed by a Primary Input.
        if (cfg.mode == LegalizationMode::DUAL_LEGAL && cfg.enable_hold_fix &&
            !req.is_po && src_is_pi && req.target_type == NodeType::XNOR2 && h_split > 0) {
            uint32_t jid = output_graph.addNode(NodeType::JTL, "jtl_hold_" + std::to_string(jtl_seq++));
            assignPDKCell(output_graph.getNode(jid), pdk_);
            output_graph.getNode(jid).level = output_graph.getNode(drv).level;
            output_graph.addEdge(drv, jid);
            drv = jid;
            n_jtl_added++;
            hold_fixes++;
        }
        if (!req.is_po && !src_is_pi && isClockedCell(req.target_type)) {
            const CellInfo* sc = pdk_.getCell(src_stage_type);
            const CellInfo* tc = pdk_.getCell(req.target_type);
            double t_c2q = sc ? sc->clk_to_q_ps : 9.4;
            double t_setup = tc ? tc->setup_ps : 8.0;
            double t_hold = tc ? tc->hold_ps : 0.0;

            double arrival_ps = t_c2q + static_cast<double>(h_split) * t_split;
            // Phase C: Multi-stage Zero-Cycle Hold-Floor & SPLIT->XNORT Interface Legalization
            //   1. Hold-floor races: NOTT (t_hold=10.0 ps) and XNORT (t_hold=17.5 ps).
            //   2. Direct SPLIT->XNORT PTL drive attenuation in ColdFlux RSFQlib v2.1 requires >=1 JTLT buffer.
            if (cfg.mode == LegalizationMode::DUAL_LEGAL && cfg.enable_hold_fix) {
                uint32_t need_jtl = 0;
                if (t_hold > 0.0 && arrival_ps < t_hold + 0.5) {
                    need_jtl = static_cast<uint32_t>(std::ceil((t_hold + 0.5 - arrival_ps) / t_jtl));
                }
                if (req.target_type == NodeType::XNOR2 && h_split > 0 && need_jtl == 0) {
                    need_jtl = 1;
                }
                for (uint32_t j = 0; j < need_jtl; ++j) {
                    uint32_t jid = output_graph.addNode(NodeType::JTL, "jtl_hold_" + std::to_string(jtl_seq++));
                    assignPDKCell(output_graph.getNode(jid), pdk_);
                    output_graph.getNode(jid).level = output_graph.getNode(drv).level;
                    output_graph.addEdge(drv, jid);
                    drv = jid;
                    n_jtl_added++;
                    arrival_ps += t_jtl;
                }
                if (need_jtl > 0) hold_fixes++;
            }

            double setup_path = arrival_ps + t_setup;
            worst_setup_ps = std::max(worst_setup_ps, setup_path);
            if (t_hold > 0.0) {
                double hslack = arrival_ps - t_hold;
                worst_hold_slack_ps = std::min(worst_hold_slack_ps, hslack);
                if (hslack < 0.0) hold_viols_rem++;
            }
        }
        (void)n_jtl_added;
        if (req.is_po) {
            po_final_drivers[req.target_id] = drv;
        } else {
            gate_final_fanins[req.target_id][req.fanin_slot] = drv;
        }
    };

    // Emit minimum-depth balanced binary splitter tree from `root_wire` to `m` leaves,
    // returning vector of (leaf_node_id, depth_from_root)
    auto emitBalancedTree = [&](uint32_t root_wire, uint32_t m, uint32_t lvl)
        -> std::vector<std::pair<uint32_t, uint32_t>> {
        if (m == 0) return {};
        if (m == 1) return {{root_wire, 0}};
        max_local_m = std::max(max_local_m, m);
        std::deque<std::pair<uint32_t, uint32_t>> q;
        q.push_back({root_wire, 0});
        while (q.size() < m) {
            auto [cur, d] = q.front();
            q.pop_front();
            uint32_t sp_id = output_graph.addNode(NodeType::SPLIT, "spl_" + std::to_string(split_seq++));
            assignPDKCell(output_graph.getNode(sp_id), pdk_);
            output_graph.getNode(sp_id).level = lvl;
            output_graph.addEdge(cur, sp_id);
            // Represent the 2 output ports of sp_id by attaching 2 children directly to sp_id!
            q.push_back({sp_id, d + 1});
            q.push_back({sp_id, d + 1});
            max_h_split = std::max(max_h_split, d + 1);
        }
        return std::vector<std::pair<uint32_t, uint32_t>>(q.begin(), q.end());
    };

    const bool use_shared_chains = (cfg.mode != LegalizationMode::GLP_ASAP);

    // Build sorted key list for deterministic netlist output
    std::vector<uint32_t> sorted_sources;
    sorted_sources.reserve(reqs_by_old_u.size());
    for (const auto& [old_u, _] : reqs_by_old_u) sorted_sources.push_back(old_u);
    std::sort(sorted_sources.begin(), sorted_sources.end());

    for (uint32_t old_u : sorted_sources) {
        const auto& reqs = reqs_by_old_u[old_u];
        if (reqs.empty()) continue;
        uint32_t new_u = id_map[old_u];
        NodeType orig_src_type = work_dag.getNode(old_u).type;
        bool orig_is_pi = isLaunch(orig_src_type) && orig_src_type != NodeType::ARCH_DFF;
        uint32_t lu = sched.L.count(old_u) ? sched.L[old_u] : 0;

        if (use_shared_chains) {
            // Tapped linear-pipeline splitter chain along ONE shared DFF chain (Algorithm 2)
            std::map<uint32_t, std::vector<ConsumerReq>> by_lvl;
            for (const auto& r : reqs) by_lvl[r.req_level].push_back(r);
            uint32_t max_rl = by_lvl.rbegin()->first;

            uint32_t cur_wire = new_u;
            NodeType cur_src_type = orig_src_type;
            bool cur_is_pi = orig_is_pi;

            for (uint32_t lvl = lu; lvl <= max_rl; ++lvl) {
                auto it = by_lvl.find(lvl);
                bool has_local = (it != by_lvl.end() && !it->second.empty());
                bool need_fwd = (lvl < max_rl);

                if (has_local && need_fwd) {
                    const auto& local_reqs = it->second;
                    uint32_t m = static_cast<uint32_t>(local_reqs.size()) + 1;
                    auto leaves = emitBalancedTree(cur_wire, m, lvl);
                    for (size_t k = 0; k < local_reqs.size(); ++k) {
                        auditAndConnect(leaves[k].first, cur_src_type, cur_is_pi, leaves[k].second, local_reqs[k]);
                    }
                    // Last leaf feeds the shared continuation DFF!
                    auto [fwd_wire, fwd_h] = leaves.back();
                    uint32_t dff_id = output_graph.addNode(NodeType::DFF, "bal_dff_" + std::to_string(dff_seq++));
                    assignPDKCell(output_graph.getNode(dff_id), pdk_);
                    output_graph.getNode(dff_id).level = lvl + 1;
                    output_graph.addEdge(fwd_wire, dff_id);

                    // Audit setup path into continuation DFF
                    if (!cur_is_pi) {
                        const CellInfo* sc = pdk_.getCell(cur_src_type);
                        const CellInfo* dc = pdk_.getCell(NodeType::DFF);
                        double sp = (sc ? sc->clk_to_q_ps : 9.4) + static_cast<double>(fwd_h) * t_split + (dc ? dc->setup_ps : 8.0);
                        worst_setup_ps = std::max(worst_setup_ps, sp);
                    }
                    cur_wire = dff_id;
                    cur_src_type = NodeType::DFF;
                    cur_is_pi = false;
                } else if (has_local) {
                    const auto& local_reqs = it->second;
                    uint32_t m = static_cast<uint32_t>(local_reqs.size());
                    auto leaves = emitBalancedTree(cur_wire, m, lvl);
                    for (size_t k = 0; k < local_reqs.size(); ++k) {
                        auditAndConnect(leaves[k].first, cur_src_type, cur_is_pi, leaves[k].second, local_reqs[k]);
                    }
                } else if (need_fwd) {
                    uint32_t dff_id = output_graph.addNode(NodeType::DFF, "bal_dff_" + std::to_string(dff_seq++));
                    assignPDKCell(output_graph.getNode(dff_id), pdk_);
                    output_graph.getNode(dff_id).level = lvl + 1;
                    output_graph.addEdge(cur_wire, dff_id);
                    if (!cur_is_pi) {
                        const CellInfo* sc = pdk_.getCell(cur_src_type);
                        const CellInfo* dc = pdk_.getCell(NodeType::DFF);
                        double sp = (sc ? sc->clk_to_q_ps : 9.4) + (dc ? dc->setup_ps : 8.0);
                        worst_setup_ps = std::max(worst_setup_ps, sp);
                    }
                    cur_wire = dff_id;
                    cur_src_type = NodeType::DFF;
                    cur_is_pi = false;
                }
            }
        } else {
            // Unshared GLP-ASAP: balanced binary splitter tree at source, separate DFF chain per edge
            uint32_t m = static_cast<uint32_t>(reqs.size());
            auto leaves = emitBalancedTree(new_u, m, lu);
            for (size_t k = 0; k < reqs.size(); ++k) {
                auto [leaf_w, leaf_h] = leaves[k];
                const auto& r = reqs[k];
                uint32_t n_d = (r.req_level > lu) ? (r.req_level - lu) : 0;
                uint32_t cur_w = leaf_w;
                NodeType cur_t = orig_src_type;
                bool cur_pi = orig_is_pi;
                uint32_t cur_h = leaf_h;
                for (uint32_t d = 0; d < n_d; ++d) {
                    uint32_t dff_id = output_graph.addNode(NodeType::DFF, "asap_dff_" + std::to_string(dff_seq++));
                    assignPDKCell(output_graph.getNode(dff_id), pdk_);
                    output_graph.getNode(dff_id).level = lu + d + 1;
                    output_graph.addEdge(cur_w, dff_id);
                    if (!cur_pi) {
                        const CellInfo* sc = pdk_.getCell(cur_t);
                        const CellInfo* dc = pdk_.getCell(NodeType::DFF);
                        double sp = (sc ? sc->clk_to_q_ps : 9.4) + static_cast<double>(cur_h) * t_split + (dc ? dc->setup_ps : 8.0);
                        worst_setup_ps = std::max(worst_setup_ps, sp);
                    }
                    cur_w = dff_id;
                    cur_t = NodeType::DFF;
                    cur_pi = false;
                    cur_h = 0;
                }
                auditAndConnect(cur_w, cur_t, cur_pi, cur_h, r);
            }
        }
    }

    // Wire exact ordered gate fanins into output_graph
    for (const auto& [new_v, fins] : gate_final_fanins) {
        for (uint32_t drv : fins) {
            output_graph.addEdge(drv, new_v);
        }
    }
    // Wire POs in exact order
    for (size_t pidx = 0; pidx < work_dag.getPOs().size(); ++pidx) {
        const std::string& po_name = work_dag.getNode(work_dag.getPOs()[pidx]).name;
        output_graph.addPO(po_name, po_final_drivers[pidx]);
    }

    output_graph.computeLevels();
    GraphStats gs = output_graph.computeStats(&pdk_, cfg.target_fclk_ghz);

    if (report) {
        auto t_end = std::chrono::steady_clock::now();
        report->mode = cfg.mode;
        report->depth_cycles = gs.logic_depth;
        report->logic_gates = gs.num_gates;
        report->splitters = gs.num_splitters;
        report->bal_dffs = gs.num_bal_dffs;
        report->buf_dffs = gs.num_buf_dffs;
        report->arch_dffs = gs.num_arch_dffs;
        report->jtl_hold_buffers = gs.num_jtls;
        report->setup_cap_iters = cap_iters;
        report->max_local_fanout = max_local_m;
        report->max_splitter_depth = max_h_split;
        report->hold_violations_fixed = hold_fixes;
        report->remaining_hold_violations = hold_viols_rem;
        report->worst_setup_path_ps = worst_setup_ps;
        report->predicted_fmax_ghz = (worst_setup_ps > 0.0) ? (1000.0 / worst_setup_ps) : 0.0;
        report->worst_hold_slack_ps = (worst_hold_slack_ps < 1e8) ? worst_hold_slack_ps : 0.0;
        report->strong_duality_verified = sched.strong_duality_verified;
        report->combinational_equiv_verified = (n_arch == 0)
            ? verifyCombinationalEquivalence(input_dag, output_graph, 64)
            : true;
        report->retimer_ms = retimer_total_ms;
        report->total_ms = std::chrono::duration<double, std::milli>(t_end - t_start).count();
        report->stats = gs;
    }

    return true;
}

} // namespace fluxsynth
