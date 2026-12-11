// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <memory>

#include "storage-for-remix-interface.h"

namespace Antares::Solver::Simulation
{
void shavePeaksByRemixingStorageGen(const std::vector<double>& Load,
                                    std::vector<double>& UnsupE,
                                    const std::vector<double>& Spillage,
                                    ListStorageForRemix storagesForRemix);

void checkInput(const std::vector<double>& Load,
                const std::vector<double>& UnsupE,
                const std::vector<double>& Spillage,
                const ListStorageForRemix& storagesForRemix);

void collectRemixDebugInfo(const ListStorageForRemix& storagesForRemix, std::stringstream& stream);

} // namespace Antares::Solver::Simulation
