// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/io/outputs/SimulationTable.h"

#include <algorithm>
#include <functional>

namespace Antares::IO::Outputs
{
size_t SimulationTableKeyHash::operator()(const SimulationTableKeyView& key) const
{
    const size_t h = std::hash<std::string_view>{}(key.component);
    return h
           ^ (std::hash<std::string_view>{}(key.output) + 0x9e3779b97f4a7c15ULL + (h << 6)
              + (h >> 2));
}

size_t SimulationTableKeyHash::operator()(const SimulationTableKey& key) const
{
    return (*this)(SimulationTableKeyView{key.component, key.output});
}

bool SimulationTableKeyEqual::operator()(const SimulationTableKey& a,
                                         const SimulationTableKey& b) const
{
    return a == b;
}

bool SimulationTableKeyEqual::operator()(const SimulationTableKeyView& a,
                                         const SimulationTableKey& b) const
{
    return a.component == b.component && a.output == b.output;
}

bool SimulationTableKeyEqual::operator()(const SimulationTableKey& a,
                                         const SimulationTableKeyView& b) const
{
    return (*this)(b, a);
}

void SimulationTable::addEntry(const SimulationTableEntry& entry) const
{
    const SimulationTableKeyView view{entry.component ? std::string_view(*entry.component)
                                                      : std::string_view("None"),
                                      entry.output};
    // The key strings are built only the first time the key is seen
    auto it = rows_.find(view);
    if (it == rows_.end())
    {
        it = rows_.try_emplace(SimulationTableKey{std::string(view.component), entry.output}).first;
    }
    it->second.push_back({.block = entry.block,
                          .scenario_index = entry.scenario_index,
                          .absolute_time_index = entry.absolute_time_index,
                          .block_time_index = entry.block_time_index,
                          .value = entry.value,
                          .status = entry.status});
    ++rowCount_;
}

size_t SimulationTable::rowCount() const
{
    return rowCount_;
}

void SimulationTable::clear() const
{
    // Keys are kept, and their lists keep their memory: the next week has the same keys
    for (auto& [key, rows]: rows_)
    {
        rows.clear();
    }
    rowCount_ = 0;
}

std::vector<const SimulationTable::Entry*> SimulationTable::sortedEntries() const
{
    std::vector<const Entry*> entries;
    entries.reserve(rows_.size());
    for (const auto& entry: rows_)
    {
        if (!entry.second.empty())
        {
            entries.push_back(&entry);
        }
    }
    // Sequential on purpose: no execution policy, the sort runs on the calling thread only
    std::ranges::sort(entries,
                      {},
                      [](const Entry* e) -> const SimulationTableKey& { return e->first; });
    return entries;
}
} // namespace Antares::IO::Outputs
