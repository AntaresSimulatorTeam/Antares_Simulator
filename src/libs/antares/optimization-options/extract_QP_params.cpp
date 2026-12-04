// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/optimization-options/extract_QP_params.h"

#include <charconv>
#include <cmath>
#include <map>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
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

using ParameterValue = std::variant<int64_t, int32_t, double, SolverParamEmphasis>;

enum class ValueRule
{
    NONE,
    NONNEGATIVE,
    POSITIVE,
    FINITE
};

class ParamValueExtraction
{
public:
    virtual ~ParamValueExtraction() = default;
    virtual ParameterValue checkValue(std::string_view name, std::string_view value) const = 0;
    virtual void assignValue(SolverParams& result, const ParameterValue& value) const = 0;
};

template<class T>
class TypedValueExtraction final: public ParamValueExtraction
{
public:
    explicit TypedValueExtraction(std::optional<T> SolverParams::*member,
                                  ValueRule rule = ValueRule::NONE):
        member_(member),
        rule_(rule)
    {
    }

    ParameterValue checkValue(std::string_view name, std::string_view value) const override
    {
        const T parsed = parseValue<T>(name, value);
        if constexpr (std::is_same_v<T, double>)
        {
            if (std::isnan(parsed))
            {
                invalidValue(name, value, "must not be NaN");
            }
            if (rule_ == ValueRule::FINITE && !std::isfinite(parsed))
            {
                invalidValue(name, value, "must be finite");
            }
        }
        if constexpr (std::is_arithmetic_v<T>)
        {
            if (rule_ == ValueRule::NONNEGATIVE && parsed < 0)
            {
                invalidValue(name, value, "must be nonnegative");
            }
            if (rule_ == ValueRule::POSITIVE && parsed <= 0)
            {
                invalidValue(name, value, "must be positive");
            }
        }
        return parsed;
    }

    void assignValue(SolverParams& result, const ParameterValue& value) const override
    {
        result.*member_ = std::get<T>(value);
    }

private:
    std::optional<T> SolverParams::*member_;
    ValueRule rule_;
};

using ValueExtractors = std::map<std::string, std::unique_ptr<const ParamValueExtraction>>;

template<class T>
void addValueExtraction(ValueExtractors& container,
                        std::string name,
                        std::optional<T> SolverParams::*member,
                        ValueRule rule = ValueRule::NONE)
{
    const auto [it, inserted] = container.emplace(std::move(name),
                                                  std::make_unique<TypedValueExtraction<T>>(member,
                                                                                            rule));
    if (!inserted)
    {
        throw std::logic_error("Duplicate quadratic solver parameter registration '" + it->first
                               + "'");
    }
}

ValueExtractors makeValueExtractors()
{
    ValueExtractors valueExtractors;
    addValueExtraction(valueExtractors,
                       "iteration_limit",
                       &SolverParams::iteration_limit,
                       ValueRule::NONNEGATIVE);
    addValueExtraction(valueExtractors,
                       "node_limit",
                       &SolverParams::node_limit,
                       ValueRule::NONNEGATIVE);
    addValueExtraction(valueExtractors,
                       "solution_limit",
                       &SolverParams::solution_limit,
                       ValueRule::POSITIVE);
    addValueExtraction(valueExtractors, "threads", &SolverParams::threads, ValueRule::POSITIVE);
    addValueExtraction(valueExtractors, "random_seed", &SolverParams::random_seed);
    addValueExtraction(valueExtractors,
                       "solution_pool_size",
                       &SolverParams::solution_pool_size,
                       ValueRule::POSITIVE);
    addValueExtraction(valueExtractors,
                       "cutoff_limit",
                       &SolverParams::cutoff_limit,
                       ValueRule::FINITE);
    addValueExtraction(valueExtractors, "objective_limit", &SolverParams::objective_limit);
    addValueExtraction(valueExtractors, "best_bound_limit", &SolverParams::best_bound_limit);
    addValueExtraction(valueExtractors,
                       "absolute_gap_tolerance",
                       &SolverParams::absolute_gap_tolerance,
                       ValueRule::NONNEGATIVE);
    addValueExtraction(valueExtractors,
                       "relative_gap_tolerance",
                       &SolverParams::relative_gap_tolerance,
                       ValueRule::NONNEGATIVE);
    addValueExtraction(valueExtractors, "presolve", &SolverParams::presolve);
    addValueExtraction(valueExtractors, "cuts", &SolverParams::cuts);
    addValueExtraction(valueExtractors, "heuristics", &SolverParams::heuristics);
    addValueExtraction(valueExtractors, "scaling", &SolverParams::scaling);
    return valueExtractors;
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

void checkParametersAreReferenced(const std::vector<Param>& params,
                                  const ValueExtractors& container)
{
    for (const auto& [name, value]: params)
    {
        if (!container.contains(name))
        {
            throw std::invalid_argument("Unknown quadratic solver parameter '" + name + "'");
        }
    }
}

} // namespace

SolverParams extractQPparams(const std::string& parameters)
{
    std::vector<Param> params = readParameters(parameters);
    throwWhenDuplicateParameter(params);
    static const auto valueExtractors = makeValueExtractors();
    checkParametersAreReferenced(params, valueExtractors);

    SolverParams result;
    for (const auto& [name, value]: params)
    {
        const auto& extractor = valueExtractors.at(name);
        const auto parsed = extractor->checkValue(name, value);
        extractor->assignValue(result, parsed);
    }
    return result;
}
} // namespace Antares::Optimization
