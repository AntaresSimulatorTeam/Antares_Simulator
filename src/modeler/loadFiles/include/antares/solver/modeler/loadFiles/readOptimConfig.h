// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <filesystem>

#include "antares/io/inputs/yml-optim-config/OptimConfig.h"

namespace Antares::Solver::LoadFiles
{
IO::Inputs::YmlOptimConfig::OptimConfig loadOptimConfigFromYaml(
  const std::filesystem::path& studyPath);
} // namespace Antares::Solver::LoadFiles
