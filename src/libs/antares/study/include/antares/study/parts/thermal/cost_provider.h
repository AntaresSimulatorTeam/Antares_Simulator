// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <array>
#include <vector>

namespace Antares::Data
{
class CostProvider
{
public:
    virtual ~CostProvider() = default;
    virtual double getOperatingCost(unsigned int serieIndex, unsigned int hourInTheYear) const = 0;
    virtual double getMarketBidCost(unsigned int hourInTheYear, unsigned int year) const = 0;
};

class ThermalCluster;

class ConstantCostProvider final: public CostProvider
{
public:
    explicit ConstantCostProvider(const ThermalCluster& cluster);
    ~ConstantCostProvider() override = default;
    double getOperatingCost(unsigned int serieIndex, unsigned int hourInTheYear) const override;
    double getMarketBidCost(unsigned int hourInTheYear, unsigned int year) const override;

private:
    const ThermalCluster& cluster;
};

class ScenarizedCostProvider final: public CostProvider
{
public:
    explicit ScenarizedCostProvider(const ThermalCluster& cluster);
    ~ScenarizedCostProvider() override = default;
    double getOperatingCost(unsigned int serieIndex, unsigned int hourInTheYear) const override;
    double getMarketBidCost(unsigned int hourInTheYear, unsigned int year) const override;

private:
    /*!
    ** \brief Production costs and market bids - Per Hour and per Time
    *Series
    */
    struct CostsTimeSeries
    {
        std::array<double, HOURS_PER_YEAR> productionCostTs;
        std::array<double, HOURS_PER_YEAR> marketBidCostTS;
    };

    void resizeCostTS();
    void ComputeMarketBidTS();
    void ComputeProductionCostTS();

    std::vector<CostsTimeSeries> costsTimeSeries;
    const ThermalCluster& cluster;
};
} // namespace Antares::Data
