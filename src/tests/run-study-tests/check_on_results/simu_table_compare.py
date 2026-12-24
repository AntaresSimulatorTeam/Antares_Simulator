import csv
from decimal import Decimal, InvalidOperation
from pathlib import Path

from check_on_results.check_general import check_interface
from check_decorators.print_name import printNameDecorator
from utils.assertions import check
from utils.find_reference import find_reference_folder
from utils.find_output import find_dated_output_folder


TABLE_COLUMNS = (
    "block", "component", "output", "absolute_time_index",
    "block_time_index", "scenario_index", "value", "basis_status",
)
TABLE_COLUMN_COUNT = len(TABLE_COLUMNS)
RELATIVE_TOLERANCE = Decimal("1e-4")
ABSOLUTE_TOLERANCE = Decimal("1e-6")


def check_row_size(row: list[str]):
    if len(row) != TABLE_COLUMN_COUNT:
        raise ValueError(f"Invalid simulation table row: expected {TABLE_COLUMN_COUNT} fields, "
                         f"got {len(row)}")


def retrieve_value(row: list[str]) -> Decimal | None:
    if row[6] == "None":
        return None

    try:
        value = Decimal(row[6])
    except InvalidOperation as exc:
        raise ValueError(f"Invalid value: {row[6]!r}") from exc
    if not value.is_finite():
        raise ValueError(f"Non-finite value: {row[6]!r}")
    return value


def check_header_conformity(header: list[str] | None, path):
    if header != list(TABLE_COLUMNS):
        raise ValueError(f"Invalid simulation table header in {path}: {header!r}; "
                         f"expected {list(TABLE_COLUMNS)!r}")


def read_table_rows(path):
    with path.open(newline="", encoding="utf-8") as file:
        reader = csv.reader(file, strict=True)
        try:
            header = next(reader, None)
            check_header_conformity(header, path)

            for row in reader:
                try:
                    check_row_size(row)
                    value = retrieve_value(row)
                except ValueError as exc:
                    raise ValueError(f"{exc} in {path} at line {reader.line_num}") from exc

                # Return tuple of (all but value, value, line number)
                yield tuple(row[:6] + row[7:]), value, reader.line_num

        except csv.Error as exc:
            raise ValueError(f"Invalid CSV in {path} at line {reader.line_num}: {exc}") from exc
        except UnicodeError as exc:
            raise ValueError(f"Invalid UTF-8 in {path}: {exc}") from exc


def compare_table_files(reference_file, simulation_file):
    map_rows_to_values = {}
    for all_but_value, value, line_nb in read_table_rows(simulation_file):
        if all_but_value in map_rows_to_values:
            raise ValueError(f"Duplicate simulation table key in {simulation_file} at line "
                             f"{line_nb}: fields={all_but_value!r}")
        map_rows_to_values[all_but_value] = value

    for ref_all_but_value, ref_value, line_nb in read_table_rows(reference_file):
        check(ref_all_but_value in map_rows_to_values,
            f"No matching row for {reference_file} at line {line_nb} in {simulation_file}: "
            f"fields={ref_all_but_value!r}, value={ref_value!r}")

        simulation_value = map_rows_to_values[ref_all_but_value]

        if simulation_value is None or ref_value is None:
            values_match = simulation_value is None and ref_value is None
        else:
            values_match = (abs(simulation_value - ref_value)
                            <= max(ABSOLUTE_TOLERANCE, RELATIVE_TOLERANCE * abs(ref_value)))

        check(values_match,
            f"Value mismatch for row {ref_all_but_value}: expected {ref_value}, got {simulation_value}")


@printNameDecorator
class simu_table_compare(check_interface):
    def __init__(self, study_path):
        super().__init__(study_path)
        self.ref_folder = find_reference_folder(self.study_path)

    def run(self):
        ref_simulation_folder = Path(self.ref_folder) / 'simulation-tables'
        path_to_output = find_dated_output_folder(self.study_path)
        simulation_folder = path_to_output / 'simulation-tables'

        reference_files = sorted(ref_simulation_folder.rglob("simulation-table-*-optim-nb-*.csv"))
        check(reference_files, f"No simulation table files found in {ref_simulation_folder}")

        for reference_file in reference_files:
            simulation_file = simulation_folder / reference_file.relative_to(ref_simulation_folder)
            check(simulation_file.is_file(), f"Missing simulation table file {simulation_file}")
            compare_table_files(reference_file, simulation_file)

    def name(self):
        return "simulation table compare"
