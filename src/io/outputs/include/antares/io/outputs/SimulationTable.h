// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <map>
#include <vector>

#include "antares/io/outputs/storage.h"

#include "SimulationTableEntry.h"

namespace Antares::IO::Outputs
{
class SimulationTable
{
public:
    SimulationTable();
    SimulationTable(SimulationTable&& other) noexcept;
    void addEntry(const SimulationTableEntry& entry) const;
    const std::vector<std::shared_ptr<IColumn>>& columns() const;
    size_t rowCount() const;
    void clear() const;

private:
    void flatten() const;

    // Source of truth while the table is being filled. Writers still consume
    // the column view produced by flatten(). std::map keeps keys sorted.
    mutable std::map<ComponentOutputKey, std::vector<Sample>> entries_;
    mutable size_t rowCount_ = 0;
    mutable bool flattened_ = true;

    mutable ColumnBasedStorage storage_;
    mutable std::shared_ptr<IntegralColumn> block_;
    mutable std::shared_ptr<InternedStringColumn> component_;
    mutable std::shared_ptr<InternedStringColumn> output_;
    mutable std::shared_ptr<OptionalColumn<unsigned int>> absolute_time_index_;
    mutable std::shared_ptr<OptionalColumn<unsigned int>> block_time_index_;
    mutable std::shared_ptr<IntegralColumn> scenario_index_;
    mutable std::shared_ptr<OptionalColumn<double>> value_;
    mutable std::shared_ptr<InternedStringColumn> basis_status_;
};
} // namespace Antares::IO::Outputs
