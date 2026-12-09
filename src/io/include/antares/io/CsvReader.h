// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace Antares::IO
{
class CSVReaderError: public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

struct CSVCell final
{
    std::string_view value;
    // Separator following this cell, or '\0' at the end of the row.
    char separator = '\0';
};

using CSVRow = std::span<const CSVCell>;
using CSVRowCallback = std::function<bool(std::size_t, CSVRow)>;
using CSVTable = std::vector<std::vector<std::string>>;

enum class CSVDoublePolicy
{
    FiniteOnly,
    AllowInfinity,
};

enum class CSVRangePolicy
{
    Reject,
    LegacyMatrix,
};

/**
 * Parse a complete number, allowing surrounding whitespace and a leading plus.
 * Infinity is accepted only with AllowInfinity; NaN is always rejected.
 * LegacyMatrix also accepts out-of-range values as signed zero or infinity.
 */
bool parseCSVDouble(std::string_view text,
                    double& value,
                    CSVDoublePolicy policy = CSVDoublePolicy::FiniteOnly,
                    CSVRangePolicy rangePolicy = CSVRangePolicy::Reject);

/**
 * Read CSV rows from an in-memory buffer.
 *
 * Separators are not included in cell values. Empty cells are preserved,
 * including cells created by trailing separators. A blank row contains one
 * empty cell. Newline characters are treated as row separators and CRLF is
 * handled as one newline.
 *
 * The callback is invoked while the row storage is valid. Returning false
 * stops reading and makes this function return false.
 */
bool readCSV(std::string_view data, std::string_view separators, const CSVRowCallback& callback);

/**
 * Read CSV rows directly from a file.
 *
 * The file is memory-mapped and remains mapped for the duration of the
 * callback invocations. Cell values are valid only during the callback.
 */
bool readCSVFile(const std::filesystem::path& filename,
                 std::string_view separators,
                 const CSVRowCallback& callback,
                 // Zero means that rows are not limited.
                 std::size_t maxCellsPerRow = 0);

/**
 * Read CSV rows directly from a file.
 *
 * Cell values are copied into the returned table, so they remain valid after
 * the file is closed and unmapped.
 */
CSVTable readCSVFile(const std::filesystem::path& filename, std::string_view separators);
} // namespace Antares::IO
