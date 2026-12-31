// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <string_view>

#include <antares/io/inputs/yml-model/Library.h>
#include <antares/study/system-model/ComponentValueBinding.h>

namespace Antares::ModelerStudy::SystemModel
{
class Component;
}

namespace Antares::Solver::LoadFiles
{
[[nodiscard]] ModelerStudy::SystemModel::ComponentValueSource convertComponentValueSource(
  const std::string& type,
  const std::string& errorPrefix);

void checkComponentValueBinding(const IO::Inputs::YmlModel::Model& model,
                                const ModelerStudy::SystemModel::ComponentValueBinding& binding,
                                ModelerStudy::SystemModel::ExpectedTimeDependency expected,
                                const std::string& prefix);

void checkComponentParameterBinding(const ModelerStudy::SystemModel::Component& component,
                                    const ModelerStudy::SystemModel::ComponentValueBinding& binding,
                                    ModelerStudy::SystemModel::ExpectedTimeDependency expected,
                                    std::string_view role);
} // namespace Antares::Solver::LoadFiles
