# Copyright 2007-2026, RTE (https://www.rte-france.com)
# SPDX-License-Identifier: MPL-2.0

# Systematic legacy <-> Simulation Table equivalence checks.
#
# The legacy solver, run with --output=all, writes BOTH the historical
# mc-ind/<year>/... text tree AND the flat simulation table
# (simulation-table-<year>-optim-nb-<n>.csv). For the quantities the legacy
# weekly problem feeds into the table (via FillLegacySimulationTable /
# LegacyExtraOutputs / LegacyNameMapper) the two must agree.
#
# This module walks a declarative mapping table (LEGACY_TO_ST): for every study
# area / thermal cluster / short-term-storage cluster / link it builds the
# mc-ind hourly Series and the matching Simulation Table Series, then asserts
# they are equal within a per-mapping tolerance over every timestep the table
# covers. Nothing is compared against a frozen reference file, so the check
# keeps working while the table format still evolves.
#
# Notes / limitations baked in below:
#   * The final optimisation pass is authoritative: we read
#     simulation-table-<year>-optim-nb-2.csv when it exists (heuristic /
#     integer-fixing pass) and fall back to -optim-nb-1.csv for single-pass
#     studies. optim-nb-1 is the LP relaxation and diverges from mc-ind on
#     unit-commitment studies.
#   * mc-ind hourly columns are printed rounded, so tolerances are generous
#     (the Simulation Table carries full precision, not the mc-ind rounding).
#   * `actual_num_units_on` (ceil) is the one that matches mc-ind NODU; the raw
#     `num_units_on` LP value can be fractional.
#   * basis_status is never compared.

import configparser
from dataclasses import dataclass, field
from pathlib import Path
from typing import Callable, Optional

import numpy as np
import pandas as pd
import yaml
from behave import then

from common_steps.simulation_table_reader import (
    OutputFormat,
    make_simu_table_reader,
    simulation_table_directory,
)


# --------------------------------------------------------------------------- #
# Mapping table
# --------------------------------------------------------------------------- #

# source kinds
AREA_VALUES = "area_values"      # mc-ind/<y>/areas/<area>/values-hourly.txt
AREA_DETAILS = "area_details"    # mc-ind/<y>/areas/<area>/details-hourly.txt  (per thermal cluster)
AREA_STS = "area_sts"            # mc-ind/<y>/areas/<area>/details-STstorage-hourly.txt (per sts cluster)
LINK_VALUES = "link_values"      # mc-ind/<y>/links/<a> - <b>/values-hourly.txt
AREA_RESERVE_VALUES = "area_reserve_values"    # values-hourly.txt, per area reserve
AREA_RESERVE_THERMAL = "area_reserve_thermal"  # details-hourly.txt, per (thermal cluster, reserve)
AREA_RESERVE_STS = "area_reserve_sts"          # details-hourly.txt, per (sts cluster, reserve) — net participation
AREA_RESERVE_HYDRO = "area_reserve_hydro"      # details-hourly.txt, per area reserve — net participation


@dataclass(frozen=True)
class Mapping:
    key: str                       # short id, also the selector for the "<key>" step variant
    source: str
    mc_col: str                    # level-0 column name in the mc-ind file; may contain
                                    # {reserve_name} / {cluster} placeholders (AREA_RESERVE_* )
    st_output: str                 # `output` value in the simulation table; may contain a
                                    # {reserve_id} placeholder (AREA_RESERVE_* sources)
    st_component: str              # format string: {area} {cluster} {sts} {origin} {dest}
    mc_sub: Optional[str] = None   # level-1 column name; None -> first sub-column
    atol: float = 0.5
    rtol: float = 1e-3
    transform: Optional[Callable[[pd.Series], pd.Series]] = None  # applied to the mc-ind Series
    # True => derived from a dual; zero on weeks solved as MIP (duals not
    # extracted there). Kept as metadata / for the coverage doc; see
    # docs/developer-guide/simulation-table-e2e-coverage.md
    dual_derived: bool = False
    # Fast UC reconstructs units weekly, while mc-ind smooths them over the year.
    requires_accurate_uc: bool = False


LEGACY_TO_ST = [
    # ---- area balance level ------------------------------------------------ #
    Mapping("unsupplied_energy", AREA_VALUES, "UNSP. ENRG", "unsupplied_energy",
            "{area}", mc_sub="MWh"),
    Mapping("spilled_energy", AREA_VALUES, "SPIL. ENRG", "spilled_energy",
            "{area}", mc_sub="MWh"),
    Mapping("price", AREA_VALUES, "MRG. PRICE", "price",
            "{area}", mc_sub="Euro", atol=1e-2, rtol=1e-4, dual_derived=True),
    Mapping("actual_load", AREA_VALUES, "LOAD", "actual_load",
            "{area}_load", mc_sub="MWh"),

    # ---- thermal clusters ----------------------------------------------------#
    Mapping("generation_power", AREA_DETAILS, "{cluster}", "generation_power",
            "{area}_thermal_{cluster}", mc_sub="MWh"),
    # Legacy details are rounded to whole MWh / euros. A relative tolerance
    # would hide large absolute errors when scarcity prices drive up profit.
    Mapping("min_gen_power", AREA_DETAILS, "{cluster}", "min_gen_power",
            "{area}_thermal_{cluster}", mc_sub="MIN GEN - MWh", rtol=0.0),
    Mapping("profit", AREA_DETAILS, "{cluster}", "profit",
            "{area}_thermal_{cluster}", mc_sub="Profit - Euro", rtol=0.0, dual_derived=True),
    Mapping("actual_num_units_on", AREA_DETAILS, "{cluster}", "actual_num_units_on",
            "{area}_thermal_{cluster}", mc_sub="NODU", atol=0.5, rtol=0.0,
            requires_accurate_uc=True),

    # ---- short term storage ---------------------------------------------------#
    Mapping("sts_injection", AREA_STS, "{sts}", "injection_power",
            "{area}_short_term_storage_{sts}", mc_sub="P-injection - MW"),
    Mapping("sts_withdrawal", AREA_STS, "{sts}", "withdrawal_power",
            "{area}_short_term_storage_{sts}", mc_sub="P-withdrawal - MW"),
    Mapping("sts_level", AREA_STS, "{sts}", "level",
            "{area}_short_term_storage_{sts}", mc_sub="Levels - MWh"),

    # ---- links -------------------------------------------------------------- #
    Mapping("flow", LINK_VALUES, "FLOW LIN.", "flow",
            "{origin}@{dest}", mc_sub="MWh"),
    Mapping("abs_flow", LINK_VALUES, "FLOW LIN.", "abs_flow",
            "{origin}@{dest}", mc_sub="MWh", transform=lambda s: s.abs()),
    Mapping("minus_flow", LINK_VALUES, "FLOW LIN.", "minus_flow",
            "{origin}@{dest}", mc_sub="MWh", transform=lambda s: -s),
    Mapping("actual_loop_flow", LINK_VALUES, "LOOP FLOW", "actual_loop_flow",
            "{origin}@{dest}", mc_sub="MWh"),
    Mapping("abs_congestion_fee", LINK_VALUES, "CONG. FEE (ABS.)", "abs_congestion_fee",
            "{origin}@{dest}", mc_sub="Euro", atol=0.5, rtol=1e-3, dual_derived=True),
    Mapping("alg_congestion_fee", LINK_VALUES, "CONG. FEE (ALG.)", "alg_congestion_fee",
            "{origin}@{dest}", mc_sub="Euro", atol=0.5, rtol=1e-3, dual_derived=True),

    # ---- reserves ------------------------------------------------------------#
    # {reserve_name} is the reserve's display name (input/reserves/<area>/reserves.yml
    # "name" field), used in mc-ind captions. {reserve_id} is its lower-cased id, used
    # in the simulation table `output` names (LegacyNameMapper / opt_rename_problem).
    Mapping("spilled_energy_reserve", AREA_RESERVE_VALUES, "{reserve_name}_SPIL.",
            "spilled_energy_reserve_{reserve_id}", "{area}", mc_sub="MWh"),
    Mapping("unsupplied_energy_reserve", AREA_RESERVE_VALUES, "{reserve_name}_UNSP.",
            "unsupplied_energy_reserve_{reserve_id}", "{area}", mc_sub="MWh"),
    Mapping("units_on_reserve_power", AREA_RESERVE_THERMAL, "{reserve_name}_{cluster}",
            "units_on_reserve_power_{reserve_id}", "{area}_thermal_{cluster}",
            mc_sub="Reserve Participation Power - MWh"),
    Mapping("units_off_reserve_power", AREA_RESERVE_THERMAL, "{reserve_name}_{cluster}_off",
            "units_off_reserve_power_{reserve_id}", "{area}_thermal_{cluster}",
            mc_sub="Reserve Participation Power - MWh"),
    # STS/hydro only expose the net (signed release-minus-store) LP variable to
    # mc-ind — no separate release/store split like thermal's on/off units, so
    # this is the one comparable quantity (matches `reserve_power_<id>`, not
    # `reserve_released_power_<id>` / `reserve_stored_power_<id>`).
    Mapping("sts_reserve_power", AREA_RESERVE_STS, "{reserve_name}_{cluster}",
            "reserve_power_{reserve_id}", "{area}_short_term_storage_{cluster}",
            mc_sub="Reserve Participation Power - MWh"),
    Mapping("hydro_reserve_power", AREA_RESERVE_HYDRO, "{reserve_name}_Hydro",
            "reserve_power_{reserve_id}", "{area}_hydro_storage",
            mc_sub="Reserve Participation Power - MWh"),
]

MAPPING_BY_KEY = {m.key: m for m in LEGACY_TO_ST}
# Opt in only for studies where cyclic and year-continuous start-ups agree
# at week boundaries. In general they use different preceding hours.
MAPPING_BY_KEY["non_prop_cost"] = Mapping(
    "non_prop_cost", AREA_DETAILS, "{cluster}", "non_prop_cost",
    "{area}_thermal_{cluster}", mc_sub="NP Cost - Euro", rtol=0.0, requires_accurate_uc=True)


# --------------------------------------------------------------------------- #
# Study-structure enumeration (from the study input/ tree)
# --------------------------------------------------------------------------- #

def _ini_sections(path: Path) -> list:
    if not path.is_file():
        return []
    cp = configparser.ConfigParser()
    cp.optionxform = str
    try:
        cp.read(path, encoding="utf-8")
    except Exception:
        return []
    return list(cp.sections())


def _ini_cluster_id_names(path: Path) -> list:
    """(id, display name) pairs from a cluster list.ini.

    The section header is the cluster id, used everywhere in the simulation
    table (component names). mc-ind, on the other hand, captions columns with
    the cluster's `name` property (see e.g. DispatchablePlantByCluster_base.h
    `variableCaption = cluster->name()`), which can differ from the id in
    spacing/case. Fall back to the id when `name` is missing.
    """
    if not path.is_file():
        return []
    cp = configparser.ConfigParser()
    cp.optionxform = str
    try:
        cp.read(path, encoding="utf-8")
    except Exception:
        return []
    return [(section, cp.get(section, "name", fallback=section)) for section in cp.sections()]


def _areas(study_path: Path) -> list:
    f = study_path / "input" / "areas" / "list.txt"
    if not f.is_file():
        return []
    return [line.strip().lower() for line in f.read_text(encoding="utf-8").splitlines() if line.strip()]


def _thermal_clusters(study_path: Path, area: str) -> list:
    """(id, display name) pairs; see _ini_cluster_id_names."""
    return _ini_cluster_id_names(study_path / "input" / "thermal" / "clusters" / area / "list.ini")


def _sts_clusters(study_path: Path, area: str) -> list:
    """(id, display name) pairs; see _ini_cluster_id_names."""
    return _ini_cluster_id_names(study_path / "input" / "st-storage" / "clusters" / area / "list.ini")


def _links(study_path: Path, area: str) -> list:
    # input/links/<area>/properties.ini : one section per destination area
    return _ini_sections(study_path / "input" / "links" / area / "properties.ini")


def _unit_commitment_mode(study_path: Path) -> str:
    # strict=False: generaldata.ini repeats `select_var +` for thematic trimming,
    # which trips the default duplicate-option check.
    cp = configparser.ConfigParser(strict=False)
    cp.optionxform = str
    cp.read(study_path / "settings" / "generaldata.ini", encoding="utf-8")
    return cp.get("other preferences", "unit-commitment-mode", fallback="fast").strip().lower()


def _reserves(study_path: Path, area: str) -> list:
    """(display_name, id) pairs from input/reserves/<area>/reserves.yml.

    The id mirrors transformNameIntoID() (lower-cased name); good enough for the
    simple alnum/underscore reserve names used in the test studies.
    """
    f = study_path / "input" / "reserves" / area / "reserves.yml"
    if not f.is_file():
        return []
    try:
        data = yaml.safe_load(f.read_text(encoding="utf-8")) or {}
    except yaml.YAMLError:
        return []
    return [(r["name"], r["name"].strip().lower())
            for r in data.get("reserves", []) if r.get("name")]


# --------------------------------------------------------------------------- #
# Simulation table loading (final optimisation pass)
# --------------------------------------------------------------------------- #

def _load_final_pass_table(output_path: Path, year_index: int, stage: Optional[str] = None) -> pd.DataFrame:
    """Load the simulation table for one MC year.

    With no `stage`, prefer optim-nb-2 (heuristic / integer-fixing pass) and
    fall back to optim-nb-1 for single-pass studies: mc-ind reflects the
    solver's last-resolved-and-kept stage, and on a study that stops after the
    weekly LP (no adequacy patch, no peak-shaving carried over) that's
    optim-nb-2 or optim-nb-1.
    On a study where the adequacy patch or peak-shaving run and change the
    published numbers (e.g. a CSR study), mc-ind reflects *that* stage
    instead, so the caller must pass the stage explicitly
    (see `SIMULATION_TABLE_STAGES` in solver_steps.py).
    """
    table_directory = simulation_table_directory(output_path)
    if stage is not None:
        pattern = f"simulation-table-{year_index}-{stage}.csv"
        if any(table_directory.glob(pattern)):
            reader = make_simu_table_reader(output_path, OutputFormat.CSV, pattern)
            return reader()
        raise FileNotFoundError(f"No {pattern} in {table_directory}")

    for optim in (2, 1):
        pattern = f"simulation-table-{year_index}-optim-nb-{optim}.csv"
        if any(table_directory.glob(pattern)):
            reader = make_simu_table_reader(output_path, OutputFormat.CSV, pattern)
            return reader()
    raise FileNotFoundError(
        f"No simulation-table-{year_index}-optim-nb-*.csv in {table_directory}")


# --------------------------------------------------------------------------- #
# Core comparison
# --------------------------------------------------------------------------- #

def _mc_series(df: pd.DataFrame, col: str, sub: Optional[str]) -> Optional[pd.Series]:
    if col not in df.columns.get_level_values(0):
        return None
    block = df[col]
    if sub is not None:
        if sub not in block.columns:
            return None
        raw = block[sub]
    else:
        raw = block.iloc[:, 0]
    return pd.Series(pd.to_numeric(raw, errors="coerce").values,
                     index=range(len(raw)), dtype=float)


def _st_series(st: pd.DataFrame, component: str, output: str, year_index: int) -> Optional[pd.Series]:
    d = st[(st["component"] == component) & (st["output"] == output)]
    if d.empty:
        return None
    if "scenario_index" in d.columns:
        scoped = d[d["scenario_index"] == year_index]
        if not scoped.empty:
            d = scoped
    d = d.dropna(subset=["absolute_time_index"])
    if d.empty:
        return None
    s = d.set_index(d["absolute_time_index"].astype(int))["value"].astype(float)
    return s[~s.index.duplicated(keep="first")].sort_index()


@dataclass
class _Result:
    checked: list = field(default_factory=list)   # (mapping key, component)
    failures: list = field(default_factory=list)  # human readable strings


def _check_one(res: _Result, m: Mapping, component: str, mc: Optional[pd.Series],
               st: Optional[pd.Series], output: Optional[str] = None):
    if mc is None or st is None or len(st) == 0:
        return
    if m.transform is not None:
        mc = m.transform(mc)
    idx = [t for t in st.index if 0 <= t < len(mc)]
    if not idx:
        return
    a = st.reindex(idx).to_numpy()
    b = mc.reindex(idx).to_numpy()
    res.checked.append((m.key, component))
    close = np.isclose(a, b, atol=m.atol, rtol=m.rtol, equal_nan=True)
    if close.all():
        return
    bad = np.where(~close)[0]
    sample = ", ".join(
        f"t={idx[i]}: ST={a[i]:.6g} mc-ind={b[i]:.6g} (Δ={abs(a[i] - b[i]):.3g})"
        for i in bad[:5])
    res.failures.append(
        f"[{m.key}] component '{component}' output '{output or m.st_output}': "
        f"{len(bad)}/{len(idx)} timesteps differ (atol={m.atol}, rtol={m.rtol}). {sample}")


def _run_equivalence(context, year: int, only_key: Optional[str], stage: Optional[str] = None):
    assert getattr(context, "soh", None) is not None, "no solver output handler on context"
    study_path = Path(context.study_path)
    output_path = Path(context.output_path)
    year_index = year - 1  # mc-ind folders are 1-based, the table's scenario_index is 0-based

    assert context.soh.has_mc_ind_year(year), \
        f"mc-ind/{year:05d} not produced - run the solver with --output=all and year-by-year results"

    st = _load_final_pass_table(output_path, year_index, stage=stage)

    mappings = LEGACY_TO_ST if only_key is None else [MAPPING_BY_KEY[only_key]]
    if only_key is not None:
        assert only_key in MAPPING_BY_KEY, \
            f"unknown mapping key '{only_key}'. Known: {sorted(MAPPING_BY_KEY)}"

    res = _Result()
    areas = _areas(study_path)
    accurate_uc = _unit_commitment_mode(study_path) == "accurate"

    for m in mappings:
        if m.requires_accurate_uc and not accurate_uc:
            continue

        if m.source == AREA_VALUES:
            for area in areas:
                try:
                    df = context.soh.area_values_hourly(area, year)
                except AssertionError:
                    continue
                comp = m.st_component.format(area=area)
                _check_one(res, m, comp,
                           _mc_series(df, m.mc_col, m.mc_sub),
                           _st_series(st, comp, m.st_output, year_index))

        elif m.source == AREA_DETAILS:
            for area in areas:
                clusters = _thermal_clusters(study_path, area)
                if not clusters:
                    continue
                try:
                    df = context.soh.area_details_hourly(area, year)
                except AssertionError:
                    if only_key is not None:
                        raise
                    continue
                for cluster_id, cluster_name in clusters:
                    # Mirror SanitizeId for the table only. Legacy headers retain spaces.
                    comp = m.st_component.format(area=area, cluster=cluster_id).replace(" ", "_")
                    mc = _mc_series(df, m.mc_col.format(cluster=cluster_name), m.mc_sub)
                    series = _st_series(st, comp, m.st_output, year_index)
                    if only_key is not None:
                        # An explicit thermal check requires every cluster and hour in the fixture.
                        if mc is None or series is None or not series.index.equals(mc.index):
                            res.failures.append(f"[{m.key}] {comp}: missing or misaligned hourly data")
                            continue
                    _check_one(res, m, comp, mc, series)

        elif m.source == AREA_STS:
            for area in areas:
                clusters = _sts_clusters(study_path, area)
                if not clusters:
                    continue
                try:
                    df = context.soh.area_sts_details_hourly(area, year)
                except AssertionError:
                    continue
                for sts_id, sts_name in clusters:
                    comp = m.st_component.format(area=area, sts=sts_id)
                    _check_one(res, m, comp,
                               _mc_series(df, m.mc_col.format(sts=sts_name), m.mc_sub),
                               _st_series(st, comp, m.st_output, year_index))

        elif m.source == LINK_VALUES:
            for origin in areas:
                for dest in _links(study_path, origin):
                    dest_l = dest.lower()
                    try:
                        df = context.soh.link_values_hourly(f"{origin} - {dest_l}", year)
                    except AssertionError:
                        continue
                    first, second = sorted((origin, dest_l))
                    comp = m.st_component.format(origin=first, dest=second)
                    _check_one(res, m, comp,
                               _mc_series(df, m.mc_col, m.mc_sub),
                               _st_series(st, comp, m.st_output, year_index))

        elif m.source == AREA_RESERVE_VALUES:
            for area in areas:
                reserves = _reserves(study_path, area)
                if not reserves:
                    continue
                try:
                    df = context.soh.area_values_hourly(area, year)
                except AssertionError:
                    continue
                comp = m.st_component.format(area=area)
                for reserve_name, reserve_id in reserves:
                    mc_col = m.mc_col.format(reserve_name=reserve_name)
                    st_output = m.st_output.format(reserve_id=reserve_id)
                    _check_one(res, m, comp,
                               _mc_series(df, mc_col, m.mc_sub),
                               _st_series(st, comp, st_output, year_index),
                               output=st_output)

        elif m.source == AREA_RESERVE_THERMAL:
            for area in areas:
                reserves = _reserves(study_path, area)
                clusters = _thermal_clusters(study_path, area)
                if not reserves or not clusters:
                    continue
                try:
                    df = context.soh.area_details_hourly(area, year)
                except AssertionError:
                    continue
                for cluster_id, cluster_name in clusters:
                    comp = m.st_component.format(area=area, cluster=cluster_id)
                    for reserve_name, reserve_id in reserves:
                        mc_col = m.mc_col.format(reserve_name=reserve_name, cluster=cluster_name)
                        st_output = m.st_output.format(reserve_id=reserve_id)
                        _check_one(res, m, comp,
                                   _mc_series(df, mc_col, m.mc_sub),
                                   _st_series(st, comp, st_output, year_index),
                                   output=st_output)

        elif m.source == AREA_RESERVE_STS:
            for area in areas:
                reserves = _reserves(study_path, area)
                clusters = _sts_clusters(study_path, area)
                if not reserves or not clusters:
                    continue
                try:
                    df = context.soh.area_details_hourly(area, year)
                except AssertionError:
                    continue
                for cluster_id, cluster_name in clusters:
                    comp = m.st_component.format(area=area, cluster=cluster_id)
                    for reserve_name, reserve_id in reserves:
                        mc_col = m.mc_col.format(reserve_name=reserve_name, cluster=cluster_name)
                        st_output = m.st_output.format(reserve_id=reserve_id)
                        _check_one(res, m, comp,
                                   _mc_series(df, mc_col, m.mc_sub),
                                   _st_series(st, comp, st_output, year_index),
                                   output=st_output)

        elif m.source == AREA_RESERVE_HYDRO:
            for area in areas:
                reserves = _reserves(study_path, area)
                if not reserves:
                    continue
                try:
                    df = context.soh.area_details_hourly(area, year)
                except AssertionError:
                    continue
                comp = m.st_component.format(area=area)
                for reserve_name, reserve_id in reserves:
                    mc_col = m.mc_col.format(reserve_name=reserve_name)
                    st_output = m.st_output.format(reserve_id=reserve_id)
                    _check_one(res, m, comp,
                               _mc_series(df, mc_col, m.mc_sub),
                               _st_series(st, comp, st_output, year_index),
                               output=st_output)

    assert res.checked, (
        "legacy<->simulation-table equivalence check was vacuous: no mapped "
        f"quantity could be compared for year {year}"
        + ("" if only_key is None else f" and key '{only_key}'")
        + ". Check study structure / --output=all.")

    assert not res.failures, (
        f"{len(res.failures)} legacy<->simulation-table mismatch(es) "
        f"(checked {len(res.checked)} component/quantity pairs):\n  - "
        + "\n  - ".join(res.failures))


# --------------------------------------------------------------------------- #
# Steps
# --------------------------------------------------------------------------- #

@then('the simulation table matches the legacy mc-ind output for year {year:d}')
def step_st_matches_legacy(context, year):
    _run_equivalence(context, year, only_key=None)


@then('the simulation table matches the legacy mc-ind output for "{key}" in year {year:d}')
def step_st_matches_legacy_one(context, key, year):
    _run_equivalence(context, year, only_key=key)


@then('the simulation table for stage "{stage}" matches the legacy mc-ind output for year {year:d}')
def step_st_matches_legacy_stage(context, stage, year):
    """Like the "for year N" step, but reads a specific resolution stage's
    table (optim-nb-1, optim-nb-2, peak-shaving, adq-patch) instead of the
    final-pass default.

    Needed on studies where a later stage than optim-nb-2 changes the
    published numbers (adequacy patch / CSR, peak-shaving): mc-ind reflects
    that stage's result, not optim-nb-2's, so comparing against optim-nb-2
    there would be comparing pre- and post-stage values.
    """
    _run_equivalence(context, year, only_key=None, stage=stage)


@then('the simulation table for stage "{stage}" matches the legacy mc-ind output for "{key}" in year {year:d}')
def step_st_matches_legacy_stage_one(context, stage, key, year):
    _run_equivalence(context, year, only_key=key, stage=stage)
