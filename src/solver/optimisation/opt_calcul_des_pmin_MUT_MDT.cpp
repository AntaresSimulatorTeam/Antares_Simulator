// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string>

#include "antares/solver/optimisation/thermalHeuristicsCore.h"
#include "antares/solver/simulation/sim_structure_probleme_economique.h"

constexpr double ZERO_PMIN = 1.e-2;

std::vector<int> Antares::Optimization::computeFullBlockSchedule(std::span<const int> guide,
                                                                 std::size_t duration)
{
    const auto horizon = guide.size();
    if (duration == 0 || duration > horizon)
    {
        throw std::invalid_argument("Fast thermal heuristic: invalid block duration");
    }
    const auto blocks = horizon / duration;
    const auto remainder = horizon % duration;
    // Unlike the legacy partition, include the remainder in the last block. Try all cyclic
    // placements of that block (only duration phases when evenly divisible).
    const auto phases = blocks == 1 ? 1 : (remainder == 0 ? duration : horizon);
    const auto blockLength = [=](std::size_t block)
    { return duration + (block + 1 == blocks ? remainder : 0); };
    const auto blockMax = [=](std::size_t offset, std::size_t length)
    {
        int units = 0;
        for (std::size_t t = offset; t < offset + length; ++t)
        {
            units = std::max(units, guide[t % horizon]);
        }
        return units;
    };
    std::size_t bestStart = 0;
    auto bestScore = std::numeric_limits<double>::infinity();
    for (std::size_t start = 0; start < phases; ++start)
    {
        double score = 0.;
        auto offset = start;
        for (std::size_t block = 0; block < blocks; ++block)
        {
            const auto length = blockLength(block);
            score += static_cast<double>(blockMax(offset, length)) * length;
            offset += length;
        }
        if (score < bestScore)
        {
            bestScore = score;
            bestStart = start;
        }
    }
    std::vector<int> best(horizon);
    auto offset = bestStart;
    for (std::size_t block = 0; block < blocks; ++block)
    {
        const auto length = blockLength(block);
        const auto units = blockMax(offset, length);
        for (std::size_t t = offset; t < offset + length; ++t)
        {
            best[t % horizon] = units;
        }
        offset += length;
    }
    return best;
}

double OPT_CalculerAireMaxPminJour(int PremierPdt,
                                   int DernierPdt,
                                   int MUTetMDT,
                                   int NombreDePasDeTemps,
                                   const std::vector<int>& NbGrpCourbeGuide,
                                   std::vector<int>& NbGrpOpt)
{
    double Cout = 0.0;
    int NbMx = 0;

    for (int hour = 0; hour < PremierPdt; hour++)
    {
        if (NbGrpCourbeGuide[hour] > NbMx)
        {
            NbMx = NbGrpCourbeGuide[hour];
        }
    }

    for (int hour = DernierPdt; hour < NombreDePasDeTemps; hour++)
    {
        if (NbGrpCourbeGuide[hour] > NbMx)
        {
            NbMx = NbGrpCourbeGuide[hour];
        }
    }

    for (int hour = 0; hour < PremierPdt; hour++)
    {
        NbGrpOpt[hour] = NbMx;
        Cout += static_cast<double>(NbGrpOpt[hour]) - NbGrpCourbeGuide[hour];
    }

    for (int hour = DernierPdt; hour < NombreDePasDeTemps; hour++)
    {
        NbGrpOpt[hour] = NbMx;
        Cout += static_cast<double>(NbGrpOpt[hour]) - NbGrpCourbeGuide[hour];
    }

    int hour = PremierPdt;
    while (hour < DernierPdt)
    {
        NbMx = 0;
        int countMUT = 0;
        for (countMUT = 0; countMUT < MUTetMDT && hour < DernierPdt; countMUT++, hour++)
        {
            if (NbGrpCourbeGuide[hour] > NbMx)
            {
                NbMx = NbGrpCourbeGuide[hour];
            }
        }

        hour -= countMUT;
        for (countMUT = 0; countMUT < MUTetMDT && hour < DernierPdt; countMUT++, hour++)
        {
            NbGrpOpt[hour] = NbMx;
            Cout += static_cast<double>(NbGrpOpt[hour]) - NbGrpCourbeGuide[hour];
        }
    }

    return (Cout);
}

void OPT_CalculerLaCourbeGuideDuNombreDeGroupes(int NombreDePasDeTemps,
                                                const std::function<double(int)>& production,
                                                double TailleUnitaireDUnGroupe,
                                                std::vector<int>& NbGrpCourbeGuide)
{
    if (NombreDePasDeTemps < 0
        || NbGrpCourbeGuide.size() < static_cast<std::size_t>(NombreDePasDeTemps))
    {
        throw std::invalid_argument("Fast thermal heuristic: the guide must have "
                                    + std::to_string(NombreDePasDeTemps) + " time steps");
    }
    for (int Pdt = 0; Pdt < NombreDePasDeTemps; ++Pdt)
    {
        const double P = production(Pdt);
        auto& nbGroupes = NbGrpCourbeGuide[static_cast<std::size_t>(Pdt)];

        nbGroupes = 0;
        if (fabs(P) < ZERO_PMIN)
        {
            continue;
        }

        const double rounded = std::ceil(
          TailleUnitaireDUnGroupe > ZERO_PMIN ? P / TailleUnitaireDUnGroupe : P);
        if (!std::isfinite(rounded) || rounded < std::numeric_limits<int>::min()
            || rounded > std::numeric_limits<int>::max())
        {
            throw std::invalid_argument(
              "Fast thermal heuristic: guide unit count out of range at time step "
              + std::to_string(Pdt));
        }
        nbGroupes = static_cast<int>(rounded);
    }
}

bool OPT_CalculerLeNombreDeGroupesParBlocsDeMUTetMDT(int NombreDePasDeTemps,
                                                     int MUTetMDT,
                                                     const std::vector<int>& NbGrpCourbeGuide,
                                                     std::vector<int>& NbGrpOpt)
{
    if (NombreDePasDeTemps <= 0 || MUTetMDT < 1 || MUTetMDT > NombreDePasDeTemps)
    {
        throw std::invalid_argument("Fast thermal heuristic: duration " + std::to_string(MUTetMDT)
                                    + " not in [1, " + std::to_string(NombreDePasDeTemps) + "]");
    }
    if (&NbGrpCourbeGuide == &NbGrpOpt)
    {
        throw std::invalid_argument("Fast thermal heuristic: guide and output must be distinct");
    }
    const auto size = static_cast<std::size_t>(NombreDePasDeTemps);
    if (NbGrpCourbeGuide.size() < size || NbGrpOpt.size() < size)
    {
        throw std::invalid_argument("Fast thermal heuristic: the numbers of units must have "
                                    + std::to_string(NombreDePasDeTemps) + " time steps");
    }

    double EcartOpt = LINFINI_ANTARES;
    int iOpt = -1;

    int IntervalleDAjustement = MUTetMDT;
    if (NombreDePasDeTemps - MUTetMDT < IntervalleDAjustement)
    {
        IntervalleDAjustement = NombreDePasDeTemps - MUTetMDT;
    }

    if (IntervalleDAjustement < 0)
    {
        IntervalleDAjustement = 0;
    }

    for (int hour = 0; hour <= IntervalleDAjustement; hour++)
    {
        int PremierPdt = hour;
        int DernierPdt = NombreDePasDeTemps - IntervalleDAjustement + hour;
        double Ecart = OPT_CalculerAireMaxPminJour(PremierPdt,
                                                   DernierPdt,
                                                   MUTetMDT,
                                                   NombreDePasDeTemps,
                                                   NbGrpCourbeGuide,
                                                   NbGrpOpt);
        if (Ecart < EcartOpt)
        {
            EcartOpt = Ecart;
            iOpt = hour;
        }
    }

    if (iOpt < 0)
    {
        return false;
    }

    int PremierPdt = iOpt;
    int DernierPdt = NombreDePasDeTemps - IntervalleDAjustement + iOpt;

    OPT_CalculerAireMaxPminJour(PremierPdt,
                                DernierPdt,
                                MUTetMDT,
                                NombreDePasDeTemps,
                                NbGrpCourbeGuide,
                                NbGrpOpt);
    return true;
}

void OPT_CalculerLesPminThermiquesEnFonctionDeMUTetMDT(int NombreDePasDeTemps,
                                                       std::vector<int>& NbGrpCourbeGuide,
                                                       std::vector<int>& NbGrpOpt,
                                                       RESULTATS_HORAIRES& ResultatsHoraires,
                                                       PALIERS_THERMIQUES& PaliersThermiquesDuPays,
                                                       int indexPalier)
{
    const auto palier = static_cast<std::size_t>(indexPalier);
    const std::vector<double>& PminDuPalierThermiquePendantUneHeure
      = PaliersThermiquesDuPays.PminDuPalierThermiquePendantUneHeure;
    const std::vector<double>& TailleUnitaireDUnGroupeDuPalierThermique
      = PaliersThermiquesDuPays.TailleUnitaireDUnGroupeDuPalierThermique;
    const std::vector<int>& minUpDownTime = PaliersThermiquesDuPays.minUpDownTime;

    const std::vector<PRODUCTION_THERMIQUE_OPTIMALE>& ProductionThermiqueOptimale
      = ResultatsHoraires.ProductionThermique;

    PDISP_ET_COUTS_HORAIRES_PAR_PALIER& PuissanceDispoEtCout = PaliersThermiquesDuPays
                                                                 .PuissanceDisponibleEtCout[palier];
    std::vector<double>& PuissanceMinDuPalierThermique = PuissanceDispoEtCout
                                                           .PuissanceMinDuPalierThermique;
    const std::vector<double>& PuissanceDisponibleDuPalierThermique
      = PuissanceDispoEtCout.PuissanceDisponibleDuPalierThermique;

    const double pminDUnGroupe = PminDuPalierThermiquePendantUneHeure[palier];
    if (fabs(pminDUnGroupe) < ZERO_PMIN)
    {
        return;
    }

    OPT_CalculerLaCourbeGuideDuNombreDeGroupes(
      NombreDePasDeTemps,
      [&ProductionThermiqueOptimale, palier](int Pdt)
      {
          return ProductionThermiqueOptimale[static_cast<std::size_t>(Pdt)]
            .ProductionThermiqueDuPalier[palier];
      },
      TailleUnitaireDUnGroupeDuPalierThermique[palier],
      NbGrpCourbeGuide);

    if (!OPT_CalculerLeNombreDeGroupesParBlocsDeMUTetMDT(NombreDePasDeTemps,
                                                         minUpDownTime[palier],
                                                         NbGrpCourbeGuide,
                                                         NbGrpOpt))
    {
        return;
    }

    for (std::size_t Pdt = 0; Pdt < static_cast<std::size_t>(NombreDePasDeTemps); ++Pdt)
    {
        if (pminDUnGroupe * NbGrpOpt[Pdt] > PuissanceMinDuPalierThermique[Pdt])
        {
            PuissanceMinDuPalierThermique[Pdt] = pminDUnGroupe * NbGrpOpt[Pdt];
        }

        if (PuissanceMinDuPalierThermique[Pdt] > PuissanceDisponibleDuPalierThermique[Pdt])
        {
            PuissanceMinDuPalierThermique[Pdt] = PuissanceDisponibleDuPalierThermique[Pdt];
        }
    }
}
