// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/io/outputs/SimulationTable.h"

#include "antares/io/outputs/SimulationTableEntry.h"
#include "antares/optimisation/linear-problem-api/hasStatus.h"

namespace Antares::IO::Outputs
{
SimulationTable::SimulationTable()
{
    block_ = storage_.addIntegralColumn("block");
    component_ = storage_.addInternedStringColumn("component");
    output_ = storage_.addInternedStringColumn("output");
    absolute_time_index_ = storage_.addOptionalColumn<unsigned int>("absolute_time_index");
    block_time_index_ = storage_.addOptionalColumn<unsigned int>("block_time_index");
    scenario_index_ = storage_.addIntegralColumn("scenario_index");
    value_ = storage_.addOptionalColumn<double>("value");
    basis_status_ = storage_.addInternedStringColumn("basis_status");
}

SimulationTable::SimulationTable(SimulationTable&& other) noexcept = default;

void SimulationTable::addEntry(const SimulationTableEntry& entry) const
{
    entries_[entry.componentOutputKey()].push_back(entry.sample());
    ++rowCount_;
    flattened_ = false;
}

void SimulationTable::flatten() const
{
    storage_.clear();

    for (const auto& [key, samples]: entries_)
    {
        for (const auto& sample: samples)
        {
            block_->add(sample.block());
            component_->add(key.component());
            output_->add(key.output());
            absolute_time_index_->add(sample.absoluteTimeIndex());
            block_time_index_->add(sample.blockTimeIndex());
            scenario_index_->add(sample.scenarioIndex());
            value_->add(sample.value());
            basis_status_->add(sample.status().has_value()
                                 ? std::make_optional(StatusToString(sample.status()))
                                 : std::nullopt);
        }
    }
    flattened_ = true;
}

const std::vector<std::shared_ptr<IColumn>>& SimulationTable::columns() const
{
    if (!flattened_)
    {
        flatten();
    }
    return storage_.columns();
}

size_t SimulationTable::rowCount() const
{
    return rowCount_;
}

void SimulationTable::clear() const
{
    entries_.clear();
    rowCount_ = 0;
    storage_.clear();
    flattened_ = true;
}
} // namespace Antares::IO::Outputs
