// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include <algorithm>
#include <iterator>
#include <string>
#include <unit_test_utils.h>
#include <vector>

#include <boost/test/unit_test.hpp>

#include <antares/io/inputs/InputError.h>
#include <antares/io/inputs/yml-model/decoders.h>
#include <antares/io/inputs/yml-model/parser.h>
#include <antares/io/inputs/yml-optim-config/parser.h>
#include <antares/io/inputs/yml-system/parser.h>
#include <antares/io/inputs/yml-utils/YmlTreeDisplayer.h>
#include <antares/io/inputs/yml-utils/checkFields.h>

using namespace Antares::IO::Inputs;
using namespace Antares::IO::Inputs::YmlUtils;
using Antares::UnitTests::CaptureAntaresLogs;

BOOST_AUTO_TEST_SUITE(FieldValidation)

std::vector<std::string> prepend(const std::string& prefix, const std::vector<std::string>& values)
{
    std::vector<std::string> result;
    std::ranges::transform(values,
                           std::back_inserter(result),
                           [&](const auto& value) { return prefix + value; });
    return result;
}

BOOST_AUTO_TEST_CASE(library_requires_mapping_root_and_section)
{
    const std::vector<std::string> values = {"", "null", "scalar", "[]", "[{id: lib}]"};
    const auto libraries = prepend("library: ", values);
    for (const auto& library: libraries)
    {
        BOOST_CHECK_EXCEPTION(YmlModel::Parser{}.parse(library),
                              InputError,
                              containsMessage("expected a YAML mapping in 'library'"));
    }
}

BOOST_AUTO_TEST_CASE(parsers_require_mapping_roots)
{
    const auto contents = prepend("", {"", "null", "scalar", "[]", "[{}]"});
    for (const auto& content: contents)
    {
        BOOST_CHECK_EXCEPTION(YmlModel::Parser{}.parse(content),
                              InputError,
                              containsMessage("expected a YAML mapping in ''"));
        BOOST_CHECK_EXCEPTION(YmlSystem::Parser{}.parse(content, "system-path"),
                              InputError,
                              containsMessage("expected a YAML mapping in 'system-path'"));
        BOOST_CHECK_EXCEPTION(YmlOptimConfig::Parser{}.parse(content),
                              InputError,
                              containsMessage("expected a YAML mapping in 'optim-config'"));
    }

    BOOST_CHECK_NO_THROW(YmlModel::Parser{}.parse("library: {id: lib}"));
    BOOST_CHECK_NO_THROW(YmlSystem::Parser{}.parse("system: {}", ""));
    BOOST_CHECK_NO_THROW(YmlOptimConfig::Parser{}.parse("{}"));
}

BOOST_AUTO_TEST_CASE(in_yaml_model__area_connection_should_be_maps___if_null_then_throw)
{
    const auto library = R"(
        library:
            id: "lib_id"
            description: "lib_description"
            port-types:
                - id: capacity_port
                  fields:
                      - id: capacity
                  area-connection: null
            models: []
    )";

    YmlModel::Parser parser;
    BOOST_CHECK_EXCEPTION(parser.parse(library),
                          InputError,
                          containsMessage("expected a YAML mapping in "
                                          "'library/port-types/capacity_port/area-connection'"));
}

BOOST_AUTO_TEST_CASE(port_type_connections_require_mappings)
{
    for (const auto* field:
         {"area-connection", "thermal-capacity-connection", "link-capacity-connection"})
    {
        const auto prefix = std::string("library:\n"
                                        "  id: lib\n"
                                        "  port-types:\n"
                                        "    - id: p\n"
                                        "      ")
                            + field + ": ";
        for (const auto& content: prepend(prefix, {"null", "scalar", "[]", "[{}]"}))
        {
            BOOST_CHECK_EXCEPTION(YmlModel::Parser{}.parse(content),
                                  InputError,
                                  containsMessage(
                                    std::string("expected a YAML mapping in 'library/port-types/p/")
                                    + field + "'"));
        }
    }
}

BOOST_AUTO_TEST_CASE(link_components_require_mappings)
{
    const auto prefix = "system:\n"
                        "  link-capacity-connections:\n"
                        "    - component: c\n"
                        "      port: p\n"
                        "      link-component: ";
    for (const auto& content: prepend(prefix, {"null", "scalar", "[]", "[{}]"}))
    {
        BOOST_CHECK_EXCEPTION(YmlSystem::Parser{}.parse(content, ""),
                              InputError,
                              containsMessage(
                                "expected a YAML mapping in 'system/link-capacity-connections/[0]/"
                                "link-component'"));
    }
}

BOOST_AUTO_TEST_CASE(model_sequence_entries_require_mappings)
{
    for (const auto* field: {"parameters",
                             "variables",
                             "ports",
                             "port-field-definitions",
                             "constraints",
                             "binding-constraints",
                             "objective-contributions",
                             "extra-outputs"})
    {
        const auto prefix = std::string("library:\n"
                                        "  id: lib\n"
                                        "  models:\n"
                                        "    - id: m\n"
                                        "      ")
                            + field + ": [";
        for (const auto& contentWithClosingBracket: prepend(prefix, {"null", "scalar", "[]"}))
        {
            const auto content = contentWithClosingBracket + "]";
            BOOST_CHECK_EXCEPTION(YmlModel::Parser{}.parse(content),
                                  InputError,
                                  containsMessage(
                                    std::string("expected a YAML mapping in 'library/models/m/")
                                    + field + "/[0]'"));
        }
    }
}

BOOST_AUTO_TEST_CASE(mapping_errors_are_collected_before_value_conversion)
{
    const auto content = R"(
library:
  id: lib
  port-types:
    - scalar
    - id: p
      fields: [null]
      area-connection: scalar
      thermal-capacity-connection: []
  models:
    - null
    - id: m
      variables:
        - id: v
          variable-type: invalid
      ports:
        - id: missing_type
)";
    BOOST_CHECK_EXCEPTION(
      YmlModel::Parser{}.parse(content),
      InputError,
      [](const InputError& e)
      {
          const std::string message = e.what();
          for (const auto* path: {"library/port-types/[0]",
                                  "library/port-types/p/fields/[0]",
                                  "library/port-types/p/area-connection",
                                  "library/port-types/p/thermal-capacity-connection",
                                  "library/models/[0]"})
          {
              BOOST_CHECK(message.find(std::string("expected a YAML mapping in '") + path + "'")
                          != std::string::npos);
          }
          BOOST_CHECK(message.find("Missing field: type") != std::string::npos);
          BOOST_CHECK(message.find("Unknown variable-type") == std::string::npos);
          return true;
      });
}

BOOST_AUTO_TEST_CASE(null_optional_model_collections_remain_valid)
{
    const auto library = YmlModel::Parser{}.parse(R"(
library:
  id: lib
  port-types:
    - id: p
      fields: null
  models:
    - id: m
      parameters: null
      variables: null
      ports: null
      port-field-definitions: null
      constraints: null
      binding-constraints: null
      objective-contributions: null
      extra-outputs: null
)");
    BOOST_REQUIRE_EQUAL(library.port_types.size(), 1);
    BOOST_CHECK(library.port_types[0].fields.empty());
    BOOST_REQUIRE_EQUAL(library.models.size(), 1);
    const auto& model = library.models[0];
    BOOST_CHECK(model.parameters.empty());
    BOOST_CHECK(model.variables.empty());
    BOOST_CHECK(model.ports.empty());
    BOOST_CHECK(model.port_field_definitions.empty());
    BOOST_CHECK(model.constraints.empty());
    BOOST_CHECK(model.binding_constraints.empty());
    BOOST_CHECK(model.objectives.empty());
    BOOST_CHECK(model.extra_outputs.empty());

    const auto emptyLibrary = YmlModel::Parser{}.parse(
      "library: {id: lib, port-types: null, models: null}");
    BOOST_CHECK(emptyLibrary.port_types.empty());
    BOOST_CHECK(emptyLibrary.models.empty());
}

BOOST_AUTO_TEST_CASE(documented_gems_metadata_is_accepted_and_ignored)
{
    const auto library = YmlModel::Parser{}.parse(R"(
library:
  id: lib
  version: "1.2.3"
  taxonomy: my-taxonomy
  models:
    - id: m
      taxonomy-category: some-category
      properties:
        - id: prop1
        - id: prop2
)");
    BOOST_CHECK_EQUAL(library.id, "lib");
    BOOST_REQUIRE_EQUAL(library.models.size(), 1);
    BOOST_CHECK_EQUAL(library.models[0].id, "m");
}

BOOST_AUTO_TEST_CASE(model_properties_require_an_id)
{
    BOOST_CHECK_EXCEPTION(YmlModel::Parser{}.parse(R"(
library:
  id: lib
  models:
    - id: m
      properties:
        - name: prop1
)"),
                          InputError,
                          containsMessage("Missing field: id"));
}

BOOST_AUTO_TEST_CASE(library_collects_errors_in_nested_and_sibling_nodes)
{
    const auto content = R"(
library:
  port-types:
    - id: p
      fields:
        - unexpected: value
      area-connection:
        price: p
  models:
    - id: m
      ports:
        - id: missing_type
      constraints:
        - id: missing_expression
)";
    CaptureAntaresLogs logs;
    BOOST_CHECK_EXCEPTION(
      YmlModel::Parser{}.parse(content),
      InputError,
      [](const InputError& e)
      {
          const std::string message = e.what();
          BOOST_CHECK(message.find("Missing field: id") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: injection-to-balance") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: spillage-bound") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: unsupplied-energy-bound") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: type") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: expression") != std::string::npos);
          BOOST_CHECK(message.find("Unrecognised field: unexpected") != std::string::npos);
          BOOST_CHECK(message.find("|__ [0]") != std::string::npos);
          BOOST_CHECK(message.find("|__ missing_type") != std::string::npos);
          return true;
      });
    BOOST_CHECK(logs.getWarnings().empty());
}

BOOST_AUTO_TEST_CASE(system_field_errors_are_reported_before_value_conversions)
{
    const auto content = R"(
system:
  components:
    - id: malformed_value
      model: lib.model
      parameters:
        - id: p
          value: [1, 2]
    - id: missing_model
      parameters:
        - id: missing_value
    - model: lib.model
  connections:
    - component1: c
)";
    BOOST_CHECK_EXCEPTION(
      YmlSystem::Parser{}.parse(content, ""),
      InputError,
      [](const InputError& e)
      {
          const std::string message = e.what();
          BOOST_CHECK(message.find("Missing field: model") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: value") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: id") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: component2") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: port1") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: port2") != std::string::npos);
          return true;
      });
}

BOOST_AUTO_TEST_CASE(required_ids_cannot_be_null)
{
    const auto content = R"(
system:
  components:
    - id: null
      model: lib.model
)";
    BOOST_CHECK_EXCEPTION(YmlSystem::Parser{}.parse(content, ""),
                          InputError,
                          [](const InputError& e)
                          {
                              const std::string message = e.what();
                              BOOST_CHECK(message.find("Invalid null value for required field: id")
                                          != std::string::npos);
                              BOOST_CHECK(message.find("|__ [0]") != std::string::npos);
                              return true;
                          });
}

BOOST_AUTO_TEST_CASE(optim_config_collects_errors_before_resolution_mode_conversion)
{
    const auto content = R"(
resolution-mode: [invalid]
models:
  - model-decomposition:
      variables:
        - id: missing_location
      constraints:
        - location: master
    out-of-bounds-processing:
      constraints:
        - mode: drop
)";
    BOOST_CHECK_EXCEPTION(
      YmlOptimConfig::Parser{}.parse(content),
      InputError,
      [](const InputError& e)
      {
          const std::string message = e.what();
          BOOST_CHECK(message.find("Missing field: id") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: location") != std::string::npos);
          BOOST_CHECK(message.find("|__ model-decomposition") != std::string::npos);
          BOOST_CHECK(message.find("|__ out-of-bounds-processing") != std::string::npos);
          return true;
      });
}

BOOST_AUTO_TEST_CASE(optim_config_collects_missing_model_decomposition_with_sibling_errors)
{
    const auto content = R"(
models:
  - id: first
  - model-decomposition:
      variables: []
      constraints: []
      objective-contributions: []
)";
    BOOST_CHECK_EXCEPTION(YmlOptimConfig::Parser{}.parse(content),
                          InputError,
                          [](const InputError& e)
                          {
                              const std::string message = e.what();
                              BOOST_CHECK(message.find("Missing field: model-decomposition")
                                          != std::string::npos);
                              BOOST_CHECK(message.find("Missing field: id") != std::string::npos);
                              return true;
                          });
}

BOOST_AUTO_TEST_CASE(duplicated_sections_are_all_validated)
{
    const auto content = R"(
system:
  components:
    - id: first
  components:
    - model: lib.model
)";
    BOOST_CHECK_EXCEPTION(YmlSystem::Parser{}.parse(content, ""),
                          InputError,
                          [](const InputError& e)
                          {
                              const std::string message = e.what();
                              BOOST_CHECK(message.find("Duplicated field: components")
                                          != std::string::npos);
                              BOOST_CHECK(message.find("Missing field: model")
                                          != std::string::npos);
                              BOOST_CHECK(message.find("Missing field: id") != std::string::npos);
                              return true;
                          });
}

BOOST_AUTO_TEST_CASE(unknown_fields_are_rejected)
{
    const auto content = R"(
library:
  id: lib
  models:
    - id: m
      variables:
        - id: p
          lower-bound: 3
          lower_bound: 7
      extra-output: ignored
unexpected-root-key: ignored
)";
    CaptureAntaresLogs logs;
    BOOST_CHECK_EXCEPTION(
      YmlModel::Parser{}.parse(content),
      InputError,
      [](const InputError& e)
      {
          const std::string message = e.what();
          BOOST_CHECK(message.find("Unrecognised field: lower_bound") != std::string::npos);
          BOOST_CHECK(message.find("Unrecognised field: extra-output") != std::string::npos);
          BOOST_CHECK(message.find("Unrecognised field: unexpected-root-key") != std::string::npos);
          BOOST_CHECK(message.find("|__X lower_bound at line 9") != std::string::npos);
          return true;
      });
    BOOST_CHECK(logs.getWarnings().empty());
}

BOOST_AUTO_TEST_CASE(library_gvb_metadata_fields_do_not_change_parsed_library)
{
    const auto library_without_gvb_metadata = R"(
library:
  id: lib
  description: description
  models:
    - id: model
 )";
    const auto library_with_gvb_metadata = R"(
library:
  id: lib
  description: description
  version: 1.0.0
  taxonomy: taxonomy
  models:
    - id: model
      properties:
        - id: carrier
      taxonomy-category: production
)";
    CaptureAntaresLogs logs;
    const auto parsed_library_without_gvb_metadata = YmlModel::Parser{}.parse(
      library_without_gvb_metadata);
    const auto parsed_library_with_gvb_metadata = YmlModel::Parser{}.parse(
      library_with_gvb_metadata);

    BOOST_CHECK_EQUAL(parsed_library_with_gvb_metadata.id, parsed_library_without_gvb_metadata.id);
    BOOST_CHECK_EQUAL(parsed_library_with_gvb_metadata.description,
                      parsed_library_without_gvb_metadata.description);
    BOOST_CHECK_EQUAL(parsed_library_with_gvb_metadata.port_types.size(),
                      parsed_library_without_gvb_metadata.port_types.size());
    BOOST_REQUIRE_EQUAL(parsed_library_with_gvb_metadata.models.size(),
                        parsed_library_without_gvb_metadata.models.size());
    BOOST_CHECK_EQUAL(parsed_library_with_gvb_metadata.models.front().id,
                      parsed_library_without_gvb_metadata.models.front().id);
    BOOST_CHECK(logs.getWarnings().empty());
}

BOOST_AUTO_TEST_CASE(misplaced_scenario_group_is_rejected)
{
    const auto content = R"(
system:
  components:
    - id: c
      model: lib.model
      scenario-group: correct
      parameters:
        - id: p
          value: data
          scenario-group: misplaced
)";
    CaptureAntaresLogs logs;
    BOOST_CHECK_EXCEPTION(YmlSystem::Parser{}.parse(content, ""),
                          InputError,
                          containsMessage("Unrecognised field: scenario-group"));
    BOOST_CHECK(logs.getWarnings().empty());
}

BOOST_AUTO_TEST_CASE(omitted_out_of_bounds_mode_defaults_to_cyclic)
{
    const auto content = R"(
models:
  - id: lib.model
    model-decomposition: {}
    out-of-bounds-processing:
      constraints:
        - id: balance
)";
    CaptureAntaresLogs logs;
    const auto config = YmlOptimConfig::Parser{}.parse(content);
    BOOST_REQUIRE_EQUAL(config.models.size(), 1);
    BOOST_REQUIRE_EQUAL(config.models[0].constraints_out_of_bounds_processing.size(), 1);
    BOOST_CHECK_EQUAL(config.models[0].constraints_out_of_bounds_processing[0].mode, "cyclic");
    BOOST_CHECK(logs.getWarnings().empty());
}

BOOST_AUTO_TEST_CASE(validation_state_does_not_leak_between_parses)
{
    YmlSystem::Parser parser;
    BOOST_CHECK_THROW(parser.parse("system: {components: [{id: c}]}", ""), InputError);
    const auto system = parser.parse("system: {id: valid}", "");
    BOOST_CHECK_EQUAL(system.id, "valid");
    BOOST_CHECK(system.components.empty());
}

BOOST_AUTO_TEST_CASE(complex_keys_do_not_hide_other_field_errors)
{
    const auto node = YAML::Load(R"(
? [invalid, key]
: ignored
children:
  - {}
)");

    BOOST_CHECK_EXCEPTION(
      (checkFields(node,
                   {"", true, {{"id", true}, {"children", false, {{"value", true}}}}, Shape::Map})),
      InputError,
      [](const InputError& e)
      {
          const std::string message = e.what();
          BOOST_CHECK(message.find("expected a scalar field name") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: id") != std::string::npos);
          BOOST_CHECK(message.find("Missing field: value") != std::string::npos);
          return true;
      });
}

BOOST_AUTO_TEST_CASE(non_scalar_ids_do_not_hide_sibling_field_errors)
{
    const auto content = R"(
library:
  id: [invalid]
  models:
    - id: [invalid]
      variables:
        - lower-bound: 0
    - id: m
      ports:
        - id: p
)";
    BOOST_CHECK_EXCEPTION(YmlModel::Parser{}.parse(content),
                          InputError,
                          [](const InputError& e)
                          {
                              const std::string message = e.what();
                              BOOST_CHECK(message.find("Missing field: id") != std::string::npos);
                              BOOST_CHECK(message.find("Missing field: type") != std::string::npos);
                              return true;
                          });
}

BOOST_AUTO_TEST_CASE(validation_preserves_document_tags_on_failure)
{
    auto node = YAML::Load(R"(
children:
  - id: child
    unexpected: ignored
)");
    node.SetTag("original-root");
    node["children"].SetTag("original-sequence");
    node["children"][0].SetTag("original-child");
    const auto before = YAML::Dump(node);
    CaptureAntaresLogs logs;
    BOOST_CHECK_EXCEPTION(
      (checkFields(node,
                   {"", true, {{"children", false, {{"id", true}}}}, Shape::Map},
                   "explicit-path")),
      InputError,
      [](const InputError& e)
      {
          const std::string message = e.what();
          BOOST_CHECK(message.find("Unrecognised field: unexpected") != std::string::npos);
          BOOST_CHECK(message.find("explicit-path") != std::string::npos);
          BOOST_CHECK(message.find("original-root") == std::string::npos);
          return true;
      });
    BOOST_CHECK_EQUAL(YAML::Dump(node), before);
    BOOST_CHECK(logs.getWarnings().empty());
    BOOST_CHECK_THROW(
      (checkFields(node,
                   {"", true, {{"children", false, {{"id", true}, {"value", true}}}}, Shape::Map})),
      InputError);
    BOOST_CHECK_EQUAL(YAML::Dump(node), before);
}

BOOST_AUTO_TEST_CASE(mixed_findings_are_reported_as_errors)
{
    const auto node = YAML::Load("id: first\nid: second\nunexpected: ignored\n");
    CaptureAntaresLogs logs;
    BOOST_CHECK_EXCEPTION(
      (checkFields(node, {"", true, {{"id", true}, {"value", true}}, Shape::Map}, "root")),
      InputError,
      [](const InputError& e)
      {
          const std::string message = e.what();
          BOOST_CHECK(message.find("Missing field: value") != std::string::npos);
          BOOST_CHECK(message.find("Duplicated field: id") != std::string::npos);
          BOOST_CHECK(message.find("Unrecognised field: unexpected") != std::string::npos);
          return true;
      });
    BOOST_CHECK(logs.getWarnings().empty());
}

BOOST_AUTO_TEST_CASE(null_model_ids_are_rejected_without_tag_context)
{
    auto node = YAML::Load("id: null");
    node.SetTag("unrelated-tag");
    std::vector<ExpectedField> expectedFields{{"id", true}};
    BOOST_CHECK_EXCEPTION(checkFields(node, {"", true, expectedFields, Shape::Map}, "model"),
                          InputError,
                          [](const InputError& e)
                          {
                              const std::string message = e.what();
                              BOOST_CHECK(message.find("Invalid null value for required field: id")
                                          != std::string::npos);
                              BOOST_CHECK(message.find("unrelated-tag") == std::string::npos);
                              return true;
                          });
}

BOOST_AUTO_TEST_CASE(nested_unknown_field_error_matches_complete_tree)
{
    const auto node = YAML::Load("children:\n"
                                 "  - id: generator\n"
                                 "    typo: ignored\n");
    CaptureAntaresLogs logs;
    BOOST_CHECK_EXCEPTION(checkFields(node,
                                      {"", true, {{"children", false, {{"id", true}}}}, Shape::Map},
                                      "library"),
                          InputError,
                          [](const InputError& e)
                          {
                              BOOST_CHECK_EQUAL(e.what(),
                                                "Line 2 column 5\n"
                                                "YAML field validation:\n"
                                                "- Unrecognised field: typo\n"
                                                "\n"
                                                "library\n"
                                                "|__ children\n"
                                                "    |__ generator\n"
                                                "        |__X typo at line 3\n"
                                                "\n");
                              return true;
                          });
    BOOST_CHECK(logs.getWarnings().empty());
}

BOOST_AUTO_TEST_CASE(missing_and_duplicated_fields_match_complete_tree)
{
    const auto node = YAML::Load("children:\n"
                                 "  - id: generator\n"
                                 "    id: duplicate\n");
    BOOST_CHECK_EXCEPTION(
      (checkFields(node,
                   {"",
                    true,
                    {{"children", false, {{"id", true}, {"value", true}, {"model", true}}}},
                    Shape::Map},
                   "library")),
      InputError,
      [](const InputError& e)
      {
          BOOST_CHECK_EQUAL(e.what(),
                            "Line 2 column 5\n"
                            "YAML field validation:\n"
                            "- Missing field: model\n"
                            "- Missing field: value\n"
                            "- Duplicated field: id\n"
                            "\n"
                            "library\n"
                            "|__ children\n"
                            "    |__ generator\n"
                            "        |__X id at line 2\n"
                            "        |__? model (missing)\n"
                            "        |__? value (missing)\n"
                            "\n");
          return true;
      });
}

BOOST_AUTO_TEST_CASE(sibling_errors_match_complete_trees_with_index_fallback)
{
    const auto node = YAML::Load("children:\n"
                                 "  - id: named\n"
                                 "  - id: null\n"
                                 "  - {}\n");
    BOOST_CHECK_EXCEPTION(
      (checkFields(node,
                   {"", true, {{"children", false, {{"value", true}, {"id"}}}}, Shape::Map},
                   "root")),
      InputError,
      [](const InputError& e)
      {
          BOOST_CHECK_EQUAL(e.what(),
                            "Line 2 column 5\n"
                            "YAML field validation:\n"
                            "- Missing field: value\n"
                            "\n"
                            "root\n"
                            "|__ children\n"
                            "    |__ named\n"
                            "        |__? value (missing)\n"
                            "\n"
                            "Line 3 column 5\n"
                            "YAML field validation:\n"
                            "- Missing field: value\n"
                            "\n"
                            "root\n"
                            "|__ children\n"
                            "    |__ [1]\n"
                            "        |__? value (missing)\n"
                            "\n"
                            "Line 4 column 5\n"
                            "YAML field validation:\n"
                            "- Missing field: value\n"
                            "\n"
                            "root\n"
                            "|__ children\n"
                            "    |__ [2]\n"
                            "        |__? value (missing)\n"
                            "\n");
          return true;
      });
}

BOOST_AUTO_TEST_CASE(root_unknown_field_error_matches_complete_message_without_path)
{
    const auto node = YAML::Load("z: ignored\na: ignored\n");
    CaptureAntaresLogs logs;
    BOOST_CHECK_EXCEPTION(checkFields(node, {"", true, {}, Shape::Map}),
                          InputError,
                          [](const InputError& e)
                          {
                              BOOST_CHECK_EQUAL(e.what(),
                                                "Line 1 column 1\n"
                                                "YAML field validation:\n"
                                                "- Unrecognised field: a\n"
                                                "- Unrecognised field: z\n"
                                                "\n"
                                                "|__X a at line 2\n"
                                                "|__X z at line 1\n"
                                                "\n");
                              return true;
                          });
    BOOST_CHECK(logs.getWarnings().empty());
}

BOOST_AUTO_TEST_CASE(tree_displayer_handles_unmarked_and_unknown_keys)
{
    YAML::Node node(YAML::NodeType::Map);
    node["unmarked"] = "value";
    const YAML::YmlTreeDisplayer displayer(node, "root/child");
    BOOST_CHECK_EQUAL(displayer.baseTree(), "root\n|__ child\n");
    BOOST_CHECK_EQUAL(displayer.buildMarkedTree({"unmarked", "absent"}, {"required"}),
                      "    |__X unmarked\n"
                      "    |__X absent\n"
                      "    |__? required (missing)\n");
}

BOOST_AUTO_TEST_CASE(system_parser_unknown_field_error_matches_complete_tree)
{
    CaptureAntaresLogs logs;
    BOOST_CHECK_EXCEPTION(YmlSystem::Parser{}.parse("system:\n"
                                                    "  components:\n"
                                                    "    - id: generator\n"
                                                    "      model: lib.model\n"
                                                    "      typo: ignored\n",
                                                    ""),
                          InputError,
                          [](const InputError& e)
                          {
                              BOOST_CHECK_EQUAL(e.what(),
                                                "Line 3 column 7\n"
                                                "YAML field validation:\n"
                                                "- Unrecognised field: typo\n"
                                                "\n"
                                                "system\n"
                                                "|__ components\n"
                                                "    |__ generator\n"
                                                "        |__X typo at line 5\n"
                                                "\n");
                              return true;
                          });
    BOOST_CHECK(logs.getWarnings().empty());
}

BOOST_AUTO_TEST_CASE(optim_config_parser_error_matches_complete_tree)
{
    BOOST_CHECK_EXCEPTION(YmlOptimConfig::Parser{}.parse("models:\n"
                                                         "  - id: lib.model\n"
                                                         "    model-decomposition:\n"
                                                         "      variables:\n"
                                                         "        - id: power\n"),
                          InputError,
                          [](const InputError& e)
                          {
                              BOOST_CHECK_EQUAL(e.what(),
                                                "Line 5 column 11\n"
                                                "YAML field validation:\n"
                                                "- Missing field: location\n"
                                                "\n"
                                                "optim-config\n"
                                                "|__ models\n"
                                                "    |__ lib.model\n"
                                                "        |__ model-decomposition\n"
                                                "            |__ variables\n"
                                                "                |__ power\n"
                                                "                    |__? location (missing)\n"
                                                "\n");
                              return true;
                          });
}

BOOST_AUTO_TEST_CASE(non_map_sequence_items_do_not_hide_other_field_errors)
{
    const auto node = YAML::Load("children:\n  - scalar\n  - null\n  - {}\n");
    const std::vector<ExpectedField> expected_fields{
      {"children", false, {{"id", true}, {"value", true}}}};

    BOOST_CHECK_EXCEPTION(
      (checkFields(node, {"", true, expected_fields, Shape::Map}, "root")),
      InputError,
      [](const InputError& e)
      {
          const std::string message = e.what();
          BOOST_CHECK(message.find("Line 2: expected a YAML mapping in 'root/children/[0]'.")
                      != std::string::npos);
          BOOST_CHECK(message.find("Line 3: expected a YAML mapping in 'root/children/[1]'.")
                      != std::string::npos);
          BOOST_CHECK(message.find("Missing field: value") != std::string::npos);
          BOOST_CHECK(message.find("|__ [2]") != std::string::npos);
          return true;
      });
}

BOOST_AUTO_TEST_CASE(if_a_sequence_is_expected_then_not_reading_sequence_fails)
{
    const std::vector<ExpectedField> expected_fields{
      {"children", false, {{"id", true}, {"value", true}}}};

    std::vector<std::string> contents = {"{id: child, value: 1}", "{id: child}", "scalar"};
    contents = prepend("children: ", contents);
    for (const auto& content: contents)
    {
        const auto node = YAML::Load(content);
        BOOST_CHECK_EXCEPTION(checkFields(node, {"", true, expected_fields, Shape::Map}, "root"),
                              InputError,
                              containsMessage("expected a YAML sequence in 'root/children'"));
    }

    const auto validNode = YAML::Load("children: [{id: child, value: 1}]");
    BOOST_CHECK_NO_THROW(checkFields(validNode, {"", true, expected_fields, Shape::Map}, "root"));
}

BOOST_AUTO_TEST_CASE(container_shape_errors_do_not_hide_sibling_field_errors)
{
    const auto node = YAML::Load(R"(
children: {unexpected: ignored}
mapping: []
other:
  - {}
value: [not, a, scalar]
)");
    const std::vector<ExpectedField> fields{{"children", false, {{"id", true}}},
                                            {"mapping", false, {{"id", true}}, Shape::Map},
                                            {"other", false, {{"id", true}}},
                                            {"value"}};

    BOOST_CHECK_EXCEPTION(checkFields(node, {"", true, fields, Shape::Map}, "root"),
                          InputError,
                          [](const InputError& e)
                          {
                              const std::string message = e.what();
                              BOOST_CHECK(message.find("Line 2: expected a YAML sequence in "
                                                       "'root/children'.")
                                          != std::string::npos);
                              BOOST_CHECK(message.find("Line 3: expected a YAML mapping in "
                                                       "'root/mapping'.")
                                          != std::string::npos);
                              BOOST_CHECK(message.find("Missing field: id") != std::string::npos);
                              BOOST_CHECK(message.find("Unrecognised field: unexpected")
                                          == std::string::npos);
                              BOOST_CHECK(message.find("root/value") == std::string::npos);
                              return true;
                          });
}

BOOST_AUTO_TEST_CASE(parser_sequence_fields_reject_maps)
{
    BOOST_CHECK_EXCEPTION(YmlModel::Parser{}.parse("library: {id: lib, models: {id: m}}"),
                          InputError,
                          containsMessage("expected a YAML sequence in 'library/models'"));
    BOOST_CHECK_EXCEPTION(YmlSystem::Parser{}.parse("system: {components: {id: c, model: lib.m}}",
                                                    ""),
                          InputError,
                          containsMessage("expected a YAML sequence in 'system/components'"));
    BOOST_CHECK_EXCEPTION(YmlOptimConfig::Parser{}.parse(
                            "models: {id: m, model-decomposition: {}}"),
                          InputError,
                          containsMessage("expected a YAML sequence in 'optim-config/models'"));
}

BOOST_AUTO_TEST_CASE(fields_without_children_are_not_shape_validated)
{
    const auto node = YAML::Load("value: [1, 2]");
    BOOST_CHECK_NO_THROW(checkFields(node, {"", true, {{"value", true}}, Shape::Map}, "root"));
}

BOOST_AUTO_TEST_CASE(undefined_root_requires_a_mapping)
{
    const YAML::Node node(YAML::NodeType::Undefined);
    BOOST_CHECK_EXCEPTION(checkFields(node, {"", true, {}, Shape::Map}, "root"),
                          InputError,
                          containsMessage("expected a YAML mapping in 'root'"));
}

BOOST_AUTO_TEST_CASE(root_field_describes_node_shape_and_diagnostic_path)
{
    const ExpectedField root{"items", true, {{"id", true}}, Shape::Sequence};
    BOOST_CHECK_NO_THROW(checkFields(YAML::Load("[{id: child}]"), root));
    BOOST_CHECK_EXCEPTION(checkFields(YAML::Load("{id: child}"), root),
                          InputError,
                          containsMessage("expected a YAML sequence in 'items'"));
    BOOST_CHECK_EXCEPTION(checkFields(YAML::Load("[scalar]"), root, "custom"),
                          InputError,
                          containsMessage("expected a YAML mapping in 'custom/[0]'"));
    BOOST_CHECK_EXCEPTION(checkFields(YAML::Load("[{}]"), root),
                          InputError,
                          containsMessage("Missing field: id"));
}

BOOST_AUTO_TEST_CASE(sequence_dispatch_preserves_shape_and_entry_errors)
{
    const std::string yaml_content = R"(
children:
  - [{unexpected: value}]
  - id: named
  - scalar
mapping: [{unexpected: value}]
)";
    const auto node = YAML::Load(yaml_content);
    const std::vector<ExpectedField> expected_fields{
      {"children", false, {{"id", true}, {"value", true}}},
      {"mapping", false, {{"value", true}}, Shape::Map}};
    BOOST_CHECK_EXCEPTION(
      checkFields(node, {"", true, expected_fields, Shape::Map}, "root"),
      InputError,
      [](const InputError& e)
      {
          const std::string message = e.what();
          const std::string nestedSequence = "Line 3: expected a YAML mapping in "
                                             "'root/children/[0]'.";
          const std::string missing = "Missing field: value";
          const std::string scalar = "Line 5: expected a YAML mapping in 'root/children/[2]'.";
          const std::string mapping = "Line 6: expected a YAML mapping in 'root/mapping'.";
          const auto nestedPos = message.find(nestedSequence);
          const auto missingPos = message.find(missing);
          const auto scalarPos = message.find(scalar);
          const auto mappingPos = message.find(mapping);
          BOOST_CHECK(nestedPos != std::string::npos);
          BOOST_CHECK(missingPos != std::string::npos);
          BOOST_CHECK(scalarPos != std::string::npos);
          BOOST_CHECK(mappingPos != std::string::npos);
          BOOST_CHECK(nestedPos < missingPos);
          BOOST_CHECK(missingPos < scalarPos);
          BOOST_CHECK(scalarPos < mappingPos);
          BOOST_CHECK(message.find("Unrecognised field: unexpected") == std::string::npos);
          return true;
      });
}

BOOST_AUTO_TEST_CASE(optional_and_required_null_children_keep_existing_behavior)
{
    const std::string yaml_content = R"(
optional: null
required: null
mapping: null
)";
    const auto node = YAML::Load(yaml_content);
    const std::vector<ExpectedField> expected_fields{
      {"optional", false, {{"value", true}}},
      {"required", true, {{"value", true}}},
      {"mapping", false, {{"value", true}}, Shape::Map}};

    BOOST_CHECK_EXCEPTION(checkFields(node, {"", true, expected_fields, Shape::Map}, "root"),
                          InputError,
                          [](const InputError& e)
                          {
                              const std::string message = e.what();
                              BOOST_CHECK(message.find("Line 3: expected a YAML sequence in "
                                                       "'root/required'.")
                                          != std::string::npos);
                              BOOST_CHECK(message.find("Line 4: expected a YAML mapping in "
                                                       "'root/mapping'.")
                                          != std::string::npos);
                              BOOST_CHECK(message.find("root/optional") == std::string::npos);
                              return true;
                          });
}

BOOST_AUTO_TEST_CASE(optional_nullable_mapping_accepts_null_but_not_other_shapes)
{
    const std::vector<ExpectedField> fields{
      {"mapping", false, {{"value", true}}, Shape::Map, true}};
    BOOST_CHECK_NO_THROW(
      checkFields(YAML::Load("mapping: null"), {"", true, fields, Shape::Map}, "root"));
    BOOST_CHECK_EXCEPTION(checkFields(YAML::Load("mapping: []"),
                                      {"", true, fields, Shape::Map},
                                      "root"),
                          InputError,
                          containsMessage("expected a YAML mapping in 'root/mapping'"));

    const std::vector<ExpectedField> requiredFields{
      {"mapping", true, {{"value", true}}, Shape::Map, true}};
    BOOST_CHECK_EXCEPTION(checkFields(YAML::Load("mapping: null"),
                                      {"", true, requiredFields, Shape::Map},
                                      "root"),
                          InputError,
                          containsMessage("expected a YAML mapping in 'root/mapping'"));
}

BOOST_AUTO_TEST_SUITE_END()
