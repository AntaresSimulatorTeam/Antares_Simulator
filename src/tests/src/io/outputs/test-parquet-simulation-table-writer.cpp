// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define BOOST_TEST_MODULE testing parquet writer
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

#include <boost/test/data/test_case.hpp>
#include <boost/test/unit_test.hpp>

// Arrow / Parquet
#include <arrow/api.h>
#include <arrow/io/api.h>
#include <parquet/arrow/reader.h>
#include <parquet/arrow/writer.h>
#include <parquet/exception.h>

#include "antares/io/outputs/SimulationTable.h"
#include "antares/optimisation/linear-problem-api/hasStatus.h"
#include "antares/writer/simulation_table_writer.h"

namespace fs = std::filesystem;
using namespace Antares::IO::Outputs;
using namespace Antares::LinearProblem::Api;

// =======================================================
// Reading a Parquet file into an Arrow table
// =======================================================
std::shared_ptr<arrow::Table> readParquet(const fs::path& file_path)
{
    std::shared_ptr<arrow::io::ReadableFile> infile;
    PARQUET_ASSIGN_OR_THROW(infile, arrow::io::ReadableFile::Open(file_path.string()));

    std::unique_ptr<parquet::arrow::FileReader> reader;
    PARQUET_ASSIGN_OR_THROW(reader, parquet::arrow::OpenFile(infile, arrow::default_memory_pool()));

    auto table_or = reader->ReadTable();
    if (!table_or.ok())
    {
        throw std::runtime_error(table_or.status().ToString());
    }
    return *table_or;
}

template<typename T>
std::shared_ptr<T> getColumn(const std::shared_ptr<arrow::Table>& table, int index)
{
    return std::static_pointer_cast<T>(table->column(index)->chunk(0));
}

struct OutputFileFixture
{
    OutputFileFixture():
        file_path(fs::temp_directory_path() / "my-output-file.parquet")
    {
        remove_if_exists();
    }

    ~OutputFileFixture()
    {
        remove_if_exists();
    }

    void remove_if_exists()
    {
        if (fs::exists(file_path))
        {
            fs::remove(file_path);
        }
    }

    fs::path file_path;
};

struct SimuTableFixture
{
    SimulationTable table;
    const std::nullopt_t none = std::nullopt;
    using enum MipBasisStatus;
};

SimulationTableEntry makeEntry(unsigned block,
                               std::optional<std::string> component,
                               std::string output,
                               std::optional<unsigned> absoluteTimeIndex,
                               std::optional<unsigned> blockTimeIndex,
                               unsigned scenarioIndex,
                               std::optional<double> value,
                               std::optional<MipBasisStatus> status)
{
    return SimulationTableEntry(
      ComponentOutputKey(std::move(component), std::move(output)),
      Sample(block, absoluteTimeIndex, blockTimeIndex, scenarioIndex, value, status));
}

struct LocalFixture: public OutputFileFixture, public SimuTableFixture
{
};

BOOST_FIXTURE_TEST_CASE(write_SimuTable_then_read_it_back___reading_fits, LocalFixture)
{
    // Arrange
    SimulationTableEntry entry = makeEntry(1,
                                           "component-1",
                                           "var-1",
                                           1,
                                           1,
                                           0,
                                           10.0,
                                           MipBasisStatus::BASIC);
    table.addEntry(entry);

    // Act
    Antares::Writer::SimulationTableWriter writer(file_path, Antares::Writer::TableFormat::Parquet);
    writer.writeTable(table);

    // Assert
    BOOST_CHECK(fs::exists(file_path));

    // Read back the table
    auto read_table = readParquet(file_path);
    BOOST_CHECK_EQUAL(read_table->num_rows(), 1);
    BOOST_CHECK_EQUAL(read_table->num_columns(), 8);

    // entry : block
    auto block = getColumn<arrow::UInt32Array>(read_table, 0);
    BOOST_CHECK_EQUAL(block->Value(0), entry.sample().block());

    // entry : component
    auto component = getColumn<arrow::LargeStringArray>(read_table, 1);
    BOOST_CHECK_EQUAL(component->Value(0), entry.componentOutputKey().component().value());
    BOOST_CHECK_EQUAL(read_table->schema()->field(1)->type()->id(), arrow::Type::LARGE_STRING);

    // entry : output
    auto output = getColumn<arrow::LargeStringArray>(read_table, 2);
    BOOST_CHECK_EQUAL(output->Value(0), entry.componentOutputKey().output());

    // entry : absolute_time_index
    auto abs_time = getColumn<arrow::UInt32Array>(read_table, 3);
    BOOST_CHECK_EQUAL(abs_time->Value(0), entry.sample().absoluteTimeIndex().value());

    // entry : block_time_index
    auto block_time = getColumn<arrow::UInt32Array>(read_table, 4);
    BOOST_CHECK_EQUAL(block_time->Value(0), entry.sample().blockTimeIndex().value());

    // entry : scenario_index
    auto scenario = getColumn<arrow::UInt32Array>(read_table, 5);
    BOOST_CHECK_EQUAL(scenario->Value(0), entry.sample().scenarioIndex());

    // entry : value
    auto value = getColumn<arrow::DoubleArray>(read_table, 6);
    BOOST_CHECK_EQUAL(value->Value(0), entry.sample().value().value());

    // entry : status
    auto status = getColumn<arrow::LargeStringArray>(read_table, 7);
    BOOST_CHECK_EQUAL(status->Value(0), StatusToString(entry.sample().status()));
}

BOOST_FIXTURE_TEST_CASE(write_table_with_many_empty_entries_then_read_it_back___read_fits,
                        LocalFixture)
{
    // Arrange
    SimulationTableEntry entry = makeEntry(1, none, "var-1", none, none, 0, none, none);
    table.addEntry(entry);

    // Act
    Antares::Writer::SimulationTableWriter writer(file_path, Antares::Writer::TableFormat::Parquet);
    writer.writeTable(table);

    // Assert
    BOOST_CHECK(fs::exists(file_path));

    // Read back the table
    auto read_table = readParquet(file_path);

    BOOST_CHECK_EQUAL(read_table->num_rows(), 1);
    BOOST_CHECK_EQUAL(read_table->num_columns(), 8);

    // entry : block
    auto block = getColumn<arrow::UInt32Array>(read_table, 0);
    BOOST_CHECK_EQUAL(block->Value(0), entry.sample().block());

    // entry : component
    auto component = getColumn<arrow::LargeStringArray>(read_table, 1);
    BOOST_CHECK(!component->IsValid(0));

    // entry : output
    auto output = getColumn<arrow::LargeStringArray>(read_table, 2);
    BOOST_CHECK_EQUAL(output->Value(0), entry.componentOutputKey().output());

    // entry : absolute_time_index
    auto abs_time = getColumn<arrow::UInt32Array>(read_table, 3);
    BOOST_CHECK(!abs_time->IsValid(0));

    // entry : block_time_index
    auto block_time = getColumn<arrow::UInt32Array>(read_table, 4);
    BOOST_CHECK(!block_time->IsValid(0));

    // entry : scenario_index
    auto scenario = getColumn<arrow::UInt32Array>(read_table, 5);
    BOOST_CHECK_EQUAL(scenario->Value(0), entry.sample().scenarioIndex());

    // entry : value
    auto value = getColumn<arrow::DoubleArray>(read_table, 6);
    BOOST_CHECK(!value->IsValid(0));

    // entry : status
    auto status = getColumn<arrow::LargeStringArray>(read_table, 7);
    BOOST_CHECK(!status->IsValid(0));
}

BOOST_FIXTURE_TEST_CASE(write_3_lines_table_then_read_it_back___read_fits, LocalFixture)
{
    // Arrange
    SimulationTableEntry line_0 = makeEntry(1, "c1", "var-1", 5, 5, 1, none, FREE);
    SimulationTableEntry line_1 = makeEntry(2, none, "var-2", 250, none, 4, 20., AT_LOWER_BOUND);
    SimulationTableEntry line_2 = makeEntry(3, "c3", "var-3", none, 101, 7, 30., none);

    table.addEntry(line_0);
    table.addEntry(line_1);
    table.addEntry(line_2);

    // Act
    Antares::Writer::SimulationTableWriter writer(file_path, Antares::Writer::TableFormat::Parquet);
    writer.writeTable(table);

    // Assert
    BOOST_CHECK(fs::exists(file_path));

    // Read back the table
    auto read_table = readParquet(file_path);

    BOOST_CHECK_EQUAL(read_table->num_rows(), 3);
    BOOST_CHECK_EQUAL(read_table->num_columns(), 8);

    // Rows are flattened by sorted (component, output): missing component first,
    // then "c1", then "c3".
    // column 0 (block):
    auto col_0 = getColumn<arrow::UInt32Array>(read_table, 0);
    BOOST_CHECK_EQUAL(col_0->Value(0), line_1.sample().block());
    BOOST_CHECK_EQUAL(col_0->Value(1), line_0.sample().block());
    BOOST_CHECK_EQUAL(col_0->Value(2), line_2.sample().block());

    // column 1 (component):
    auto col_1 = getColumn<arrow::LargeStringArray>(read_table, 1);
    BOOST_CHECK(!col_1->IsValid(0));
    BOOST_CHECK_EQUAL(col_1->Value(1), line_0.componentOutputKey().component().value());
    BOOST_CHECK_EQUAL(col_1->Value(2), line_2.componentOutputKey().component().value());

    // column 2 (output) :
    auto col_2 = getColumn<arrow::LargeStringArray>(read_table, 2);
    BOOST_CHECK_EQUAL(col_2->Value(0), line_1.componentOutputKey().output());
    BOOST_CHECK_EQUAL(col_2->Value(1), line_0.componentOutputKey().output());
    BOOST_CHECK_EQUAL(col_2->Value(2), line_2.componentOutputKey().output());

    // column 3 (absolute_time_index):
    auto col_3 = getColumn<arrow::UInt32Array>(read_table, 3);
    BOOST_CHECK_EQUAL(col_3->Value(0), line_1.sample().absoluteTimeIndex().value());
    BOOST_CHECK_EQUAL(col_3->Value(1), line_0.sample().absoluteTimeIndex().value());
    BOOST_CHECK(!col_3->IsValid(2));

    // column 4 (block_time_index):
    auto col_4 = getColumn<arrow::UInt32Array>(read_table, 4);
    BOOST_CHECK(!col_4->IsValid(0));
    BOOST_CHECK_EQUAL(col_4->Value(1), line_0.sample().blockTimeIndex().value());
    BOOST_CHECK_EQUAL(col_4->Value(2), line_2.sample().blockTimeIndex().value());

    // column 5 (scenario_index):
    auto col_5 = getColumn<arrow::UInt32Array>(read_table, 5);
    BOOST_CHECK_EQUAL(col_5->Value(0), line_1.sample().scenarioIndex());
    BOOST_CHECK_EQUAL(col_5->Value(1), line_0.sample().scenarioIndex());
    BOOST_CHECK_EQUAL(col_5->Value(2), line_2.sample().scenarioIndex());

    // column 6 (value):
    auto col_6 = getColumn<arrow::DoubleArray>(read_table, 6);
    BOOST_CHECK_EQUAL(col_6->Value(0), line_1.sample().value().value());
    BOOST_CHECK(!col_6->IsValid(1));
    BOOST_CHECK_EQUAL(col_6->Value(2), line_2.sample().value().value());

    // column 7 (status):
    auto col_7 = getColumn<arrow::LargeStringArray>(read_table, 7);
    BOOST_CHECK_EQUAL(col_7->Value(0), StatusToString(line_1.sample().status()));
    BOOST_CHECK_EQUAL(col_7->Value(1), StatusToString(line_0.sample().status()));
    BOOST_CHECK(!col_7->IsValid(2));
}
