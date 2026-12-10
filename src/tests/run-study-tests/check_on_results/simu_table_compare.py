import csv
from _csv import Reader
from bisect import bisect_left
from decimal import Decimal, InvalidOperation, MAX_EMAX, MIN_EMIN, localcontext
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


def read_table_rows(path):
    with path.open(newline="", encoding="utf-8") as file:
        reader = csv.reader(file, strict=True)
        try:
            header = next(reader, None)
            check_header_conformity(header, path)

            for row in reader:
                check_row_size(path, reader, row)
                try:
                    value = Decimal(row[6])
                except InvalidOperation as exc:
                    raise ValueError(f"Invalid value in {path} at line {reader.line_num}: "
                                     f"{row[6]!r}") from exc
                if not value.is_finite():
                    raise ValueError(f"Non-finite value in {path} at line {reader.line_num}: "
                                     f"{row[6]!r}")
                yield tuple(row[:6] + row[7:]), value, reader.line_num

        except csv.Error as exc:
            raise ValueError(f"Invalid CSV in {path} at line {reader.line_num}: {exc}") from exc
        except UnicodeError as exc:
            raise ValueError(f"Invalid UTF-8 in {path}: {exc}") from exc


def check_row_size(path, reader: Reader, row: list[str]):
    if len(row) != TABLE_COLUMN_COUNT:
        raise ValueError(f"Invalid simulation table row in {path} at line "
                         f"{reader.line_num}: expected {TABLE_COLUMN_COUNT} fields, "
                         f"got {len(row)}")


def check_header_conformity(header: list[str] | None, path):
    if header != list(TABLE_COLUMNS):
        raise ValueError(f"Invalid simulation table header in {path}: {header!r}; "
                         f"expected {list(TABLE_COLUMNS)!r}")


def compare_table_files(reference_file, simulation_file):
    simulation_values = {}
    for key, value, _ in read_table_rows(simulation_file):
        simulation_values.setdefault(key, []).append(value)
    for values in simulation_values.values():
        values.sort()

    for key, reference_value, line in read_table_rows(reference_file):
        values = simulation_values.get(key, [])
        position = bisect_left(values, reference_value)
        candidates = values[max(0, position - 1):position + 1]
        with localcontext() as context:
            context.Emax = MAX_EMAX
            context.Emin = MIN_EMIN
            context.prec = max(
                28,
                len(reference_value.as_tuple().digits) + 5,
                *(len(value.as_tuple().digits) + 5 for value in candidates),
            )
            check(
                any(abs(value - reference_value) <= RELATIVE_TOLERANCE * abs(reference_value)
                    for value in candidates),
                f"No matching row for {reference_file} at line {line} in {simulation_file}: "
                f"fields={key!r}, value={reference_value!r}, nearest values={candidates!r}",
            )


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
