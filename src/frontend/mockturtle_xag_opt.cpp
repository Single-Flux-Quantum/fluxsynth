// FluxCore v2.1: Live EPFL Mockturtle XAG Algebraic & Boolean SFQ Optimizer
// Directly links EPFL lsils/mockturtle (commit 1c9c3af, Tempia Calvino et al.)
// Implements XAG NPN cut rewriting, XAG resubstitution, XAG algebraic balancing,
// XAG algebraic depth rewriting, and SOP cut rebalancing on AIGER inputs,
// emitting equivalence-verifiable structural Verilog for ColdFlux SFQ mapping.

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>

#include <lorina/aiger.hpp>
#include <mockturtle/algorithms/balancing.hpp>
#include <mockturtle/algorithms/balancing/esop_balancing.hpp>
#include <mockturtle/algorithms/balancing/sop_balancing.hpp>
#include <mockturtle/algorithms/cleanup.hpp>
#include <mockturtle/algorithms/cut_rewriting.hpp>
#include <mockturtle/algorithms/node_resynthesis/xag_npn.hpp>
#include <mockturtle/algorithms/xag_algebraic_rewriting.hpp>
#include <mockturtle/algorithms/xag_balancing.hpp>
#include <mockturtle/algorithms/xag_resub.hpp>
#include <mockturtle/io/aiger_reader.hpp>
#include <mockturtle/io/write_verilog.hpp>
#include <mockturtle/networks/xag.hpp>
#include <mockturtle/views/depth_view.hpp>
#include <mockturtle/views/fanout_view.hpp>

using namespace mockturtle;

static uint32_t get_depth( xag_network const& ntk )
{
  depth_view<xag_network> d{ ntk };
  return d.depth();
}

int main( int argc, char** argv )
{
  if ( argc < 3 )
  {
    std::cerr << "Usage: mockturtle_sfq_opt <input.aig> <output.v> [max_cut_size=6]\n";
    return 1;
  }

  std::string const in_aig = argv[1];
  std::string const out_v = argv[2];
  uint32_t const cut_size = ( argc >= 4 ) ? static_cast<uint32_t>( std::atoi( argv[3] ) ) : 6u;

  xag_network xag;
  if ( lorina::read_aiger( in_aig, aiger_reader( xag ) ) != lorina::return_code::success )
  {
    std::cerr << "{\"error\": \"failed_read_aiger\"}\n";
    return 2;
  }

  auto t0 = std::chrono::steady_clock::now();
  uint32_t const gates_in = xag.num_gates();
  uint32_t const depth_in = get_depth( xag );

  xag_npn_resynthesis<xag_network> resyn;
  cut_rewriting_params cr_ps;
  cr_ps.cut_enumeration_ps.cut_size = 4u;
  cr_ps.allow_zero_gain = true;

  xag_balancing_params xb_ps;
  xb_ps.minimize_levels = true;
  xb_ps.fast_mode = false;

  resubstitution_params resub_ps;
  resub_ps.max_pis = 8u;
  resub_ps.max_inserts = 1u;
  resub_ps.preserve_depth = true;
  resub_ps.progress = false;

  sop_rebalancing<xag_network> sop_bal;
  esop_rebalancing<xag_network> esop_bal;
  balancing_params bal_ps;
  bal_ps.cut_enumeration_ps.cut_size = cut_size;
  bal_ps.only_on_critical_path = false;

  // Step 1: Initial XAG algebraic balancing + Boolean NPN cut rewriting + XAG resub
  xag_balance( xag, xb_ps );
  cut_rewriting_with_compatibility_graph( xag, resyn, cr_ps );
  xag = cleanup_dangling( xag );
  {
    depth_view<xag_network> dx{ xag };
    fanout_view<depth_view<xag_network>> fx{ dx };
    xag_resubstitution( fx, resub_ps );
    xag = cleanup_dangling( xag );
  }

  // Step 2: Iterative Tempia Calvino XAG algebraic depth rewriting + SOP cut rebalancing
  for ( int round = 0; round < 2; ++round )
  {
    xag_balance( xag, xb_ps );

    // Selective algebraic depth rewriting on critical paths
    {
      xag_algebraic_depth_rewriting_params adr_ps;
      adr_ps.strategy = xag_algebraic_depth_rewriting_params::selective;
      adr_ps.allow_area_increase = true;
      depth_view<xag_network> dx{ xag };
      xag_algebraic_depth_rewriting( dx, adr_ps );
      xag = cleanup_dangling( xag );
    }

    // Boolean SOP and ESOP cut rebalancing (Tempia Calvino et al., for networks up to 15k gates)
    if ( xag.num_gates() <= 15000u )
    {
      {
        xag_network cand = balancing( xag, { sop_bal }, bal_ps );
        cand = cleanup_dangling( cand );
        if ( get_depth( cand ) < get_depth( xag ) ||
             ( get_depth( cand ) == get_depth( xag ) && cand.num_gates() < xag.num_gates() ) )
        {
          xag = std::move( cand );
        }
      }
      {
        xag_network cand = balancing( xag, { esop_bal }, bal_ps );
        cand = cleanup_dangling( cand );
        if ( get_depth( cand ) < get_depth( xag ) ||
             ( get_depth( cand ) == get_depth( xag ) && cand.num_gates() < xag.num_gates() ) )
        {
          xag = std::move( cand );
        }
      }
    }

    // Aggressive algebraic depth rewriting (bounded overhead)
    {
      xag_network cand = xag.clone();
      xag_algebraic_depth_rewriting_params adr_ps;
      adr_ps.strategy = xag_algebraic_depth_rewriting_params::aggressive;
      adr_ps.overhead = 1.35f;
      adr_ps.allow_area_increase = true;
      depth_view<xag_network> dx{ cand };
      xag_algebraic_depth_rewriting( dx, adr_ps );
      cand = cleanup_dangling( cand );
      xag_balance( cand, xb_ps );
      if ( get_depth( cand ) < get_depth( xag ) ||
           ( get_depth( cand ) == get_depth( xag ) && cand.num_gates() < xag.num_gates() ) )
      {
        xag = std::move( cand );
      }
    }

    // Depth-preserving XAG Boolean resubstitution to compact area without hurting depth
    if ( xag.num_gates() <= 15000u )
    {
      depth_view<xag_network> dx{ xag };
      fanout_view<depth_view<xag_network>> fx{ dx };
      xag_resubstitution( fx, resub_ps );
      xag = cleanup_dangling( xag );
    }
    xag_balance( xag, xb_ps );
  }

  auto t1 = std::chrono::steady_clock::now();
  double const ms = std::chrono::duration<double, std::milli>( t1 - t0 ).count();

  uint32_t const gates_out = xag.num_gates();
  uint32_t const depth_out = get_depth( xag );
  uint32_t xor_cnt = 0, and_cnt = 0;
  xag.foreach_gate( [&]( auto const& n ) {
    if ( xag.is_xor( n ) )
      ++xor_cnt;
    else
      ++and_cnt;
  } );

  write_verilog( xag, out_v );

  std::cout << "{"
            << "\"gates_in\": " << gates_in << ", "
            << "\"depth_in\": " << depth_in << ", "
            << "\"gates_out\": " << gates_out << ", "
            << "\"depth_out\": " << depth_out << ", "
            << "\"and_gates\": " << and_cnt << ", "
            << "\"xor_gates\": " << xor_cnt << ", "
            << "\"runtime_ms\": " << ms
            << "}\n";
  return 0;
}
