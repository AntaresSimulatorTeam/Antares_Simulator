// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "antares/io/inputs/yml-model/Library.h"
#include "antares/study/system-model/heuristic.h"
#include "antares/study/system-model/library.h"

namespace Antares::IO::Inputs::ModelConverter
{
/// Converts a library, giving its models the heuristics of optim-config.yml
ModelerStudy::SystemModel::Library convert(
  const YmlModel::Library& library,
  const ModelerStudy::SystemModel::HeuristicsByModel& heuristicsByModel = {});
} // namespace Antares::IO::Inputs::ModelConverter
