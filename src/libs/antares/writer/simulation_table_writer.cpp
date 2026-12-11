// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/writer/simulation_table_writer.h"

#include <filesystem>
#include <optional>
#include <stdexcept>
#include <utility>

#include "antares/io/outputs/SimulationTable.h"
#include "antares/logs/logs.h"

// Arrow / Parquet
#include <arrow/api.h>
#include <arrow/csv/writer.h>
#include <arrow/io/api.h>
#include <arrow/ipc/writer.h>
#include <parquet/arrow/writer.h>

#include "private/parquet_arrow_utils.h"

namespace fs = std::filesystem;

namespace Antares::Writer
{

namespace
{

template<typename Builder, typename T>
void appendOptional(Builder& builder, const std::optional<T>& value)
{
    throwOnStatusKO(value ? builder.Append(*value) : builder.AppendNull());
}

/// Rows are written key by key, keys sorted, each key's rows in insertion order.
std::shared_ptr<arrow::Table> makeArrowTable(const IO::Outputs::SimulationTable& simuTable)
{
    arrow::UInt32Builder block, absoluteTimeIndex, blockTimeIndex, scenarioIndex;
    arrow::LargeStringBuilder component, output, basisStatus;
    arrow::DoubleBuilder value;

    for (const auto* entry: simuTable.sortedEntries())
    {
        const auto& [key, rows] = *entry;
        for (const auto& row: rows)
        {
            throwOnStatusKO(block.Append(row.block));
            throwOnStatusKO(component.Append(key.component));
            throwOnStatusKO(output.Append(key.output));
            appendOptional(absoluteTimeIndex, row.absolute_time_index);
            appendOptional(blockTimeIndex, row.block_time_index);
            throwOnStatusKO(scenarioIndex.Append(row.scenario_index));
            appendOptional(value, row.value);
            appendOptional(basisStatus,
                           row.status
                             ? std::make_optional(LinearProblem::Api::StatusToString(row.status))
                             : std::nullopt);
        }
    }

    auto schema = arrow::schema({arrow::field("block", arrow::uint32()),
                                 arrow::field("component", arrow::large_utf8()),
                                 arrow::field("output", arrow::large_utf8()),
                                 arrow::field("absolute_time_index", arrow::uint32()),
                                 arrow::field("block_time_index", arrow::uint32()),
                                 arrow::field("scenario_index", arrow::uint32()),
                                 arrow::field("value", arrow::float64()),
                                 arrow::field("basis_status", arrow::large_utf8())});
    return arrow::Table::Make(schema,
                              {throwOnResultKO(block.Finish()),
                               throwOnResultKO(component.Finish()),
                               throwOnResultKO(output.Finish()),
                               throwOnResultKO(absoluteTimeIndex.Finish()),
                               throwOnResultKO(blockTimeIndex.Finish()),
                               throwOnResultKO(scenarioIndex.Finish()),
                               throwOnResultKO(value.Finish()),
                               throwOnResultKO(basisStatus.Finish())});
}

[[nodiscard]] std::filesystem::path replaceExtension(const std::filesystem::path& filePath,
                                                     TableFormat tableFormat)
{
    auto adjustedPath = filePath;
    adjustedPath.replace_extension(tableFormat == TableFormat::CSV ? ".csv" : ".parquet");
    return adjustedPath;
}

std::shared_ptr<parquet::WriterProperties> parquetWriterProperties()
{
    return parquet::WriterProperties::Builder()
      .compression(arrow::Compression::ZSTD)
      ->compression_level(2)
      ->data_pagesize(2 * 1024 * 1024)
      ->write_batch_size(256 * 1024)
      ->version(parquet::ParquetVersion::PARQUET_2_6)
      ->build();
}

arrow::csv::WriteOptions csvWriteOptions()
{
    auto csv_options = arrow::csv::WriteOptions::Defaults();
    csv_options.quoting_style = arrow::csv::QuotingStyle::None;
    csv_options.quoting_header = arrow::csv::QuotingStyle::None;
    csv_options.null_string = "None";
    return csv_options;
}

constexpr int64_t parquetChunkSize = 1024 * 1024;

void createParentDirectories(const fs::path& file)
{
    auto p = file.parent_path();
    if (!p.empty())
    {
        std::error_code ec;
        std::filesystem::create_directories(p, ec);
    }
}

} // anonymous namespace

SimulationTableWriter::SimulationTableWriter(const std::filesystem::path& filePath,
                                             TableFormat tableFormat):
    output_file_(replaceExtension(filePath, tableFormat)),
    table_format_(tableFormat)
{
    createParentDirectories(output_file_);
}

void SimulationTableWriter::writeParquet(const fs::path& file_path,
                                         const IO::Outputs::SimulationTable& simuTable) const
{
    auto table = makeArrowTable(simuTable);

    // Open output file
    auto outfile = throwOnResultKO(arrow::io::FileOutputStream::Open(file_path.string()));

    // Configure Parquet writer properties
    auto writer_props = parquetWriterProperties();

    auto arrow_props = parquet::ArrowWriterProperties::Builder().store_schema()->build();

    // Write as Parquet
    throwOnStatusKO(parquet::arrow::WriteTable(*table,
                                               arrow::default_memory_pool(),
                                               outfile,
                                               parquetChunkSize,
                                               writer_props,
                                               arrow_props));
}

void SimulationTableWriter::writeCsv(const fs::path& file_path,
                                     const IO::Outputs::SimulationTable& simuTable) const
{
    auto table = makeArrowTable(simuTable);

    // Configure CSV writer options
    auto csv_options = csvWriteOptions();

    // Open output file
    auto outfile = throwOnResultKO(arrow::io::FileOutputStream::Open(file_path.string()));

    // Write as CSV
    throwOnStatusKO(arrow::csv::WriteCSV(*table, csv_options, outfile.get()));
}

void SimulationTableWriter::writeTable(const IO::Outputs::SimulationTable& simuTable) const
{
    switch (table_format_)
    {
    case TableFormat::Parquet:
        writeParquet(output_file_, simuTable);
        break;
    case TableFormat::CSV:
        writeCsv(output_file_, simuTable);
        break;
    default:
        throw std::invalid_argument("SimulationTableWriter: unknown table format");
    }
}

// ---------------------------------------------------------------------------
// StreamingSimulationTableWriter
// ---------------------------------------------------------------------------

struct StreamingSimulationTableWriter::Impl
{
    struct ParquetWriterImpl;
    struct CSVWriterImpl;

    virtual ~Impl() = default;
    virtual void WriteTable(const arrow::Table& table) = 0;
    virtual void Close() = 0;

    static std::unique_ptr<Impl> Create(TableFormat tableFormat, const fs::path& outputFile);
};

struct StreamingSimulationTableWriter::Impl::ParquetWriterImpl final
    : StreamingSimulationTableWriter::Impl
{
    explicit ParquetWriterImpl(fs::path outputFile):
        output_file_(std::move(outputFile))
    {
    }

    void WriteTable(const arrow::Table& table) override
    {
        if (!writer_)
        {
            auto outfile = throwOnResultKO(
              arrow::io::FileOutputStream::Open(output_file_.string()));
            auto writer = throwOnResultKO(parquet::arrow::FileWriter::Open(
              *table.schema(),
              arrow::default_memory_pool(),
              outfile,
              parquetWriterProperties(),
              parquet::ArrowWriterProperties::Builder().store_schema()->build()));
            outfile_ = std::move(outfile);
            writer_ = std::move(writer);
        }

        // One row group per call
        throwOnStatusKO(writer_->WriteTable(table, parquetChunkSize));
    }

    void Close() override
    {
        auto writer = std::move(writer_);
        auto outfile = std::move(outfile_);
        if (writer)
        {
            throwOnStatusKO(writer->Close());
        }
        if (outfile)
        {
            throwOnStatusKO(outfile->Close());
        }
    }

private:
    fs::path output_file_;
    std::shared_ptr<arrow::io::FileOutputStream> outfile_;
    std::unique_ptr<parquet::arrow::FileWriter> writer_;
};

struct StreamingSimulationTableWriter::Impl::CSVWriterImpl final
    : StreamingSimulationTableWriter::Impl
{
    explicit CSVWriterImpl(fs::path outputFile):
        output_file_(std::move(outputFile))
    {
    }

    void WriteTable(const arrow::Table& table) override
    {
        if (!writer_)
        {
            auto outfile = throwOnResultKO(
              arrow::io::FileOutputStream::Open(output_file_.string()));
            auto writer = throwOnResultKO(
              arrow::csv::MakeCSVWriter(outfile, table.schema(), csvWriteOptions()));
            outfile_ = std::move(outfile);
            writer_ = std::move(writer);
        }

        throwOnStatusKO(writer_->WriteTable(table));
    }

    void Close() override
    {
        auto writer = std::move(writer_);
        auto outfile = std::move(outfile_);
        if (writer)
        {
            throwOnStatusKO(writer->Close());
        }
        if (outfile)
        {
            throwOnStatusKO(outfile->Close());
        }
    }

private:
    fs::path output_file_;
    std::shared_ptr<arrow::io::FileOutputStream> outfile_;
    std::shared_ptr<arrow::ipc::RecordBatchWriter> writer_;
};

std::unique_ptr<StreamingSimulationTableWriter::Impl> StreamingSimulationTableWriter::Impl::Create(
  TableFormat tableFormat,
  const fs::path& outputFile)
{
    switch (tableFormat)
    {
    case TableFormat::Parquet:
        return std::make_unique<ParquetWriterImpl>(outputFile);
    case TableFormat::CSV:
        return std::make_unique<CSVWriterImpl>(outputFile);
    default:
        throw std::invalid_argument("StreamingSimulationTableWriter: unknown table format");
    }
}

StreamingSimulationTableWriter::StreamingSimulationTableWriter(const fs::path& filePath,
                                                               TableFormat tableFormat):
    output_file_(replaceExtension(filePath, tableFormat)),
    impl_(Impl::Create(tableFormat, output_file_))
{
    createParentDirectories(output_file_);
}

StreamingSimulationTableWriter::~StreamingSimulationTableWriter()
{
    try
    {
        close();
    }
    catch (const std::exception& e)
    {
        logs.error() << "Failed to finalize simulation table file '" << output_file_
                     << "': " << e.what();
    }
    catch (...)
    {
        logs.error() << "Failed to finalize simulation table file '" << output_file_
                     << "': unknown exception";
    }
}

StreamingSimulationTableWriter::StreamingSimulationTableWriter(StreamingSimulationTableWriter&&)
  = default;
StreamingSimulationTableWriter& StreamingSimulationTableWriter::operator=(
  StreamingSimulationTableWriter&&)
  = default;

void StreamingSimulationTableWriter::append(const IO::Outputs::SimulationTable& simuTable)
{
    if (!impl_)
    {
        throw std::logic_error("StreamingSimulationTableWriter: cannot append after move");
    }
    if (simuTable.rowCount() == 0)
    {
        return;
    }

    auto table = makeArrowTable(simuTable);
    impl_->WriteTable(*table);
}

void StreamingSimulationTableWriter::close()
{
    if (!impl_)
    {
        return;
    }
    impl_->Close();
}

} // namespace Antares::Writer
