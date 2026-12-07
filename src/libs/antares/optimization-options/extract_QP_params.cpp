// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/optimization-options/extract_QP_params.h"

#include <ortools/math_opt/validators/solve_parameters_validator.h>
#include <stdexcept>

using namespace operations_research::math_opt;

namespace Antares::Optimization
{
SolveParameters extractQPparams(const std::string& parameters)
{
    SolveParameters result;
    std::string errorMsg;
    if (!AbslParseFlag(parameters, &result, &errorMsg))
    {
        throw std::invalid_argument("Invalid quadratic solver parameters: " + errorMsg);
    }

    const auto status = ValidateSolveParameters(result.Proto());
    if (!status.ok())
    {
        throw std::invalid_argument("Invalid quadratic solver parameters: "
                                    + std::string(status.message()));
    }

    // MathOpt's validator does not currently reject a negative iteration limit.
    if (result.iteration_limit && *result.iteration_limit < 0)
    {
        throw std::invalid_argument("Invalid quadratic solver parameters: iteration_limit must be "
                                    "nonnegative");
    }
    return result;
}
} // namespace Antares::Optimization
