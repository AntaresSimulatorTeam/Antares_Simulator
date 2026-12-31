# Copyright 2007-2026, RTE (https://www.rte-france.com)
# SPDX-License-Identifier: MPL-2.0

"""Steps that modify the GEMS part (input/system.yml) of a hybrid study."""

from pathlib import Path

import yaml
from behave import given, then


def _system_file(context) -> Path:
    # 'the solver study path is a copy of "..."' sets context.tmp_workdir.
    assert hasattr(context, "tmp_workdir"), (
        "this step modifies input/system.yml; load the study with "
        '\'Given the solver study path is a copy of "..."\' so the change stays confined to '
        "a temporary copy"
    )
    return Path(context.study_path) / "input" / "system.yml"


def _find_component(system: dict, component_id: str) -> dict:
    for component in system["system"]["components"]:
        if component["id"] == component_id:
            return component
    raise AssertionError(f"No component '{component_id}' in system.yml")


def _parse_integer_strategy(strategy: str) -> dict:
    """'exact', 'relaxed', 'heuristic fast' or 'heuristic accurate'.

    The values are not checked here: Antares checks them when loading the study."""
    words = strategy.split()
    assert 1 <= len(words) <= 2, f"Unexpected integer strategy '{strategy}'"
    strategy_node = {"id": words[0]}
    if len(words) == 2:
        strategy_node["heuristic-id"] = words[1]
    return strategy_node


def _update_component(context, component_id: str, update) -> None:
    system_file = _system_file(context)
    system = yaml.safe_load(system_file.read_text(encoding="utf-8"))
    update(_find_component(system, component_id))
    system_file.write_text(yaml.safe_dump(system, sort_keys=False), encoding="utf-8")


@given('in system.yml, component "{component_id}" has integer strategy "{strategy}"')
def set_component_integer_strategy(context, component_id, strategy):
    _update_component(
        context,
        component_id,
        lambda component: component.update({"integer-strategy": _parse_integer_strategy(strategy)}),
    )


@given('in system.yml, component "{component_id}" uses model "{model}" with integer strategy "{strategy}"')
def set_component_model_and_integer_strategy(context, component_id, model, strategy):
    def update(component):
        component["model"] = model
        component["integer-strategy"] = _parse_integer_strategy(strategy)

    _update_component(context, component_id, update)


@given('the two-week hybrid Adequacy study has demand only in week two')
def configure_two_week_adequacy(context):
    assert hasattr(context, "tmp_workdir")
    context.sih.set_parameter_value("mode", "Adequacy", "general")
    context.sih.set_parameter_value("simulation.end", "14", "general")
    demand = context.study_path / "input" / "data-series" / "demand-ts.csv"
    demand.write_text("0\n" * 168 + "2000\n" * 168, encoding="utf-8")


@given('a three-week hybrid Adequacy study with a reservoir and a second-pass failure in week two')
def configure_adequacy_second_pass_failure(context):
    input_dir = _system_file(context).parent
    context.sih.set_parameter_value("mode", "Adequacy", "general")
    context.mode = "adequacy"
    context.sih.set_parameter_value("simulation.end", "21", "general")
    context.sih.set_parameter_value("year-by-year", "true", "general")
    context.sih.set_parameter_value("include-unfeasible-problem-behavior", "warning-dry", "general")
    (input_dir / "data-series" / "demand-ts.csv").write_text(
        "2000\n" * 168 + "2050\n" * 168 + "2000\n" * 168, encoding="utf-8"
    )
    hydro = input_dir / "hydro" / "hydro.ini"
    hydro.write_text(
        "[reservoir]\nnode = true\n[reservoir capacity]\nnode = 1000\n"
        "[use heuristic]\nnode = false\n[use water]\nnode = true\n", encoding="utf-8"
    )
    # Fix the starting stock. Inflow in the failed week makes its provisional end level
    # different from the last successful one, so the next week detects leaked state.
    reservoir = hydro.parent / "common" / "capacity" / "reservoir_node.txt"
    reservoir.write_text("0.5\t0.5\t0.5\n" * 365, encoding="utf-8")
    reservoir.with_name("waterValues_node.txt").write_text(
        ("\t".join(["0"] * 101) + "\n") * 365, encoding="utf-8"
    )
    (hydro.parent / "series" / "node" / "mod.txt").write_text(
        "0\n" * 7 + "10\n" * 7 + "0\n" * 351, encoding="utf-8"
    )


@then('the hourly reservoir level is 50%, 0%, and 50% in weeks one, two, and three')
def check_reservoir_after_failed_week(context):
    levels = context.soh.area_values_hourly("node", 1)["H. LEV"]["%"]
    assert len(levels) == 3 * 168
    for week, expected in enumerate((50, 0, 50)):
        weekly_levels = levels.iloc[week * 168 : (week + 1) * 168]
        assert (weekly_levels == expected).all(), f"Week {week + 1}: {weekly_levels.unique()}"


@then('optimization timings include all three weeks')
def check_optimization_timings(context):
    path = context.soh.output_dir() / "optimization" / "week-by-week" / "year_0.txt"
    rows = [line.split() for line in path.read_text(encoding="utf-8").splitlines()[1:]]
    assert [int(row[0]) for row in rows] == [0, 1, 2]


@given('the study has no GEMS system')
def remove_gems_system(context):
    system_file = _system_file(context)
    system_file.unlink()
    system_file.with_name("optim-config.yml").unlink()


@then('the solver skips the second week')
def assert_second_week_skipped(context):
    assert "Problem 0-0 solved" in context.logs_out
    assert "Problem 0-1 solved" not in context.logs_out


@given('the legacy area has 10 MW of day-ahead reserve')
def configure_legacy_day_ahead_reserve(context):
    reserve_file = _system_file(context).parent / "reserves" / "node.txt"
    reserve_file.write_text("0\t0\t0\t10\n" * 8760, encoding="utf-8")


@given('the fast thermal cluster has spinning reserve and derated availability')
def configure_fast_spinning_reserve(context):
    def update(component):
        parameters = {item["id"]: item for item in component["parameters"]}
        parameters["spinning"]["value"] = 20
        parameters["min_power_per_unit"]["value"] = 750
        parameters["cluster_max_generation"].update({"time-dependent": True, "value": "available-ts"})

    _update_component(context, "G", update)
    input_dir = context.study_path / "input"
    (input_dir / "data-series" / "available-ts.csv").write_text(
        "3000\n" * 11 + "2000\n" + "3000\n" * 156, encoding="utf-8"
    )
    (input_dir / "data-series" / "demand-ts.csv").write_text(
        "1500\n" * 12 + "2050\n" + "1500\n" * 155, encoding="utf-8"
    )
    library_file = input_dir / "model-libraries" / "thermal_variants_for_heuristic.yml"
    library = yaml.safe_load(library_file.read_text(encoding="utf-8"))
    fast = next(model for model in library["library"]["models"] if model["id"] == "thermal_fast")
    next(p for p in fast["parameters"] if p["id"] == "cluster_max_generation")["time-dependent"] = True
    library_file.write_text(yaml.safe_dump(library, sort_keys=False), encoding="utf-8")


@given('the reference fast heuristic uses effective thermal limits')
def bind_fast_effective_limits(context):
    system_file = _system_file(context)
    system = yaml.safe_load(system_file.read_text(encoding="utf-8"))
    for component in system["system"]["components"]:
        if not component["model"].endswith(".thermal_fast"):
            continue
        parameters = {p["id"]: p["value"] for p in component["parameters"]}
        effective_power = float(parameters["max_power_per_unit"]) * (1 - float(parameters["spinning"]) / 100)
        component["parameters"].append({
            "id": "effective_unit_power", "value": effective_power,
            "time-dependent": False, "scenario-dependent": False,
        })
    system_file.write_text(yaml.safe_dump(system, sort_keys=False), encoding="utf-8")

    input_dir = system_file.parent
    library_file = input_dir / "model-libraries" / "thermal_variants_for_heuristic.yml"
    library = yaml.safe_load(library_file.read_text(encoding="utf-8"))
    fast = next(model for model in library["library"]["models"] if model["id"] == "thermal_fast")
    fast["parameters"].append({"id": "effective_unit_power", "time-dependent": False, "scenario-dependent": False})
    library_file.write_text(yaml.safe_dump(library, sort_keys=False), encoding="utf-8")

    config_file = input_dir / "optim-config.yml"
    config = yaml.safe_load(config_file.read_text(encoding="utf-8"))
    model = next(model for model in config["models"] if model["id"].endswith(".thermal_fast"))
    bindings = {binding["heuristic-element"]: binding for binding in model["heuristics"][0]["inputs"]}
    bindings["cluster_max_generation"].update({"id": "generation_power", "type": "variable-upper-bound"})
    bindings["max_power_per_unit"]["id"] = "effective_unit_power"
    config_file.write_text(yaml.safe_dump(config, sort_keys=False), encoding="utf-8")


@given('the accurate thermal model has an additional 2050 MW generation constraint')
def constrain_accurate_generation(context):
    library_file = _system_file(context).parent / "model-libraries" / "thermal_variants_for_heuristic.yml"
    library = yaml.safe_load(library_file.read_text(encoding="utf-8"))
    thermal = next(model for model in library["library"]["models"] if model["id"] == "thermal")
    thermal["constraints"].append({"id": "hard_generation_limit", "expression": "generation_power <= 2050"})
    library_file.write_text(yaml.safe_dump(library, sort_keys=False), encoding="utf-8")
