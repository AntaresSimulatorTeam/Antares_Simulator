// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <compare>
#include <optional>
#include <string>

#include "antares/optimisation/linear-problem-api/hasStatus.h"

namespace Antares::IO::Outputs
{
using BlockIndex = unsigned;       // 0-based index of an optimised block
using AbsoluteTimeStep = unsigned; // time step counted from the start of the year
using LocalTimeStep = unsigned;    // time step within the block being filled

class ComponentOutputKey final
{
public:
    ComponentOutputKey(std::optional<std::string> component, std::string output);

    [[nodiscard]] const std::optional<std::string>& component() const;
    [[nodiscard]] const std::string& output() const;

    bool operator==(const ComponentOutputKey& other) const;
    std::strong_ordering operator<=>(const ComponentOutputKey& other) const;

private:
    std::optional<std::string> component_;
    std::string output_;
};

class Sample final
{
public:
    Sample(BlockIndex block,
           std::optional<AbsoluteTimeStep> absoluteTimeIndex,
           std::optional<unsigned> blockTimeIndex,
           unsigned scenarioIndex,
           std::optional<double> value,
           std::optional<Antares::LinearProblem::Api::MipBasisStatus> status);

    [[nodiscard]] BlockIndex block() const;
    [[nodiscard]] std::optional<AbsoluteTimeStep> absoluteTimeIndex() const;
    [[nodiscard]] std::optional<unsigned> blockTimeIndex() const;
    [[nodiscard]] unsigned scenarioIndex() const;
    [[nodiscard]] std::optional<double> value() const;
    [[nodiscard]] std::optional<Antares::LinearProblem::Api::MipBasisStatus> status() const;

private:
    BlockIndex block_ = 0;
    std::optional<AbsoluteTimeStep> absolute_time_index_;
    std::optional<unsigned> block_time_index_;
    unsigned scenario_index_ = 0;
    std::optional<double> value_;
    std::optional<Antares::LinearProblem::Api::MipBasisStatus> status_;
};

class SimulationTableEntry final
{
public:
    SimulationTableEntry(ComponentOutputKey componentOutputKey, Sample sample);

    [[nodiscard]] const ComponentOutputKey& componentOutputKey() const;
    [[nodiscard]] const Sample& sample() const;

private:
    ComponentOutputKey componentOutputKey_;
    Sample sample_;
};
} // namespace Antares::IO::Outputs
