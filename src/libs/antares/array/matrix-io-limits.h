// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <cstdint>

namespace Antares::MatrixIO::detail
{
constexpr std::uintmax_t kMaxMatrixFileSize = 1536ULL * 1024 * 1024;
constexpr std::uintmax_t kMaxDecodedMatrixSize = 8ULL * 1024 * 1024 * 1024;

constexpr bool validFileSize(std::uintmax_t size)
{
    return size <= kMaxMatrixFileSize;
}

constexpr bool validDecodedSize(unsigned int width, unsigned int height)
{
    return static_cast<std::uintmax_t>(width) * height <= kMaxDecodedMatrixSize / sizeof(double);
}
} // namespace Antares::MatrixIO::detail
