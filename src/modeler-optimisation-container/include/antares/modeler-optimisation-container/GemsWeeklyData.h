// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <map>
#include <span>
#include <stdexcept>
#include <tuple>
#include <vector>

#include <antares/study/system-model/ComponentValueBinding.h>

namespace Antares::ModelerStudy::SystemModel
{
class Component;
}

namespace Antares::LinearProblem
{
namespace Api
{
class FillContext;
class ILinearProblemData;
} // namespace Api

class OptimEntityContainer;
class ScenarioGroupRepository;

class GemsWeeklyDataError final: public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// Data from one complete solved week. Captured variables own their values; parameter reads use
/// the study data and scenario repository. Both must stay alive and must not be replaced while
/// this object is in use.
class GemsWeeklyData
{
public:
    GemsWeeklyData(const Api::ILinearProblemData* data,
                   const ScenarioGroupRepository& scenarios,
                   const Api::FillContext& context,
                   unsigned expectedTimeSteps);

    void capture(const OptimEntityContainer& entities,
                 const ModelerStudy::SystemModel::Component& component,
                 const ModelerStudy::SystemModel::ComponentValueBinding& binding);

    /// Returns one value per time step, broadcasting time-independent inputs. The view is valid
    /// for the lifetime of this object and the underlying study data.
    [[nodiscard]] std::span<const double> values(
      const ModelerStudy::SystemModel::Component& component,
      const ModelerStudy::SystemModel::ComponentValueBinding& binding) const;

    /// Reads a scalar input at the first time step, without materializing a parameter series.
    [[nodiscard]] double scalar(
      const ModelerStudy::SystemModel::Component& component,
      const ModelerStudy::SystemModel::ComponentValueBinding& binding) const;

    [[nodiscard]] unsigned firstGlobalTimeStep() const;
    [[nodiscard]] unsigned timeSteps() const;

private:
    using Key = std::
      tuple<std::string, std::string, ModelerStudy::SystemModel::ComponentValueSource>;

    const Api::ILinearProblemData* data_;
    const ScenarioGroupRepository& scenarios_;
    unsigned firstGlobalTimeStep_;
    unsigned timeSteps_;
    unsigned year_;
    std::map<Key, std::vector<double>> captured_;
    mutable std::map<Key, std::vector<double>> broadcastParameters_;
};
} // namespace Antares::LinearProblem
