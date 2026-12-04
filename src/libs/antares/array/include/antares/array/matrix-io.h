// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <filesystem>
#include <functional>
#include <string>

#include "matrix-to-buffer.h"

namespace Antares::MatrixIO
{
enum class WidthPolicy
{
    AtLeast,
    Exact
};
enum class RowPolicy
{
    Exact,
    Prefix,
    // A header may select a height between minHeaderHeight and the requested
    // height. Headerless files are read up to the requested height.
    HeaderOrPrefix,
    // A header selects its height; otherwise consume the requested prefix.
    HeaderHeightOrPrefix
};

// minWidth and height specify the requested matrix shape. AtLeast allows
// additional columns; Exact requires exactly minWidth. The row policy controls
// extra rows and whether a header can select the height. minHeaderHeight only
// applies to HeaderOrPrefix and must not exceed height. minInputHeight allows
// headerless prefix inputs to contain fewer rows than the requested height;
// zero means that the full height is required.
struct LoadOptions
{
    unsigned int minWidth;
    unsigned int height;
    WidthPolicy widthPolicy = WidthPolicy::AtLeast;
    RowPolicy rowPolicy = RowPolicy::Exact;
    unsigned int minHeaderHeight = 0;
    unsigned int minInputHeight = 0;
};

// Rows and columns in logged errors are one-based. Empty cells contain zero; an
// empty file represents a zero matrix of the requested size. By default all
// rows must match the requested height; Prefix explicitly permits extra rows.
// HeaderOrPrefix accepts an exact header-selected height in [minHeaderHeight,
// height], or consumes up to height rows when there is no header. Headerless
// prefix inputs require minInputHeight rows (or height if it is zero); any
// remaining rows in the requested matrix are zero-filled.
// HeaderHeightOrPrefix consumes the header-selected height, if present, or
// the requested height otherwise, ignoring any subsequent rows.
// The decoded matrix is limited to 8 GiB and each dimension to 50,000.
// Returns false and logs an error on failure, leaving destination unchanged.
[[nodiscard]] bool load(Matrix& destination,
                        const std::string& filename,
                        const LoadOptions& options);
[[nodiscard]] bool load(Matrix& destination,
                        const std::filesystem::path& filename,
                        const LoadOptions& options);
// On load failure, reset to the requested shape. If that shape is unsupported
// or resetting fails, the existing destination is left unchanged.
[[nodiscard]] bool loadOrReset(Matrix& destination,
                               const std::filesystem::path& filename,
                               const LoadOptions& options);

namespace detail
{
bool writeBuffer(const std::string& filename, const std::string& data);
void logSerializationError(const std::string& filename, const std::string& message);
} // namespace detail

template<class Predicate = std::identity>
void saveToBuffer(const Matrix& matrix,
                  std::string& data,
                  unsigned int precision = 6,
                  bool printDimensions = false,
                  Predicate predicate = {},
                  bool saveEvenIfAllZero = false)
{
    if (!printDimensions && !saveEvenIfAllZero && matrix.containsOnlyZero(predicate))
    {
        data.clear();
        return;
    }
    std::string serialized;
    serialized.reserve(static_cast<std::size_t>(matrix.width()) * matrix.height() * 6);
    if (printDimensions)
    {
        serialized += "size:" + std::to_string(matrix.width()) + 'x'
                      + std::to_string(matrix.height()) + '\n';
    }
    matrixToBuffer(matrix, serialized, predicate, precision);
    data = std::move(serialized);
}

template<class Predicate = std::identity>
[[nodiscard]] bool save(const Matrix& matrix,
                        const std::string& filename,
                        unsigned int precision = 6,
                        bool printDimensions = false,
                        Predicate predicate = {},
                        bool saveEvenIfAllZero = false)
{
    std::string data;
    try
    {
        if (!matrix.empty())
        {
            saveToBuffer(matrix, data, precision, printDimensions, predicate, saveEvenIfAllZero);
        }
    }
    catch (const MatrixSerializationError& error)
    {
        detail::logSerializationError(filename, error.what());
        return false;
    }
    return detail::writeBuffer(filename, data);
}
} // namespace Antares::MatrixIO
