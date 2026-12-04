// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/solver/simulation/remix-storage/shave-peaks-by-remix-storage-gen.h"

#include <set>
#include <sstream>
#include <stdexcept>
#include <vector>

#include "antares/solver/simulation/remix-storage/remix-utils.h"
#include "antares/solver/simulation/remix-storage/shave-peaks-by-remix-help.h"
#include "antares/utils/vector-utils.h"

using namespace Antares::Utils;

constexpr unsigned maxNbLoops = 1000;
const std::string shave_peak_remix_storage_error_msg_start = "Remix storage input : ";

namespace Antares::Solver::Simulation
{

void collectRemixDebugInfo(const ListStorageForRemix& storagesForRemix, std::stringstream& stream)
{
    for (auto& storage: storagesForRemix)
    {
        unsigned hour = 0;
        for (auto& withdrawal: storage->withdrawal())
        {
            stream << storage->name() << " " << hour << " " << withdrawal << std::endl;
            hour++;
        }
    }
}

void checkInput(const std::vector<double>& Load,
                const std::vector<double>& UnsupE,
                const std::vector<double>& Spillage,
                const ListStorageForRemix& storagesForRemix)
{
    // Arrays sizes must be identical
    std::vector<size_t> sizes = {Load.size(), UnsupE.size(), Spillage.size()};
    std::ranges::transform(storagesForRemix,
                           std::back_inserter(sizes),
                           [&](auto& s) { return s->initWithdrawal().size(); });

    if (!std::ranges::all_of(sizes, [&sizes](const size_t s) { return s == sizes.front(); }))
    {
        throw std::invalid_argument(shave_peak_remix_storage_error_msg_start
                                    + "arrays of different sizes");
    }

    if (!Load.size())
    {
        throw std::invalid_argument(shave_peak_remix_storage_error_msg_start
                                    + "all arrays of sizes 0");
    }
}

void shavePeaksByRemixingStorageGen(const std::vector<double>& Load,
                                    std::vector<double>& UnsupE,
                                    const std::vector<double>& Spillage,
                                    ListStorageForRemix listStorage,
                                    RemixObjective objective)
{
    const std::vector<double> UnsupEinit = UnsupE;
    std::vector<double> TotalGen = Load - UnsupEinit;

    const std::set<unsigned> validHours = ValidHours(Spillage);

    unsigned nbLoops = 0;
    CyclicIterator<std::shared_ptr<IStorageForRemix>> cyclic_it(listStorage);
    while (!listStorage.empty() && nbLoops != maxNbLoops)
    {
        if (nbLoops++ == maxNbLoops)
        {
            throw std::runtime_error("storage remix > max nb of iterations was reached");
        }

        // Filter a copy so that one storage's filter does not restrict the others
        std::set<unsigned> storageValidHours(validHours);
        updateValidHours(storageValidHours, **cyclic_it, UnsupEinit);
        auto exchange = searchForExhange(storageValidHours,
                                         TotalGen,
                                         UnsupE,
                                         **cyclic_it,
                                         objective);

        if (!exchange.isPossible())
        {
            delete_current(cyclic_it);
        }
        else
        {
            update(exchange, **cyclic_it, UnsupE, TotalGen);
            cyclic_it++;
        }
    }
}

} // End namespace Antares::Solver::Simulation
