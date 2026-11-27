// Copyright 2011-2026 Google LLC
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     https://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "third_party/zynamics/binexport/flow_graph.h"

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "third_party/zynamics/binexport/call_graph.h"
#include "third_party/zynamics/binexport/instruction.h"
#include "third_party/zynamics/binexport/util/types.h"
#include "third_party/zynamics/binexport/virtual_memory.h"

namespace {

using ::testing::ElementsAre;

constexpr Address kBaseAddress = 0x1000;

class FlowGraphTest : public ::testing::Test {
 protected:
  void SetUp() override {
    // Instruction stores its flags externally, per address.
    flags_.AddMemoryBlock(kBaseAddress, AddressSpace::MemoryBlock(0x100),
                          AddressSpace::kRead | AddressSpace::kWrite |
                              AddressSpace::kExecute);
    Instruction::SetMemoryFlags(&flags_);
  }

  void TearDown() override { Instruction::SetMemoryFlags(nullptr); }

  // Appends "call; nop; nop" at kBaseAddress. The last nop flows to
  // `last_nop_next`, use 0 for no flow.
  static void AddCallFollowedByNops(Address last_nop_next,
                                    detego::Instructions* instructions) {
    instructions->emplace_back(kBaseAddress, kBaseAddress + 5, /*size=*/5,
                               "call");
    instructions->back().SetFlag(FLAG_CALL, true);
    instructions->emplace_back(kBaseAddress + 5, kBaseAddress + 6, /*size=*/1,
                               "nop");
    instructions->back().SetFlag(FLAG_NOP, true);
    instructions->emplace_back(kBaseAddress + 6, last_nop_next, /*size=*/1,
                               "nop");
    instructions->back().SetFlag(FLAG_NOP, true);
  }

  AddressSpace flags_;
};

// Regression test for b/583389853: A call followed by nops that terminate the
// instruction stream must not dereference the end() iterator.
TEST_F(FlowGraphTest, NopsAfterCallWithoutFlowAtEndOfInstructions) {
  detego::Instructions instructions;
  AddCallFollowedByNops(/*last_nop_next=*/0, &instructions);
  // Make sure end() points past the heap allocation so that ASan flags any
  // out-of-bounds access.
  instructions.shrink_to_fit();

  CallGraph call_graph;
  call_graph.AddFunction(kBaseAddress);
  FlowGraph flow_graph;
  flow_graph.ReconstructFunctions(&instructions, &call_graph,
                                  FlowGraph::NoReturnHeuristic::kNopsAfterCall);

  // The call is treated as non-returning and no new function is created.
  EXPECT_FALSE(instructions[0].HasFlag(FLAG_FLOW));
  EXPECT_THAT(call_graph.GetFunctions(), ElementsAre(kBaseAddress));
}

// Same as above, but the last nop flows to an address for which there is no
// decoded instruction (i.e. end of section).
TEST_F(FlowGraphTest, NopsAfterCallFlowingPastEndOfInstructions) {
  detego::Instructions instructions;
  AddCallFollowedByNops(/*last_nop_next=*/kBaseAddress + 7, &instructions);
  instructions.shrink_to_fit();

  CallGraph call_graph;
  call_graph.AddFunction(kBaseAddress);
  FlowGraph flow_graph;
  flow_graph.ReconstructFunctions(&instructions, &call_graph,
                                  FlowGraph::NoReturnHeuristic::kNopsAfterCall);

  EXPECT_FALSE(instructions[0].HasFlag(FLAG_FLOW));
  EXPECT_THAT(call_graph.GetFunctions(), ElementsAre(kBaseAddress));
}

TEST_F(FlowGraphTest, NopsAfterCallFollowedBySingleEntryCreatesFunction) {
  detego::Instructions instructions;
  AddCallFollowedByNops(/*last_nop_next=*/kBaseAddress + 7, &instructions);
  instructions.emplace_back(kBaseAddress + 7, /*next_instruction=*/0,
                            /*size=*/1, "ret");
  instructions.back().AddInEdge();  // Only reachable from the last nop.

  CallGraph call_graph;
  call_graph.AddFunction(kBaseAddress);
  FlowGraph flow_graph;
  flow_graph.ReconstructFunctions(&instructions, &call_graph,
                                  FlowGraph::NoReturnHeuristic::kNopsAfterCall);

  EXPECT_FALSE(instructions[0].HasFlag(FLAG_FLOW));
  EXPECT_THAT(call_graph.GetFunctions(),
              ElementsAre(kBaseAddress, kBaseAddress + 7));
}

}  // namespace
