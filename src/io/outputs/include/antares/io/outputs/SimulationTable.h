// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <compare>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "antares/optimisation/linear-problem-api/hasStatus.h"

#include "SimulationTableEntry.h"

namespace Antares::IO::Outputs
{
/// The part of a row that repeats a lot: rows are grouped by it.
/// A row without component is stored under the component "None".
struct SimulationTableKey
{
    std::string component;
    std::string output;

    auto operator<=>(const SimulationTableKey&) const = default;
};

/// The rest of a row, stored once per row under its key.
struct SimulationTableRow
{
    unsigned block;
    unsigned scenario_index;
    std::optional<unsigned> absolute_time_index;
    std::optional<unsigned> block_time_index;
    std::optional<double> value;
    std::optional<Antares::LinearProblem::Api::MipBasisStatus> status;
};

/// Non-owning view of a key, to look a key up without building its strings.
struct SimulationTableKeyView
{
    std::string_view component;
    std::string_view output;
};

struct SimulationTableKeyHash
{
    using is_transparent = void;
    size_t operator()(const SimulationTableKey& key) const;
    size_t operator()(const SimulationTableKeyView& key) const;
};

struct SimulationTableKeyEqual
{
    using is_transparent = void;
    bool operator()(const SimulationTableKey& a, const SimulationTableKey& b) const;
    bool operator()(const SimulationTableKeyView& a, const SimulationTableKey& b) const;
    bool operator()(const SimulationTableKey& a, const SimulationTableKeyView& b) const;
};

/**
 * \brief Rows of one table, grouped by (component, output).
 *
 * The component and output names are stored once per key instead of once per row. Rows of a
 * key keep their insertion order. Writers emit the keys sorted (see sortedEntries()).
 */
class SimulationTable
{
public:
    using Rows = std::vector<SimulationTableRow>;
    using Entry = std::pair<const SimulationTableKey, Rows>;

    // Logically const for the producers that only hold a const table: the rows are a buffer
    // filled during a week and emptied by the writer.
    void addEntry(const SimulationTableEntry& entry) const;
    size_t rowCount() const;

    /// Empties the rows but keeps the keys and the memory of their lists for the next week.
    void clear() const;

    /// \brief Every key with at least one row, keys in ascending string order.
    /// Single-threaded sort of the keys only; rows are not moved.
    [[nodiscard]] std::vector<const Entry*> sortedEntries() const;

private:
    mutable std::
      unordered_map<SimulationTableKey, Rows, SimulationTableKeyHash, SimulationTableKeyEqual>
        rows_;
    mutable size_t rowCount_ = 0;
};
} // namespace Antares::IO::Outputs
