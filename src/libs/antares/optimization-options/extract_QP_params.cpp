// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/optimization-options/extract_QP_params.h"

#include <charconv>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include <boost/algorithm/string.hpp>

namespace Antares::Optimization
{
namespace
{
struct Param
{
    std::string name;
    std::string value;
};

template<class T>
struct Parameter
{
    std::string_view name;
    std::optional<T> SolverParams::*member;
};

constexpr Parameter<int64_t> kInt64Parameters[] = {{"iteration_limit",
                                                    &SolverParams::iteration_limit},
                                                   {"node_limit", &SolverParams::node_limit}};

constexpr Parameter<int32_t> kInt32Parameters[] = {{"solution_limit",
                                                    &SolverParams::solution_limit},
                                                   {"threads", &SolverParams::threads},
                                                   {"random_seed", &SolverParams::random_seed},
                                                   {"solution_pool_size",
                                                    &SolverParams::solution_pool_size}};

constexpr Parameter<double> kDoubleParameters[] = {
  {"cutoff_limit", &SolverParams::cutoff_limit},
  {"objective_limit", &SolverParams::objective_limit},
  {"best_bound_limit", &SolverParams::best_bound_limit},
  {"absolute_gap_tolerance", &SolverParams::absolute_gap_tolerance},
  {"relative_gap_tolerance", &SolverParams::relative_gap_tolerance}};

constexpr Parameter<SolverParamEmphasis> kEmphasisParameters[] = {
  {"presolve", &SolverParams::presolve},
  {"cuts", &SolverParams::cuts},
  {"heuristics", &SolverParams::heuristics},
  {"scaling", &SolverParams::scaling}};

[[noreturn]] void invalidValue(std::string_view name,
                               std::string_view value,
                               std::string_view requirement)
{
    throw std::invalid_argument("Invalid quadratic solver parameter '" + std::string(name)
                                + "' value '" + std::string(value)
                                + "': " + std::string(requirement));
}

template<class T>
T parseValue(std::string_view name, std::string_view value)
{
    T result;
    auto number = value;
    if (number.starts_with('+'))
    {
        number.remove_prefix(1);
        if (number.empty() || number.starts_with('-') || number.starts_with('+'))
        {
            invalidValue(name, value, "expected a number");
        }
    }
    const auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), result);
    if (error != std::errc{} || end != number.data() + number.size())
    {
        invalidValue(name, value, "expected a number within the parameter's numeric range");
    }
    return result;
}

template<>
SolverParamEmphasis parseValue(std::string_view name, std::string_view value)
{
    constexpr std::pair<std::string_view, SolverParamEmphasis> values[] = {
      {"off", SolverParamEmphasis::OFF},
      {"low", SolverParamEmphasis::LOW},
      {"medium", SolverParamEmphasis::MEDIUM},
      {"high", SolverParamEmphasis::HIGH},
      {"very_high", SolverParamEmphasis::VERY_HIGH}};
    for (const auto& [text, emphasis]: values)
    {
        if (text == value)
        {
            return emphasis;
        }
    }
    invalidValue(name, value, "expected off, low, medium, high, or very_high");
}

template<class T, size_t N>
bool extractParameter(SolverParams& result,
                      std::string_view name,
                      std::string_view value,
                      const Parameter<T> (&parameters)[N])
{
    for (const auto& parameter: parameters)
    {
        if (parameter.name == name)
        {
            result.*(parameter.member) = parseValue<T>(name, value);
            return true;
        }
    }
    return false;
}

void validateValue(const SolverParams& parameters, std::string_view name, std::string_view value)
{
    if ((parameters.iteration_limit && *parameters.iteration_limit < 0)
        || (parameters.node_limit && *parameters.node_limit < 0))
    {
        invalidValue(name, value, "must be nonnegative");
    }
    if ((parameters.threads && *parameters.threads <= 0)
        || (parameters.solution_limit && *parameters.solution_limit <= 0)
        || (parameters.solution_pool_size && *parameters.solution_pool_size <= 0))
    {
        invalidValue(name, value, "must be positive");
    }
    for (const auto& parameter: kDoubleParameters)
    {
        const auto& number = parameters.*(parameter.member);
        if (number && std::isnan(*number))
        {
            invalidValue(name, value, "must not be NaN");
        }
    }
    if (parameters.cutoff_limit && !std::isfinite(*parameters.cutoff_limit))
    {
        invalidValue(name, value, "must be finite");
    }
    if ((parameters.absolute_gap_tolerance && *parameters.absolute_gap_tolerance < 0)
        || (parameters.relative_gap_tolerance && *parameters.relative_gap_tolerance < 0))
    {
        invalidValue(name, value, "must be nonnegative");
    }
}

std::vector<std::string> readTokens(const std::string& parameters)
{
    const auto trimmed = boost::trim_copy(parameters);
    std::vector<std::string> tokens;
    if (!trimmed.empty())
    {
        boost::split(tokens, trimmed, boost::is_space(), boost::token_compress_on);
    }
    return tokens;
}

std::vector<Param> makeParamsFromTokens(std::vector<std::string> tokens)
{
    std::vector<Param> params;
    for (size_t i = 0; i < tokens.size(); i += 2)
    {
        params.push_back({std::move(tokens[i]), std::move(tokens[i + 1])});
    }
    return params;
}

std::vector<Param> readParameters(const std::string& parameters)
{
    std::vector<std::string> tokens = readTokens(parameters);

    if (tokens.size() % 2 != 0)
    {
        std::string err_msg = "Quadratic solver parameters : should contain name/value pairs, ";
        err_msg += " the number of tokens should be even. Found an odd number of tokens.";
        throw std::invalid_argument(err_msg);
    }

    return makeParamsFromTokens(tokens);
}


void throwWhenDuplicateParameter(const std::vector<Param>& params)
{
    std::unordered_set<std::string> names;
    for (const auto& [name, value]: params)
    {
        if (!names.insert(name).second)
        {
            throw std::invalid_argument("Duplicate quadratic solver parameter '" + name + "'");
        }
    }
}

} // namespace

SolverParams extractQPparams(const std::string& parameters)
{
    std::vector<Param> params = readParameters(parameters);
    throwWhenDuplicateParameter(params);

    SolverParams result;
    for (const auto& [name, value]: params)
    {
        if (!extractParameter(result, name, value, kInt64Parameters)
            && !extractParameter(result, name, value, kInt32Parameters)
            && !extractParameter(result, name, value, kDoubleParameters)
            && !extractParameter(result, name, value, kEmphasisParameters))
        {
            throw std::invalid_argument("Unknown quadratic solver parameter '" + name + "'");
        }
        validateValue(result, name, value);
    }
    return result;
}
} // namespace Antares::Optimization
