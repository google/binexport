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

#include "third_party/zynamics/binexport/binexport.h"

#include <vector>

#include "third_party/absl/log/check.h"
#include "third_party/absl/log/log.h"
#include "third_party/absl/status/status.h"
#include "third_party/absl/strings/str_cat.h"
#include "third_party/zynamics/binexport/util/types.h"

namespace security::binexport {

absl::StatusOr<Address> GetBasicBlockAddress(const BinExport2& proto,
                                             int index) {
  if (index < 0 || index >= proto.basic_block_size()) {
    return absl::InvalidArgumentError(
        absl::StrCat("Basic block index ", index, " out of range"));
  }
  const BinExport2::BasicBlock& basic_block = proto.basic_block(index);
  if (basic_block.instruction_index().empty()) {
    return absl::FailedPreconditionError(
        absl::StrCat("Basic block ", index, " has no instructions"));
  }
  return GetInstructionAddress(proto,
                               basic_block.instruction_index(0).begin_index());
}

absl::StatusOr<Address> GetInstructionAddress(const BinExport2& proto,
                                              int index) {
  if (index < 0 || index >= proto.instruction_size()) {
    return absl::InvalidArgumentError(
        absl::StrCat("Instruction index ", index, " out of range"));
  }
  // Either the instruction has an address stored directly or we keep iterating
  // previous instructions until we find one that does, adding the correct
  // offset. This assumes that there will always be a previous instruction with
  // an absolute address.
  const BinExport2::Instruction* instruction = &proto.instruction(index);
  if (instruction->has_address()) {
    return instruction->address();
  }
  if (index == 0) {
    return absl::FailedPreconditionError("Instruction 0 has no address");
  }
  int delta = 0;
  for (int i = index - 1; i >= 0; --i) {
    instruction = &proto.instruction(i);
    delta += instruction->raw_bytes().size();
    if (instruction->has_address()) {
      return instruction->address() + delta;
    }
  }
  return absl::FailedPreconditionError(
      absl::StrCat("Instruction ", index, " has no resolvable address"));
}

std::vector<Address> GetAllInstructionAddresses(const BinExport2& proto) {
  if (proto.instruction().empty()) {
    return {};
  }
  DCHECK(proto.instruction(0).has_address());
  if (!proto.instruction(0).has_address()) {
    return {};
  }
  std::vector<Address> result;
  result.reserve(proto.instruction_size());
  Address address = 0;
  Address next_address = 0;
  for (const auto& instruction : proto.instruction()) {
    if (instruction.has_address()) {
      address = instruction.address();
      next_address = address + instruction.raw_bytes().size();
    } else {
      address = next_address;
      next_address += instruction.raw_bytes().size();
    }
    result.push_back(address);
  }
  return result;
}

}  // namespace security::binexport
