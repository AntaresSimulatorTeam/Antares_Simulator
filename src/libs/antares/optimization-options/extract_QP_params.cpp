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
T convertValue(std::string_view name, std::string_view value)
{
    T result;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size())
    {
        invalidValue(name, value, "expected a number within the parameter's numeric range");
    }
    return result;
}

template<>
SolverParamEmphasis convertValue(std::string_view name, std::string_view value)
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

enum class ValidationRule
{
    NONE,
    NOT_NAN,
    NONNEGATIVE,
    POSITIVE,
    FINITE
};

struct AtomicValidation
{
    bool (*check)(double);
    std::string_view error;
};

bool isNotNan(double value)
{
    return !std::isnan(value);
}

bool isNonnegative(double value)
{
    return value >= 0;
}

bool isPositive(double value)
{
    return value > 0;
}

bool isFinite(double value)
{
    return std::isfinite(value);
}

std::vector<AtomicValidation> makeValidator(ValidationRule rule)
{
    std::vector<AtomicValidation> validations;
    switch (rule)
    {
    case ValidationRule::NONE:
        break;
    case ValidationRule::NOT_NAN:
        validations.push_back({isNotNan, "must not be NaN"});
        break;
    case ValidationRule::NONNEGATIVE:
        validations.push_back({isNotNan, "must not be NaN"});
        validations.push_back({isNonnegative, "must be nonnegative"});
        break;
    case ValidationRule::POSITIVE:
        validations.push_back({isNotNan, "must not be NaN"});
        validations.push_back({isPositive, "must be positive"});
        break;
    case ValidationRule::FINITE:
        validations.push_back({isNotNan, "must not be NaN"});
        validations.push_back({isFinite, "must be finite"});
        break;
    default:
        throw std::logic_error("Invalid quadratic solver parameter validation rule");
    }
    return validations;
}

class ParamValueExtraction
{
public:
    virtual ~ParamValueExtraction() = default;
    virtual ParameterValue converValue(std::string_view name, std::string_view value) const = 0;
    virtual void assignValue(SolverParams& result, const ParameterValue& value) const = 0;
};

template<class T>
class TypedValueExtraction final: public ParamValueExtraction
{
public:
    TypedValueExtraction(std::optional<T> SolverParams::*member,
                         std::vector<AtomicValidation> validations):
        member_(member),
        validations_(std::move(validations))
    {
        if constexpr (!std::is_arithmetic_v<T>)
        {
            if (!validations_.empty())
            {
                throw std::logic_error("Numeric validation for a nonnumeric solver parameter");
            }
        }
    }

    ParameterValue converValue(std::string_view name, std::string_view value_str) const override
    {
        const T value = convertValue<T>(name, value_str);

        if constexpr (std::is_arithmetic_v<T>)
        {
            for (const auto& validation: validations_)
            {
                if (!validation.check(static_cast<double>(value)))
                {
                    invalidValue(name, value_str, validation.error);
                }
            }
        }
        return value;
    }

    void assignValue(SolverParams& result, const ParameterValue& value) const override
    {
        result.*member_ = std::get<T>(value);
    }

private:
    std::optional<T> SolverParams::*member_;
    std::vector<AtomicValidation> validations_;
};

using ValueExtractors = std::map<std::string, std::unique_ptr<const ParamValueExtraction>>;

template<class T>
std::unique_ptr<const ParamValueExtraction> makeExtractor(
  std::optional<T> SolverParams::*member,
  ValidationRule rule = ValidationRule::NONE)
{
    return std::make_unique<TypedValueExtraction<T>>(member, makeValidator(rule));
}

ValueExtractors makeValueExtractors()
{
    ValueExtractors valueExtractors;
    valueExtractors["iteration_limit"] = makeExtractor(&SolverParams::iteration_limit,
                                                       ValidationRule::NONNEGATIVE);
    valueExtractors["node_limit"] = makeExtractor(&SolverParams::node_limit,
                                                  ValidationRule::NONNEGATIVE);
    valueExtractors["solution_limit"] = makeExtractor(&SolverParams::solution_limit,
                                                      ValidationRule::POSITIVE);
    valueExtractors["threads"] = makeExtractor(&SolverParams::threads, ValidationRule::POSITIVE);
    valueExtractors["random_seed"] = makeExtractor(&SolverParams::random_seed);
    valueExtractors["solution_pool_size"] = makeExtractor(&SolverParams::solution_pool_size,
                                                          ValidationRule::POSITIVE);
    valueExtractors["cutoff_limit"] = makeExtractor(&SolverParams::cutoff_limit, ValidationRule::FINITE);
    valueExtractors["objective_limit"] = makeExtractor(&SolverParams::objective_limit,
                                                        ValidationRule::NOT_NAN);
    valueExtractors["best_bound_limit"] = makeExtractor(&SolverParams::best_bound_limit,
                                                         ValidationRule::NOT_NAN);
    valueExtractors["absolute_gap_tolerance"] = makeExtractor(&SolverParams::absolute_gap_tolerance,
                                                              ValidationRule::NONNEGATIVE);
    valueExtractors["relative_gap_tolerance"] = makeExtractor(&SolverParams::relative_gap_tolerance,
                                                              ValidationRule::NONNEGATIVE);
    valueExtractors["presolve"] = makeExtractor(&SolverParams::presolve);
    valueExtractors["cuts"] = makeExtractor(&SolverParams::cuts);
    valueExtractors["heuristics"] = makeExtractor(&SolverParams::heuristics);
    valueExtractors["scaling"] = makeExtractor(&SolverParams::scaling);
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

std::vector<Param> makeParamsFromTokens(const std::vector<std::string>& tokens)
{
    std::vector<Param> params;
    for (size_t i = 0; i < tokens.size(); i += 2)
    {
        params.push_back({tokens[i], tokens[i + 1]});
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

void checkParametersHaveExpectedNames(const std::vector<Param>& params,
                                  const ValueExtractors& valueExtractors)
{
    for (const auto& [name, value]: params)
    {
        if (!valueExtractors.contains(name))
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
    checkParametersHaveExpectedNames(params, valueExtractors);

    SolverParams result;
    for (const auto& [name, str_value]: params)
    {
        const auto& extractor = valueExtractors.at(name);
        const auto value = extractor->converValue(name, str_value);
        extractor->assignValue(result, value);
    }
    return result;
}
} // namespace Antares::Optimization
