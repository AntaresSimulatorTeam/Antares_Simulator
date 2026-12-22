// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define BOOST_TEST_MODULE output folder

#define WIN32_LEAN_AND_MEAN

#include <cstdlib> // setenv
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include <boost/test/unit_test.hpp>

#include <antares/io/outputs/SimulationTablePath.h>
#include <antares/study/study.h>

// Test the generation of folder output names
// We expect something like outputRoot/20221230-0914eco-test
// If the directory/archive already exists, then fall back to outputRoot/20221230-0914eco-test-2,
// etc.

using namespace Antares::Data;
namespace fs = std::filesystem;

struct Fixture
{
    Fixture(const Fixture& f) = delete;
    Fixture(const Fixture&& f) = delete;
    Fixture& operator=(const Fixture& f) = delete;
    Fixture& operator=(const Fixture&& f) = delete;

    Fixture():
        outputRoot(fs::temp_directory_path() / "output")
    {
        // We need to set a 0 offset in the timezone. Otherwise, function
        // DateTime::TimestampToString (a wrapper around ::strftime) will add 1 or 2 hours. We don't
        // want this. See https://users.pja.edu.pl/~jms/qnx/help/watcom/clibref/global_data.html
#ifdef YUNI_OS_MSVC
        _putenv_s("TZ", "GMT");
#else
        setenv("TZ", "GMT", 1);
#endif
        // Create outputRoot / output
        fs::create_directory(outputRoot);
    }

    ~Fixture()
    {
        // Clean up our mess to avoid side-effects
        fs::remove_all(outputRoot);
    }

    fs::path outputRoot;
};

BOOST_AUTO_TEST_SUITE(s)

BOOST_FIXTURE_TEST_CASE(economy_legacyfiles_emptylabel, Fixture)
{
    SimulationMode mode = SimulationMode::Economy;
    ResultFormat fmt = legacyFilesDirectories;
    const std::string label = "";
    const time_t startTime = 1;
    const fs::path expectedOutput = outputRoot / "19700101-0000eco";
    const fs::path actualOutput = StudyCreateOutputPath(mode,
                                                        fmt,
                                                        outputRoot,
                                                        label,
                                                        *localtime(&startTime));
    BOOST_CHECK_EQUAL(actualOutput, expectedOutput);
}

BOOST_FIXTURE_TEST_CASE(economy_legacyfiles_label_now, Fixture)
{
    SimulationMode mode = SimulationMode::Economy;
    ResultFormat fmt = legacyFilesDirectories;
    const std::string label = "test";
    const time_t startTime = 1672391667;
    const fs::path expectedOutput = outputRoot / "20221230-0914eco-test";
    const fs::path actualOutput = StudyCreateOutputPath(mode,
                                                        fmt,
                                                        outputRoot,
                                                        label,
                                                        *localtime(&startTime));
    BOOST_CHECK_EQUAL(actualOutput, expectedOutput);
}

BOOST_FIXTURE_TEST_CASE(adequacy_legacyfiles_label_now, Fixture)
{
    SimulationMode mode = SimulationMode::Adequacy;
    ResultFormat fmt = legacyFilesDirectories;
    const std::string label = "test";
    const time_t startTime = 1672391667;
    const fs::path expectedOutput = outputRoot / "20221230-0914adq-test";
    const fs::path actualOutput = StudyCreateOutputPath(mode,
                                                        fmt,
                                                        outputRoot,
                                                        label,
                                                        *localtime(&startTime));
    BOOST_CHECK_EQUAL(actualOutput, expectedOutput);

    fs::create_directory(outputRoot / "20221230-0914adq-test");
    const fs::path expectedOutput_suffix = outputRoot / "20221230-0914adq-test-2";
    const fs::path actualOutput_suffix = StudyCreateOutputPath(mode,
                                                               fmt,
                                                               outputRoot,
                                                               label,
                                                               *localtime(&startTime));
    BOOST_CHECK_EQUAL(actualOutput_suffix, expectedOutput_suffix);
}

BOOST_FIXTURE_TEST_CASE(adequacy_zip_label_now, Fixture)
{
    SimulationMode mode = SimulationMode::Adequacy;
    ResultFormat fmt = zipArchive;
    const std::string label = "test";
    const time_t startTime = 1672391667;
    const fs::path expectedOutput = outputRoot / "20221230-0914adq-test";
    const fs::path actualOutput = StudyCreateOutputPath(mode,
                                                        fmt,
                                                        outputRoot,
                                                        label,
                                                        *localtime(&startTime));
    BOOST_CHECK_EQUAL(actualOutput, expectedOutput);

    std::ofstream zip_file(outputRoot / "20221230-0914adq-test.zip");
    zip_file << "I am a zip file. Well, not really.";

    const fs::path expectedOutput_suffix = outputRoot / "20221230-0914adq-test-2.zip";
    const fs::path actualOutput_suffix = StudyCreateOutputPath(mode,
                                                               fmt,
                                                               outputRoot,
                                                               label,
                                                               *localtime(&startTime));
    BOOST_CHECK_EQUAL(actualOutput_suffix, expectedOutput_suffix);
}

BOOST_FIXTURE_TEST_CASE(prepare_output_does_not_create_the_simulation_tables_folder, Fixture)
{
    // The folder is created with the first table written, so a run stopped at load
    // (e.g. by the calendar checks) leaves no simulation-tables folder.
    auto study = std::make_unique<Study>();
    study->folder = outputRoot;
    study->parameters.outputSelection = OutputSelection{OutputSelection::SimulationTable};

    study->prepareOutput();

    BOOST_CHECK(
      !fs::exists(Antares::IO::Outputs::simulationTableOutputDirectory(study->folderOutput)));
}

BOOST_FIXTURE_TEST_CASE(prepare_output_creates_the_output_folder_for_zipped_simulation_tables,
                        Fixture)
{
    auto study = std::make_unique<Study>();
    study->folder = outputRoot;
    study->parameters.outputSelection = OutputSelection{OutputSelection::SimulationTable};
    study->parameters.resultFormat = zipArchive;

    study->prepareOutput();

    BOOST_CHECK(fs::is_directory(study->folderOutput));
}

BOOST_AUTO_TEST_SUITE_END()
