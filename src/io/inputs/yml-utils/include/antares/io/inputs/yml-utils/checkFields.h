// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <string>
#include <vector>

#include "yaml-cpp/yaml.h"

namespace Antares::IO::Inputs::YmlUtils
{

/// Accepted YAML shape of a field that has children.
enum class Shape
{
    Sequence,
    Map
};

struct ExpectedField
{
    std::string name;
    bool required = false;
    std::vector<ExpectedField> children = {};
    Shape shape = Shape::Sequence;
    bool allowNull = false;
};

// Takes a YAML content and checks its conformity to expectations.
// - node : is the YAML content to check
// - expectedRoot : is the expected structure the YAML content should have to be valid
// - path : used in error messages to locate a possible error in the YAML content.
void checkFields(const YAML::Node& node,
                 const ExpectedField& expectedField,
                 const std::string& path = "");

} // namespace Antares::IO::Inputs::YmlUtils
