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

/// Validates the root against expectedRoot's shape and children, without treating its name as a
/// YAML key. Its name is used as the diagnostic path unless an explicit path is provided.
/// Throws InputError containing unknown fields, missing fields, null required IDs, duplicated
/// fields, and invalid shapes.
/// Fields with children must have the declared shape; sequences contain maps. Optional null
/// sequences are treated as absent. Optional maps may also permit null using allowNull.
/// Shapes of fields without children are not validated. Value conversion is left to the decoders,
/// so malformed values cannot hide field errors elsewhere in the document.
/// The diagnostic path is explicit; validation does not modify the document or its YAML tags.
void checkFields(const YAML::Node& node,
                 const ExpectedField& expectedRoot,
                 const std::string& path = "");

} // namespace Antares::IO::Inputs::YmlUtils
