// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/io/CsvReader.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include <boost/iostreams/device/mapped_file.hpp>

namespace Antares::IO
{
bool parseCSVDouble(std::string_view text,
                    double& value,
                    CSVDoublePolicy policy,
                    CSVRangePolicy rangePolicy)
{
    constexpr std::string_view whitespace = " \t\r\n\f\v";
    const auto first = text.find_first_not_of(whitespace);
    if (first == std::string_view::npos)
    {
        return false;
    }
    text = text.substr(first, text.find_last_not_of(whitespace) - first + 1);
    if (text.front() == '+')
    {
        text.remove_prefix(1);
        if (text.empty() || text.front() == '+' || text.front() == '-')
        {
            return false;
        }
    }
    double parsed = 0.;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (error == std::errc::result_out_of_range && end == text.data() + text.size()
        && rangePolicy == CSVRangePolicy::LegacyMatrix)
    {
        long double extended = 0.;
        const auto [extendedEnd, extendedError] = std::from_chars(text.data(),
                                                                  text.data() + text.size(),
                                                                  extended);
        if (extendedEnd != text.data() + text.size())
        {
            return false;
        }
        if (extendedError == std::errc{})
        {
            if (std::abs(extended) > std::numeric_limits<double>::max())
            {
                parsed = std::copysign(std::numeric_limits<double>::infinity(), extended);
            }
            else
            {
                parsed = static_cast<double>(extended);
            }
        }
        else if (extendedError == std::errc::result_out_of_range)
        {
            // A long-double range error is far beyond double's limits. Determine
            // whether the decimal magnitude is below or above one without parsing
            // an arbitrarily large exponent into an integer.
            const auto exponent = text.find_first_of("eE");
            const auto mantissa = text.substr(text.front() == '-' ? 1 : 0,
                                              exponent == std::string_view::npos
                                                ? std::string_view::npos
                                                : exponent - (text.front() == '-' ? 1 : 0));
            const auto decimal = mantissa.find('.');
            const auto first = mantissa.find_first_of("123456789");
            const auto digitsBeforeDecimal = decimal == std::string_view::npos ? mantissa.size()
                                                                               : decimal;
            // Clamp positions and exponent separately; a string cannot contain
            // enough digits to cancel an exponent larger than its own length.
            const auto bound = static_cast<long long>(text.size()) + 10000;
            long long order = first == std::string_view::npos
                                ? -bound
                                : static_cast<long long>(digitsBeforeDecimal)
                                    - static_cast<long long>(first)
                                    - (first < digitsBeforeDecimal ? 1 : 0);
            if (exponent != std::string_view::npos)
            {
                auto exp = text.substr(exponent + 1);
                const bool negative = !exp.empty() && exp.front() == '-';
                if (!exp.empty() && (exp.front() == '-' || exp.front() == '+'))
                {
                    exp.remove_prefix(1);
                }
                long long magnitude = 0;
                for (const char digit: exp)
                {
                    magnitude = std::min(bound, magnitude * 10 + (digit - '0'));
                }
                order += negative ? -magnitude : magnitude;
            }
            const bool underflow = order < 0;
            parsed = underflow ? 0. : std::numeric_limits<double>::infinity();
            if (text.front() == '-')
            {
                parsed = -parsed;
            }
        }
        else
        {
            return false;
        }
    }
    else if (error != std::errc{})
    {
        return false;
    }
    if (end != text.data() + text.size() || std::isnan(parsed)
        || (policy == CSVDoublePolicy::FiniteOnly && std::isinf(parsed)))
    {
        return false;
    }
    value = parsed;
    return true;
}

namespace
{
#ifdef _WIN32
// Boost.Iostreams' path adapter accepts path-like objects with a codecvt_type
// and a native() string, but does not accept std::filesystem::path directly.
struct NativeMappedPath
{
    using codecvt_type = void;
    const std::wstring& path;

    const std::wstring& native() const
    {
        return path;
    }
};
#endif

bool readCSVBuffer(std::string_view data,
                   std::string_view separators,
                   const CSVRowCallback& callback,
                   std::size_t maxCellsPerRow)
{
    // UTF-8 BOM support
    if (data.starts_with("\xEF\xBB\xBF"))
    {
        data.remove_prefix(3);
    }

    std::string delimiters(separators);
    delimiters += "\r\n";

    std::vector<CSVCell> row;
    row.reserve(16);

    std::size_t rowIndex = 0;
    std::size_t cellStart = 0;
    bool hasCell = false;
    bool afterSeparator = false;

    for (std::size_t index = 0; index <= data.size();)
    {
        const auto delimiterIndex = data.find_first_of(delimiters, index);
        const bool atEnd = delimiterIndex == std::string_view::npos;
        index = atEnd ? data.size() : delimiterIndex;
        const char value = atEnd ? '\0' : data[index];
        const bool atNewline = value == '\n' || value == '\r';

        if (index > cellStart)
        {
            hasCell = true;
        }

        if (atEnd || atNewline)
        {
            // Do not manufacture a row after a final newline.
            if (atEnd && !hasCell && !afterSeparator)
            {
                return true;
            }

            if (maxCellsPerRow && row.size() >= maxCellsPerRow)
            {
                throw std::length_error("CSV row exceeds the maximum number of cells");
            }
            row.push_back({data.substr(cellStart, index - cellStart)});

            if (!callback(rowIndex, row))
            {
                return false;
            }

            row.clear();
            ++rowIndex;
            hasCell = false;
            afterSeparator = false;

            if (atEnd)
            {
                break;
            }

            ++index;
            if (value == '\r' && index < data.size() && data[index] == '\n')
            {
                ++index;
            }
            cellStart = index;
            continue;
        }

        if (maxCellsPerRow && row.size() >= maxCellsPerRow)
        {
            throw std::length_error("CSV row exceeds the maximum number of cells");
        }
        row.push_back({data.substr(cellStart, index - cellStart), value});
        hasCell = true;
        afterSeparator = true;
        ++index;
        cellStart = index;
    }

    return true;
}
} // namespace

// only used for testing
bool readCSV(std::string_view data, std::string_view separators, const CSVRowCallback& callback)
{
    return readCSVBuffer(data, separators, callback, 0);
}

bool readCSVFile(const std::filesystem::path& filename,
                 std::string_view separators,
                 const CSVRowCallback& callback,
                 std::size_t maxCellsPerRow)
{
    std::error_code error;
    const auto size = std::filesystem::file_size(filename, error);
    if (error)
    {
        throw CSVReaderError("Error reading CSV file( " + filename.string()
                             + "):" + error.message());
    }

    if (size == 0)
    {
        return true;
    }

    boost::iostreams::mapped_file_source file;
    try
    {
#ifdef _WIN32
        file.open(NativeMappedPath{filename.native()});
#else
        file.open(filename.native());
#endif
    }
    catch (const std::ios_base::failure& exception)
    {
        throw CSVReaderError("Failed to open file: " + filename.string() + ": " + exception.what());
    }

    return readCSVBuffer(std::string_view(file.data(), file.size()),
                         separators,
                         callback,
                         maxCellsPerRow);
}

CSVTable readCSVFile(const std::filesystem::path& filename, std::string_view separators)
{
    CSVTable table;
    readCSVFile(filename,
                separators,
                [&table](std::size_t, CSVRow row)
                {
                    auto& values = table.emplace_back();
                    values.reserve(row.size());
                    for (const auto& cell: row)
                    {
                        values.emplace_back(cell.value);
                    }
                    return true;
                });
    return table;
}
} // namespace Antares::IO
