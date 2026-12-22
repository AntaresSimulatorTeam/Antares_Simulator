// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/solver/simulation/remix-storage/shave-peaks-by-remix-help.h"

#include <algorithm> // For std::ranges::min_element(...)
#include <ranges>

namespace vws = std::views;

constexpr double eps = 1e-3;

namespace Antares::Solver::Simulation
{

bool Exchange::isPossible() const
{
    return amount > eps && hourOfMinGen.has_value() && hourOfMaxGen.has_value();
}

std::set<unsigned> ValidHours(const std::vector<double>& Spillage)
{
    auto isValidHour = [&](int h) { return std::abs(Spillage[h]) < eps; };

    auto allHours = vws::iota(0, (int)Spillage.size());
    auto validHours = allHours | vws::filter(isValidHour);

    return {validHours.begin(), validHours.end()};
}

void updateValidHours(std::set<unsigned>& validHours,
                      const IStorageForRemix& storage,
                      const std::vector<double>& UnsupEinit)
{
    auto isInactive = [&](unsigned h)
    {
        const double storageFlow = storage.initWithdrawal()[h] + storage.initInjection()[h];
        return storageFlow + UnsupEinit[h] <= eps;
    };
    std::erase_if(validHours, isInactive);
}

double computeExchange(const unsigned hourOfMinGen,
                       const unsigned hourOfMaxGen,
                       const double maxVariationGen,
                       const IStorageForRemix& storage)
{
    double maxExchangeFromStorage = storage.maxExchange(hourOfMaxGen, hourOfMinGen);
    return std::max(std::min(maxExchangeFromStorage, maxVariationGen / 2.), 0.);
}

Exchange searchForExhange(const std::set<unsigned>& validHours,
                          const std::vector<double>& TotalGen,
                          const std::vector<double>& UnsupE,
                          const IStorageForRemix& storage)
{
    auto totalGenProjection = [&](int h) { return TotalGen[h]; };

    // Sorted once; stable so that the earliest hour comes first among equal values
    std::vector<unsigned> ascending(validHours.begin(), validHours.end());
    std::vector<unsigned> descending(ascending);
    std::ranges::stable_sort(ascending, std::ranges::less{}, totalGenProjection);
    std::ranges::stable_sort(descending, std::ranges::greater{}, totalGenProjection);

    for (const unsigned hourOfMinGen: ascending)
    {
        if (UnsupE[hourOfMinGen] <= eps)
        {
            continue;
        }

        const double totalGenMin = TotalGen[hourOfMinGen];
        for (const unsigned hourOfMaxGen: descending)
        {
            if (TotalGen[hourOfMaxGen] < totalGenMin + eps)
            {
                break;
            }

            const double maxVariationGen = TotalGen[hourOfMaxGen] - totalGenMin;
            const auto exchange = computeExchange(hourOfMinGen,
                                                  hourOfMaxGen,
                                                  maxVariationGen,
                                                  storage);
            if (exchange > eps)
            {
                return {hourOfMinGen, hourOfMaxGen, exchange};
            }
        }
    }
    return {};
}

void update(const Exchange& exchange,
            IStorageForRemix& storage,
            std::vector<double>& UnsupE,
            std::vector<double>& TotalGen)
{
    double amount = exchange.amount;
    unsigned hourOfMinGen = exchange.hourOfMinGen.value();
    unsigned hourOfMaxGen = exchange.hourOfMaxGen.value();

    storage.applyExchange(hourOfMaxGen, hourOfMinGen, amount);

    UnsupE[hourOfMaxGen] += amount;
    UnsupE[hourOfMinGen] -= amount;

    TotalGen[hourOfMaxGen] -= amount;
    TotalGen[hourOfMinGen] += amount;
}

} // namespace Antares::Solver::Simulation
