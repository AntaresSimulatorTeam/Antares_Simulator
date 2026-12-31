// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <functional>
#include <span>
#include <vector>

// Algorithmic cores of the thermal heuristics run between the two optimisations. They are shared
// by the legacy thermal clusters and by the GEMS components whose integer strategy is "heuristic".

/// Heuristic "fast": guide number of units at each time step, ceil(production / unit size).
/// Throws std::invalid_argument if NbGrpCourbeGuide holds less than NombreDePasDeTemps values.
void OPT_CalculerLaCourbeGuideDuNombreDeGroupes(int NombreDePasDeTemps,
                                                const std::function<double(int)>& production,
                                                double TailleUnitaireDUnGroupe,
                                                std::vector<int>& NbGrpCourbeGuide);

/// Heuristic "fast": number of units on, constant by blocks of MUTetMDT time steps, at least
/// equal to the guide. Returns false if no solution was found (NbGrpOpt is then meaningless).
/// Contract: NombreDePasDeTemps > 0, MUTetMDT in [1, NombreDePasDeTemps] (the legacy durations are
/// bounded to [1, 168] when the study is loaded, the GEMS ones to [1, horizon]), and both vectors
/// are distinct and hold at least NombreDePasDeTemps values. Throws std::invalid_argument
/// otherwise.
[[nodiscard]] bool OPT_CalculerLeNombreDeGroupesParBlocsDeMUTetMDT(
  int NombreDePasDeTemps,
  int MUTetMDT,
  const std::vector<int>& NbGrpCourbeGuide,
  std::vector<int>& NbGrpOpt);

namespace Antares::Optimization
{
/// GEMS fast schedule: every cyclic block contains at least duration time steps.
/// The guide is nonempty and duration is in [1, guide.size()].
[[nodiscard]] std::vector<int> computeFullBlockSchedule(std::span<const int> guide,
                                                        std::size_t duration);
} // namespace Antares::Optimization

/// Heuristic "accurate": adjusts the minimum number of units on to respect the minimum up and
/// down durations (auxiliary linear problem). NbMinOptDeGroupesEnMarche is updated in place when
/// the auxiliary problem has a representable solution. Returns whether it was updated.
/// Contract: NombreDePasDeTempsProblemeHebdo > 0, both durations in [1,
/// NombreDePasDeTempsProblemeHebdo] (the legacy durations are bounded to [1, 168] when the study is
/// loaded, the GEMS ones to [1, horizon]), and both vectors hold at least
/// NombreDePasDeTempsProblemeHebdo values. Throws std::invalid_argument otherwise.
bool OPT_ResoudreLePbLineaireDuNombreMinDeGroupesEnMarche(
  std::vector<int>& NbMinOptDeGroupesEnMarche,
  const std::vector<int>& NombreMaxDeGroupesEnMarcheDuPalierThermique,
  int DureeMinimaleDeMarcheDUnGroupeDuPalierThermique,
  int DureeMinimaleDArretDUnGroupeDuPalierThermique,
  int NombreDePasDeTempsProblemeHebdo);
