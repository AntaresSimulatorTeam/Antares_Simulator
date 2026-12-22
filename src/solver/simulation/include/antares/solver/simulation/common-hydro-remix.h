// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#ifndef __SOLVER_SIMULATION_COMMON_HYDRO_REMIX_H__
#define __SOLVER_SIMULATION_COMMON_HYDRO_REMIX_H__

#include <memory>
#include <vector>

#include "antares/solver/simulation/remix-storage/cumulation-constraint-for-remix.h"
#include "antares/solver/simulation/remix-storage/storage-for-remix-interface.h"
#include "antares/solver/simulation/sim_structure_probleme_economique.h"
#include "antares/study/area/area.h"

namespace Antares::Solver::Simulation
{
std::vector<double> extractSTSwithdrawalMax(const PROPERTIES& sts_properties,
                                            const unsigned firstHourOfWeek);

std::vector<CumulationConstraintForRemix> extractSTScumulationConstraints(
  const PROPERTIES& sts_properties,
  const unsigned firstHourOfWeek,
  const unsigned year);

std::shared_ptr<IStorageForRemix> extractSTSforRemix(const Data::Area& area,
                                                     PROBLEME_HEBDO& problem,
                                                     unsigned stsIndex);

} // namespace Antares::Solver::Simulation

#endif // __SOLVER_SIMULATION_COMMON_HYDRO_REMIX_H__
