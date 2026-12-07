// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define BOOST_TEST_MODULE "test marginal cost"
#define WIN32_LEAN_AND_MEAN

#include <limits>
#include <memory>

#include <boost/test/unit_test.hpp>

#include "antares/solver/variable/economy/links/marginalCost.h"

using namespace Antares::Solver::Variable;

namespace
{
constexpr double dual = 7.;
constexpr double missing = std::numeric_limits<double>::quiet_NaN();

struct Fixture
{
    Fixture():
        study(std::make_unique<Antares::Data::Study>()),
        state(*study)
    {
        study->parameters.simulationDays.first = 0;
        study->parameters.simulationDays.end = 7;
        study->parameters.nbYears = 1;
        study->maxNbYearsInParallel = 1;
        study->parameters.resetPlaylist(1);
        study->initializeRuntimeInfos();
        variable.initializeFromStudy(*study);
        variable.simulationBegin();

        link.index = 0;
        state.link = &link;
        state.year = 0;
        state.hourInTheYear = 192;
        state.hourInTheWeek = 24;
        state.problemeHebdo = &problem;
        problem.VariablesDualesDesContraintesDeNTC.resize(168);
        problem.VariablesDualesDesContraintesDeNTC[24].VariableDualeParInterconnexion = {dual};
        problem.ValeursDeNTC.resize(168);
        auto& ntc = problem.ValeursDeNTC[24];
        ntc.ValeurDuFlux = {0.};
        ntc.ValeurDeNTCOrigineVersExtremite = {0.};
        ntc.ValeurDeNTCExtremiteVersOrigine = {0.};
    }

    void check(double flow, double directCapacity, double indirectCapacity, double expected)
    {
        auto& ntc = problem.ValeursDeNTC[24];
        ntc.ValeurDuFlux[0] = flow;
        ntc.CapaciteEffectiveOrigineVersExtremite = {directCapacity};
        ntc.CapaciteEffectiveExtremiteVersOrigine = {indirectCapacity};
        variable.yearBegin(0, 0);
        variable.hourForEachLink(state, 0);
        BOOST_CHECK_EQUAL(variable.retrieveRawHourlyValuesForCurrentYear(0, 0)[192], expected);
    }

    std::unique_ptr<Antares::Data::Study> study;
    PROBLEME_HEBDO problem;
    State state;
    Antares::Data::AreaLink link;
    Economy::MarginalCost variable;
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(marginal_cost, Fixture)

BOOST_AUTO_TEST_CASE(effective_capacities_bound_the_congested_flows)
{
    // The legacy NTC is far above the flows: only the effective capacities can make the link
    // congested
    problem.ValeursDeNTC[24].ValeurDeNTCOrigineVersExtremite[0] = 1000.;
    problem.ValeursDeNTC[24].ValeurDeNTCExtremiteVersOrigine[0] = 1000.;
    check(60., 60., 80., dual);
    check(-80., 60., 80., dual);
    check(-60., 60., 80., 0.);
    check(0., 60., 80., 0.);
}

BOOST_AUTO_TEST_CASE(missing_effective_capacities_fall_back_to_legacy_ntc)
{
    problem.ValeursDeNTC[24].ValeurDeNTCOrigineVersExtremite[0] = 60.;
    problem.ValeursDeNTC[24].ValeurDeNTCExtremiteVersOrigine[0] = 90.;
    check(60., missing, missing, dual);
    check(-90., missing, missing, dual);
    check(50., missing, missing, 0.);
}

BOOST_AUTO_TEST_CASE(congestion_tolerance_is_one_thousandth_of_a_megawatt)
{
    check(60. - 5e-4, 60., 80., dual);
    check(60. - 2e-3, 60., 80., 0.);
    check(-80. + 5e-4, 60., 80., dual);
    check(-80. + 2e-3, 60., 80., 0.);
}

BOOST_AUTO_TEST_SUITE_END()
