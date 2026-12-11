import csv

import pytest

from check_on_results.simu_table_compare import (
    TABLE_COLUMNS,
    compare_table_files,
    simu_table_compare,
)


def row(value="10000", **changes):
    fields = dict(zip(TABLE_COLUMNS, (
        "block", "component", "output", "1", "2", "3", value, "basic",
    )))
    fields.update(changes)
    return [fields[column] for column in TABLE_COLUMNS]


def write_table(path, rows, header=TABLE_COLUMNS):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="", encoding="utf-8") as file:
        writer = csv.writer(file)
        writer.writerow(header)
        writer.writerows(rows)


@pytest.fixture
def table_files(tmp_path):
    return tmp_path / "reference.csv", tmp_path / "simulation.csv"


def test_contains_rows_in_any_order_and_reuses_matches(table_files):
    reference, simulation = table_files
    quoted = row("3", component="component, quoted")
    write_table(reference, [row(), quoted, row()])
    write_table(simulation, [row("10", block="extra"), quoted, row("10001")])
    compare_table_files(reference, simulation)


@pytest.mark.parametrize(("reference_value", "simulation_value", "matches"), [
    ("10000", "10001", True),
    ("10000", "9999", True),
    ("10000", "10001.001", False),
    ("-10000", "-9999", True),
    ("-10000", "-10001.001", False),
    ("0", "-0", True),
    ("0", "1e-100", False),
    ("0", "1e-1000", False),
    ("1", "1.0001", True),
    ("1", "1.00010000000000000000000000001", False),
    ("10000", "10001.00005", False),
])
def test_reference_relative_tolerance(table_files, reference_value, simulation_value, matches):
    reference, simulation = table_files
    write_table(reference, [row(reference_value)])
    write_table(simulation, [row(simulation_value)])
    if matches:
        compare_table_files(reference, simulation)
    else:
        with pytest.raises(AssertionError, match="No matching row"):
            compare_table_files(reference, simulation)


@pytest.mark.parametrize("second_value", ["10000", "9999.5"])
def test_duplicate_simulation_key_is_rejected(table_files, second_value):
    reference, simulation = table_files
    write_table(reference, [])
    write_table(simulation, [row("10000"), row(second_value)])
    with pytest.raises(ValueError, match="Duplicate simulation table key") as error:
        compare_table_files(reference, simulation)
    assert str(simulation) in str(error.value)
    assert "line 3" in str(error.value)


@pytest.mark.parametrize("column", [column for column in TABLE_COLUMNS if column != "value"])
def test_all_other_fields_must_match_exactly(table_files, column):
    reference, simulation = table_files
    write_table(reference, [row()])
    write_table(simulation, [row(**{column: "different"})])
    with pytest.raises(AssertionError, match="No matching row"):
        compare_table_files(reference, simulation)


def test_numeric_index_is_compared_as_text(table_files):
    reference, simulation = table_files
    write_table(reference, [row(absolute_time_index="01")])
    write_table(simulation, [row(absolute_time_index="1")])
    with pytest.raises(AssertionError, match="No matching row"):
        compare_table_files(reference, simulation)


def test_empty_reference_is_contained_in_valid_simulation(table_files):
    reference, simulation = table_files
    write_table(reference, [])
    write_table(simulation, [row()])
    compare_table_files(reference, simulation)


def test_empty_simulation_cannot_contain_nonempty_reference(table_files):
    reference, simulation = table_files
    write_table(reference, [row()])
    write_table(simulation, [])
    with pytest.raises(AssertionError, match="No matching row"):
        compare_table_files(reference, simulation)


@pytest.mark.parametrize("file_index", [0, 1])
@pytest.mark.parametrize("header", [
    TABLE_COLUMNS[:-1],
    TABLE_COLUMNS + ("extra",),
    tuple(reversed(TABLE_COLUMNS)),
    ("block",) + TABLE_COLUMNS[1:7] + ("block",),
])
def test_invalid_headers_are_rejected(table_files, file_index, header):
    reference, simulation = table_files
    for path in table_files:
        write_table(path, [])
    write_table(table_files[file_index], [], header=header)
    with pytest.raises(ValueError, match="Invalid simulation table header") as error:
        compare_table_files(reference, simulation)
    assert str(table_files[file_index]) in str(error.value)


@pytest.mark.parametrize("file_index", [0, 1])
@pytest.mark.parametrize(("invalid_row", "reason"), [
    (row()[:-1], "expected 8 fields, got 7"),
    (row() + ["extra"], "expected 8 fields, got 9"),
    (row("not-a-number"), "Invalid value: 'not-a-number'"),
    (row("nan"), "Non-finite value: 'nan'"),
    (row("inf"), "Non-finite value: 'inf'"),
    (row("-inf"), "Non-finite value: '-inf'"),
])
def test_invalid_rows_are_rejected(table_files, file_index, invalid_row, reason):
    reference, simulation = table_files
    for path in table_files:
        write_table(path, [row()])
    write_table(table_files[file_index], [invalid_row])
    with pytest.raises(ValueError) as error:
        compare_table_files(reference, simulation)
    assert str(table_files[file_index]) in str(error.value)
    assert "line 2" in str(error.value)
    assert reason in str(error.value)
    assert isinstance(error.value.__cause__, ValueError)
    assert reason in str(error.value.__cause__)


@pytest.mark.parametrize("file_index", [0, 1])
def test_malformed_csv_is_rejected(table_files, file_index):
    reference, simulation = table_files
    for path in table_files:
        write_table(path, [])
    with table_files[file_index].open("a", encoding="utf-8") as file:
        file.write('"unterminated\n')
    with pytest.raises(ValueError, match="Invalid CSV") as error:
        compare_table_files(reference, simulation)
    assert str(table_files[file_index]) in str(error.value)


@pytest.mark.parametrize("file_index", [0, 1])
def test_invalid_encoding_is_rejected(table_files, file_index):
    reference, simulation = table_files
    for path in table_files:
        write_table(path, [])
    table_files[file_index].write_bytes(b"\xff")
    with pytest.raises(ValueError, match="Invalid UTF-8") as error:
        compare_table_files(reference, simulation)
    assert str(table_files[file_index]) in str(error.value)


def test_invalid_extra_simulation_row_is_rejected(table_files):
    reference, simulation = table_files
    write_table(reference, [])
    write_table(simulation, [row(), row("nan", block="extra")])
    with pytest.raises(ValueError, match="Non-finite value"):
        compare_table_files(reference, simulation)


def test_run_matches_nested_reference_files(tmp_path):
    reference = tmp_path / "reference" / "simulation-tables"
    simulation = tmp_path / "output" / "dated" / "simulation-tables"
    for name in ("simulation-table-a-optim-nb-1.csv", "nested/simulation-table-b-optim-nb-2.csv"):
        write_table(reference / name, [row()])
        write_table(simulation / name, [row("10001"), row(block="extra")])
    simu_table_compare(tmp_path).run()


def test_run_reports_missing_simulation_file(tmp_path):
    reference = tmp_path / "reference" / "simulation-tables"
    (tmp_path / "output" / "dated").mkdir(parents=True)
    write_table(reference / "nested/simulation-table-a-optim-nb-1.csv", [row()])
    with pytest.raises(AssertionError, match="Missing simulation table file"):
        simu_table_compare(tmp_path).run()


def test_run_reports_missing_reference_files(tmp_path):
    (tmp_path / "reference").mkdir()
    (tmp_path / "output" / "dated").mkdir(parents=True)
    with pytest.raises(AssertionError, match="No simulation table files found"):
        simu_table_compare(tmp_path).run()
