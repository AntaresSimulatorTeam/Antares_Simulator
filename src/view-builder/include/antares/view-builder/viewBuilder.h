// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <unordered_set>
#include <yaml-cpp/yaml.h>

#include <antares/study/study.h>

namespace Antares::ViewBuilder
{

enum class ViewType
{
    AREA,
    LINK,
    THERMAL,
    STORAGE,
    RENEWABLE,
};

void exportSystemForView(const Data::Study& study, Solver::IResultWriter* resultWriter);
/**
 * \brief Check that no component shares its id with one of its properties.
 *
 * \param study the study whose output folder holds views/input/system-for-views.yml
 * \throws InputError if a component and one of its properties have the same id
 */
void checkSystemContent(const Data::Study& study);
void exportViewConfig(const Data::Study& study, Solver::IResultWriter* resultWriter, ViewType type);

YAML::Node generateSystemForView(const Antares::Data::Study& study);
YAML::Node generateSystemLegacyComponents(const Antares::Data::Study& study);
YAML::Node generateAreaViewConfig(const Data::Study& study);
YAML::Node generateViewConfig(const Data::Study& study, ViewType type);

} // namespace Antares::ViewBuilder
