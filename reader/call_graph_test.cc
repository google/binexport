// Copyright 2011-2024 Google LLC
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

// Tests the functionality of the CallGraph class.

#include "third_party/zynamics/binexport/reader/call_graph.h"

#include <memory>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "third_party/absl/status/status.h"
#include "third_party/absl/status/status_matchers.h"  // IWYU pragma: keep
#include "third_party/zynamics/binexport/binexport2.pb.h"
#include "third_party/zynamics/binexport/reader/graph_utility.h"
#include "third_party/zynamics/binexport/testing.h"
#include "third_party/zynamics/binexport/util/types.h"

namespace security::binexport {
namespace {

using ::absl_testing::StatusIs;
using ::testing::Eq;
using ::testing::IsNull;
using ::testing::NotNull;

constexpr char kBinExport2Item[] =
    "binexport/reader/testdata/"
    "0000500ed9f688a309ee2176462eb978efa9a2fb80fcceb5d8fd08168ea50dfd."
    "BinExport";

BinExport2 MakeValidCallGraphProto() {
  BinExport2 proto;
  proto.mutable_meta_information()->set_executable_id("test_binary");
  proto.add_module()->set_name("test_module");
  proto.add_library()->set_name("test_library");

  auto* call_graph = proto.mutable_call_graph();
  auto* v0 = call_graph->add_vertex();
  v0->set_address(Address{0x1000});
  v0->set_type(BinExport2::CallGraph::Vertex::NORMAL);
  v0->set_module_index(0);

  auto* v1 = call_graph->add_vertex();
  v1->set_address(Address{0x2000});
  v1->set_type(BinExport2::CallGraph::Vertex::LIBRARY);
  v1->set_library_index(0);

  auto* edge = call_graph->add_edge();
  edge->set_source_vertex_index(0);
  edge->set_target_vertex_index(1);
  return proto;
}

void ExpectInvalidCallGraph(const BinExport2& proto) {
  EXPECT_THAT(CallGraph::FromBinExport2(proto),
              StatusIs(absl::StatusCode::kInvalidArgument));
  EXPECT_DEATH(CallGraph::FromBinExport2Proto(proto),
               "Check failed: call_graph is OK");
}

class CallGraphTest : public testing::Test {
 protected:
  void SetUp() override {
    proto_ = GetBinExportForTesting(kBinExport2Item);
    ABSL_ASSERT_OK_AND_ASSIGN(call_graph_, CallGraph::FromBinExport2(proto_));
  }

  std::unique_ptr<CallGraph> call_graph_;
  BinExport2 proto_;
};

TEST_F(CallGraphTest, ReadValidData) {
  EXPECT_THAT(boost::num_vertices(call_graph_->graph()),
              Eq(proto_.call_graph().vertex_size()));
  EXPECT_THAT(boost::num_edges(call_graph_->graph()),
              Eq(proto_.call_graph().edge_size()));
}

TEST_F(CallGraphTest, ValidateVertex) {
  int counter = 0;
  for (const auto& vertex : proto_.call_graph().vertex()) {
    if (IsValidVertex(call_graph_->GetVertex(vertex.address()))) {
      ++counter;
    }
  }
  EXPECT_THAT(counter, Eq(proto_.call_graph().vertex_size()));
}

TEST_F(CallGraphTest, GetVertexGetAddress) {
  for (const auto& vertex : proto_.call_graph().vertex()) {
    const auto address = vertex.address();
    EXPECT_THAT(call_graph_->GetAddress(call_graph_->GetVertex(address)),
                Eq(address));
  }
}

TEST(CallGraphBoundsTest, ValidCallGraph) {
  const BinExport2 proto = MakeValidCallGraphProto();
  ABSL_ASSERT_OK_AND_ASSIGN(std::unique_ptr<CallGraph> call_graph,
                            CallGraph::FromBinExport2(proto));
  const CallGraph::Graph& graph = call_graph->graph();
  EXPECT_THAT(boost::num_vertices(graph), Eq(2));
  EXPECT_THAT(boost::num_edges(graph), Eq(1));
  EXPECT_THAT(graph[call_graph->GetVertex(0x1000)].module_name,
              Eq("test_module"));
  EXPECT_THAT(graph[call_graph->GetVertex(0x2000)].library_name,
              Eq("test_library"));

  std::unique_ptr<CallGraph> legacy_graph =
      CallGraph::FromBinExport2Proto(proto);
  ASSERT_THAT(legacy_graph, NotNull());
  EXPECT_THAT(boost::num_vertices(legacy_graph->graph()), Eq(2));
  EXPECT_THAT(boost::num_edges(legacy_graph->graph()), Eq(1));
}

TEST(CallGraphBoundsTest, InvalidEdgeSourceVertexIndex) {
  {
    BinExport2 proto = MakeValidCallGraphProto();
    proto.mutable_call_graph()->mutable_edge(0)->set_source_vertex_index(2);
    ExpectInvalidCallGraph(proto);
  }
  {
    BinExport2 proto = MakeValidCallGraphProto();
    proto.mutable_call_graph()->mutable_edge(0)->set_source_vertex_index(-1);
    ExpectInvalidCallGraph(proto);
  }
}

TEST(CallGraphBoundsTest, InvalidEdgeTargetVertexIndex) {
  {
    BinExport2 proto = MakeValidCallGraphProto();
    proto.mutable_call_graph()->mutable_edge(0)->set_target_vertex_index(2);
    ExpectInvalidCallGraph(proto);
  }
  {
    BinExport2 proto = MakeValidCallGraphProto();
    proto.mutable_call_graph()->mutable_edge(0)->set_target_vertex_index(-1);
    ExpectInvalidCallGraph(proto);
  }
}

TEST(CallGraphBoundsTest, EdgeWithEmptyVertices) {
  BinExport2 proto;
  proto.mutable_call_graph()->add_edge();
  ExpectInvalidCallGraph(proto);
}

TEST(CallGraphBoundsTest, InvalidModuleIndex) {
  {
    BinExport2 proto = MakeValidCallGraphProto();
    proto.mutable_call_graph()->mutable_vertex(0)->set_module_index(1);
    ExpectInvalidCallGraph(proto);
  }
  {
    BinExport2 proto = MakeValidCallGraphProto();
    proto.mutable_call_graph()->mutable_vertex(0)->set_module_index(-1);
    ExpectInvalidCallGraph(proto);
  }
}

TEST(CallGraphBoundsTest, InvalidLibraryIndex) {
  {
    BinExport2 proto = MakeValidCallGraphProto();
    proto.mutable_call_graph()->mutable_vertex(1)->set_library_index(1);
    ExpectInvalidCallGraph(proto);
  }
  {
    BinExport2 proto = MakeValidCallGraphProto();
    proto.mutable_call_graph()->mutable_vertex(1)->set_library_index(-1);
    ExpectInvalidCallGraph(proto);
  }
}

TEST(CallGraphBoundsTest, UnsortedVertices) {
  BinExport2 proto = MakeValidCallGraphProto();
  proto.mutable_call_graph()->mutable_vertex(0)->set_address(0x2000);
  proto.mutable_call_graph()->mutable_vertex(1)->set_address(0x1000);
  ExpectInvalidCallGraph(proto);
}

}  // namespace
}  // namespace security::binexport
