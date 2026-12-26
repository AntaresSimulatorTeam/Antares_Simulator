// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/io/outputs/SimulationTableEntry.h"

#include <utility>

namespace Antares::IO::Outputs
{
ComponentOutputKey::ComponentOutputKey(std::optional<std::string> component, std::string output):
    component_(std::move(component)),
    output_(std::move(output))
{
}

const std::optional<std::string>& ComponentOutputKey::component() const
{
    return component_;
}

const std::string& ComponentOutputKey::output() const
{
    return output_;
}

bool ComponentOutputKey::operator==(const ComponentOutputKey& other) const = default;

std::strong_ordering ComponentOutputKey::operator<=>(const ComponentOutputKey& other) const
  = default;

Sample::Sample(BlockIndex block,
               std::optional<AbsoluteTimeStep> absoluteTimeIndex,
               std::optional<unsigned> blockTimeIndex,
               unsigned scenarioIndex,
               std::optional<double> value,
               std::optional<Antares::LinearProblem::Api::MipBasisStatus> status):
    block_(block),
    absolute_time_index_(absoluteTimeIndex),
    block_time_index_(blockTimeIndex),
    scenario_index_(scenarioIndex),
    value_(value),
    status_(status)
{
}

BlockIndex Sample::block() const
{
    return block_;
}

std::optional<AbsoluteTimeStep> Sample::absoluteTimeIndex() const
{
    return absolute_time_index_;
}

std::optional<unsigned> Sample::blockTimeIndex() const
{
    return block_time_index_;
}

unsigned Sample::scenarioIndex() const
{
    return scenario_index_;
}

std::optional<double> Sample::value() const
{
    return value_;
}

std::optional<Antares::LinearProblem::Api::MipBasisStatus> Sample::status() const
{
    return status_;
}

SimulationTableEntry::SimulationTableEntry(ComponentOutputKey componentOutputKey, Sample sample):
    componentOutputKey_(std::move(componentOutputKey)),
    sample_(std::move(sample))
{
}

const ComponentOutputKey& SimulationTableEntry::componentOutputKey() const
{
    return componentOutputKey_;
}

const Sample& SimulationTableEntry::sample() const
{
    return sample_;
}
} // namespace Antares::IO::Outputs
