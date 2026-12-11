#!/usr/bin/env python3
"""Generate src/dictionary/form_table_data.cpp from the closed illegit table.

Reads docs/phase5/illegit-forms.json only (plus the committed jumandic id
table used to expand host-class strings); never loads the model. The emitted
source is deterministic: re-running on the same inputs is byte-identical.
"""

import argparse
import difflib
import json
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

SCHEMA = "eternitype.illegit.v1"

JUMANDIC_IDS = ROOT / "third_party/jumanpp/src/jumandic/shared/jumandic_ids.cc"

EXPECTED_LEXEMES = 100
EXPECTED_RECORDS = 2488
EXPECTED_HOST_ROWS = 29
EXPECTED_ATTACHMENTS = 632
EXPECTED_VERDICTS = {
    "legit": 2217,
    "discouraged": 18,
    "suppressed": 182,
    "illegit": 71,
}
EXPECTED_LICENCE_BEARING = 32
EXPECTED_LICENCES = 144
EXPECTED_LICENCE_VERDICTS = {"legit": 143, "suppressed": 1}

VERDICT_CPP = {
    "legit": "FormVerdict::kLegit",
    "discouraged": "FormVerdict::kDiscouraged",
    "suppressed": "FormVerdict::kSuppressed",
    "illegit": "FormVerdict::kIllegit",
}

ANY = "kAnyConjType"

# POS ids from jumandic_ids.cc posInfo (first occurrence per name).
EXPECTED_POS = {
    "動詞": 2,
    "形容詞": 3,
    "名詞": 6,
    "副詞": 8,
}

# Host-class string -> list of (pos, conjType, conjForm, acceptsSplitTe).
# conjType is an int or ANY (kAnyConjType). The closed set is exactly the 19
# strings that occur in the input; anything else aborts.
_VERB_TYPES = list(range(2, 14))  # 子音動詞*
_ADJ_TYPES = list(range(18, 25))  # 18..24 (イ + ナ + タル)
_ADJ_I_TYPES = list(range(18, 21))
_ADJ_NA_TYPES = list(range(21, 24))


def _expand_host_class(name):
    if name == "未然形 of 子音動詞":
        return [(2, t, 3, False) for t in _VERB_TYPES]
    if name == "サ変未然形":
        return [(2, t, 3, False) for t in (16, 17)]
    if name == "連用形 of any verb":
        return [(2, ANY, 8, False)]
    if name == "未然形 of any verb":
        return [(2, ANY, 3, False)]
    if name == "形容詞連用形":
        return (
            [(3, t, 7, False) for t in range(18, 24)]
            + [(3, 24, 3, False)]
        )
    if name == "未然形 of 母音動詞":
        return [(2, 1, 3, False)]
    if name == "カ変未然形":
        return [(2, t, 3, False) for t in (14, 15)]
    if name == "テ形 of any verb":
        return [(2, ANY, 14, True)]
    if name == "連用形テ形 of any verb":
        return [(2, ANY, 14, False)]
    if name == "終止形 of any verb":
        return [(2, ANY, 2, False)]
    if name == "形容詞基本形":
        return [(3, t, 2, False) for t in _ADJ_TYPES]
    if name == "連体形 of any verb/adjective":
        return (
            [(2, ANY, 2, False)]
            + [(3, t, 2, False) for t in _ADJ_I_TYPES]
            + [(3, t, 3, False) for t in _ADJ_NA_TYPES]
            + [(3, 24, 2, False)]
        )
    if name == "noun":
        return [(6, ANY, 0, False)]
    if name == "基本形 of any verb/adjective":
        return (
            [(2, ANY, 2, False)]
            + [(3, t, 2, False) for t in _ADJ_TYPES]
        )
    if name == "形容詞語幹":
        return [(3, t, 1, False) for t in _ADJ_TYPES]
    if name == "ナ形容詞語幹":
        return [(3, t, 1, False) for t in _ADJ_NA_TYPES]
    if name == "タ形 of any verb":
        return [(2, ANY, 10, False)]
    if name == "副詞":
        return [(8, ANY, 0, False)]
    if name == "基本形 of any verb":
        return [(2, ANY, 2, False)]
    raise SystemExit("gen_form_table: unknown host-class string: %s" % name)


def _parse_jumandic_ids(path):
    text = path.read_text(encoding="utf-8")

    def block(name):
        match = re.search(
            name + r"\[\] = \{(.*?)\n\};", text, re.DOTALL
        )
        if match is None:
            raise SystemExit("gen_form_table: %s not found in %s" % (name, path))
        return re.findall(
            r'\{StringPiece\{"([^"]*)"\}, StringPiece\{"([^"]*)"\}, (\d+), (\d+)\}',
            match.group(1),
        )

    pos_info = block("posInfo")
    conj_info = block("conjInfo")

    pos_ids = {}
    for pos_name, _subpos, pos_id, _idx in pos_info:
        pos_ids.setdefault(pos_name, int(pos_id))
    for name, expected in EXPECTED_POS.items():
        if pos_ids.get(name) != expected:
            raise SystemExit(
                "gen_form_table: jumandic POS id mismatch for %s" % name
            )

    conj_type_ids = {}
    conj_form_ids = {}
    for type_name, form_name, type_id, form_id in conj_info:
        conj_type_ids.setdefault(type_name, int(type_id))
        conj_form_ids[(int(type_id), form_name)] = int(form_id)
    return conj_type_ids, conj_form_ids


def _parse_lexeme_conj_types(lexeme):
    ids = []
    for part in lexeme["conjType"].split(","):
        part = part.strip()
        type_id_str, type_name = part.split("/", 1)
        ids.append((int(type_id_str), type_name))
    return ids


def _load_and_validate(input_path):
    data = json.loads(input_path.read_text(encoding="utf-8"))

    if data.get("schema") != SCHEMA:
        raise SystemExit(
            "gen_form_table: unexpected schema %r" % data.get("schema")
        )

    lexemes = data["lexemes"]
    if len(lexemes) != EXPECTED_LEXEMES:
        raise SystemExit(
            "gen_form_table: expected %d lexemes, got %d"
            % (EXPECTED_LEXEMES, len(lexemes))
        )

    conj_type_ids, conj_form_ids = _parse_jumandic_ids(JUMANDIC_IDS)

    seen_triples = set()
    non_host_records = []
    host_rows = []
    for lexeme in lexemes:
        triple = (lexeme["baseform"], lexeme["pos"], lexeme["subpos"])
        if triple in seen_triples:
            raise SystemExit(
                "gen_form_table: duplicate lexeme triple %r" % (triple,)
            )
        seen_triples.add(triple)

        types = _parse_lexeme_conj_types(lexeme)
        type_ids = []
        for type_id, type_name in types:
            if conj_type_ids.get(type_name) != type_id:
                raise SystemExit(
                    "gen_form_table: lexeme %r conjType %r disagrees with the "
                    "jumandic id table" % (lexeme["baseform"], lexeme["conjType"])
                )
            type_ids.append(type_id)

        host_classes = lexeme.get("host_classes") or []
        lexeme_host_rows = []
        for record in lexeme["records"]:
            if record["id"] == -1:
                if record.get("rule") != "host_restriction":
                    raise SystemExit(
                        "gen_form_table: id -1 row is not host_restriction in %r"
                        % (lexeme["baseform"],)
                    )
                lexeme_host_rows.append(record)
                host_rows.append((lexeme, record))
                continue
            if record["id"] <= 0:
                raise SystemExit(
                    "gen_form_table: non-positive record id %r"
                    % (record["id"],)
                )
            if not any(
                conj_form_ids.get((t, record["conjForm_name"]))
                == record["conjForm_id"]
                for t in type_ids
            ):
                raise SystemExit(
                    "gen_form_table: record %d conjForm %r/%r disagrees with "
                    "the jumandic id table"
                    % (
                        record["id"],
                        record["conjForm_id"],
                        record["conjForm_name"],
                    )
                )
            non_host_records.append((lexeme, record))

        if host_classes:
            if len(lexeme_host_rows) != 1:
                raise SystemExit(
                    "gen_form_table: host lexeme %r must have exactly one "
                    "host row (got %d)"
                    % (lexeme["baseform"], len(lexeme_host_rows))
                )
            if lexeme_host_rows[0].get("host_classes") != host_classes:
                raise SystemExit(
                    "gen_form_table: host row host_classes differ from lexeme "
                    "%r" % (lexeme["baseform"],)
                )
        else:
            if lexeme_host_rows:
                raise SystemExit(
                    "gen_form_table: lexeme %r has a host row but no "
                    "host_classes" % (lexeme["baseform"],)
                )

    if len(non_host_records) != EXPECTED_RECORDS:
        raise SystemExit(
            "gen_form_table: expected %d records, got %d"
            % (EXPECTED_RECORDS, len(non_host_records))
        )
    if len(host_rows) != EXPECTED_HOST_ROWS:
        raise SystemExit(
            "gen_form_table: expected %d host rows, got %d"
            % (EXPECTED_HOST_ROWS, len(host_rows))
        )

    record_ids = set()
    for _lexeme, record in non_host_records:
        if record["id"] in record_ids:
            raise SystemExit(
                "gen_form_table: duplicate record id %d" % record["id"]
            )
        record_ids.add(record["id"])

    verdict_counts = {key: 0 for key in EXPECTED_VERDICTS}
    licence_bearing = 0
    licence_count = 0
    licence_verdicts = {}
    for _lexeme, record in non_host_records:
        verdict = record["verdict"]
        if verdict not in verdict_counts:
            raise SystemExit(
                "gen_form_table: unknown verdict %r" % (verdict,)
            )
        verdict_counts[verdict] += 1
        licences = record.get("licenses") or []
        if licences:
            licence_bearing += 1
            if verdict != "illegit":
                raise SystemExit(
                    "gen_form_table: licence-bearing record %d is not illegit"
                    % record["id"]
                )
        surfaces = set()
        for licence in licences:
            surface = licence["bigram"]
            if surface in surfaces:
                raise SystemExit(
                    "gen_form_table: duplicate licence surface %r on record %d"
                    % (surface, record["id"])
                )
            surfaces.add(surface)
            licence_count += 1
            licence_verdicts[licence["verdict"]] = (
                licence_verdicts.get(licence["verdict"], 0) + 1
            )
    if verdict_counts != EXPECTED_VERDICTS:
        raise SystemExit(
            "gen_form_table: verdict counts drifted: %r" % (verdict_counts,)
        )
    if licence_bearing != EXPECTED_LICENCE_BEARING:
        raise SystemExit(
            "gen_form_table: expected %d licence-bearing records, got %d"
            % (EXPECTED_LICENCE_BEARING, licence_bearing)
        )
    if licence_count != EXPECTED_LICENCES:
        raise SystemExit(
            "gen_form_table: expected %d licences, got %d"
            % (EXPECTED_LICENCES, licence_count)
        )
    if licence_verdicts != EXPECTED_LICENCE_VERDICTS:
        raise SystemExit(
            "gen_form_table: licence verdict counts drifted: %r"
            % (licence_verdicts,)
        )

    for _lexeme, record in host_rows:
        if record["verdict"] != "illegit":
            raise SystemExit(
                "gen_form_table: host row verdict is not illegit"
            )

    counts = data.get("counts") or {}
    expected_counts = {
        "lexemes": EXPECTED_LEXEMES,
        "records": EXPECTED_RECORDS,
        "legit": EXPECTED_VERDICTS["legit"],
        "discouraged": EXPECTED_VERDICTS["discouraged"],
        "suppressed": EXPECTED_VERDICTS["suppressed"],
        "illegit": EXPECTED_VERDICTS["illegit"],
    }
    for key, value in expected_counts.items():
        if counts.get(key) != value:
            raise SystemExit(
                "gen_form_table: counts[%r] is %r, expected %r"
                % (key, counts.get(key), value)
            )

    attachments = 0
    for lexeme, _record in host_rows:
        if not lexeme.get("host_classes"):
            raise SystemExit(
                "gen_form_table: host lexeme %r has no host_classes"
                % (lexeme["baseform"],)
            )
        attachments += sum(
            1 for record in lexeme["records"] if record["id"] != -1
        )
    if attachments != EXPECTED_ATTACHMENTS:
        raise SystemExit(
            "gen_form_table: expected %d host attachments, got %d"
            % (EXPECTED_ATTACHMENTS, attachments)
        )

    return data, non_host_records, host_rows


def _build(data, non_host_records, host_rows):
    # Host-row index by lexeme triple, assigned in ascending UTF-8 byte order
    # of (baseform, pos, subpos).
    def _triple(lexeme):
        return (lexeme["baseform"], lexeme["pos"], lexeme["subpos"])

    host_lexemes = sorted(
        (lexeme for lexeme, _record in host_rows),
        key=lambda lexeme: tuple(
            part.encode("utf-8") for part in _triple(lexeme)
        ),
    )
    host_index = {}
    for index, lexeme in enumerate(host_lexemes):
        host_index[_triple(lexeme)] = index

    # Flat host classes, grouped by host-row index.
    host_classes = []
    host_rows_view = []
    for lexeme in host_lexemes:
        row = next(record for record in lexeme["records"] if record["id"] == -1)
        expanded = []
        for name in lexeme["host_classes"]:
            expanded.extend(_expand_host_class(name))
        expanded.sort(
            key=lambda entry: (
                entry[0],
                1 << 32 if entry[1] == ANY else entry[1],
                entry[2],
                1 if entry[3] else 0,
            )
        )
        start = len(host_classes)
        host_classes.extend(expanded)
        host_rows_view.append((row["verdict"], start, len(expanded)))

    observed_strings = {
        name for lexeme in host_lexemes for name in lexeme["host_classes"]
    }
    known_strings = {
        "未然形 of 子音動詞",
        "サ変未然形",
        "連用形 of any verb",
        "未然形 of any verb",
        "形容詞連用形",
        "未然形 of 母音動詞",
        "カ変未然形",
        "テ形 of any verb",
        "連用形テ形 of any verb",
        "終止形 of any verb",
        "形容詞基本形",
        "連体形 of any verb/adjective",
        "noun",
        "基本形 of any verb/adjective",
        "形容詞語幹",
        "ナ形容詞語幹",
        "タ形 of any verb",
        "副詞",
        "基本形 of any verb",
    }
    if observed_strings != known_strings:
        raise SystemExit(
            "gen_form_table: host-class string set drifted: %r"
            % (sorted(observed_strings ^ known_strings),)
        )

    # Attachments: every non-host record of a host lexeme.
    attachments = []
    for lexeme in host_lexemes:
        row_index = host_index[_triple(lexeme)]
        for record in lexeme["records"]:
            if record["id"] != -1:
                attachments.append((record["id"], row_index))
    attachments.sort(key=lambda entry: entry[0])

    # Records and licences, both sorted by record id.
    records = sorted(non_host_records, key=lambda pair: pair[1]["id"])
    licences = []
    records_view = []
    for _lexeme, record in records:
        licence_entries = sorted(
            record.get("licenses") or [],
            key=lambda licence: licence["bigram"].encode("utf-8"),
        )
        start = len(licences)
        for licence in licence_entries:
            licences.append((licence["bigram"], licence["verdict"]))
        records_view.append(
            (record["id"], record["verdict"], start, len(licence_entries))
        )

    return {
        "licences": licences,
        "host_classes": host_classes,
        "host_rows": host_rows_view,
        "attachments": attachments,
        "records": records_view,
    }


def _cpp_string(text):
    out = ['"']
    for ch in text:
        codepoint = ord(ch)
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\r":
            out.append("\\r")
        elif ch == "\t":
            out.append("\\t")
        elif codepoint < 0x20:
            out.append("\\%03o" % codepoint)
        else:
            out.append(ch)
    out.append('"')
    return "".join(out)


def _render(table):
    lines = []
    lines.append("// Copyright 2026 Yuriha")
    lines.append("//")
    lines.append('// Licensed under the Apache License, Version 2.0 (the "License");')
    lines.append("// you may not use this file except in compliance with the License.")
    lines.append("// You may obtain a copy of the License at")
    lines.append("//")
    lines.append("//     http://www.apache.org/licenses/LICENSE-2.0")
    lines.append("//")
    lines.append("// Unless required by applicable law or agreed to in writing, software")
    lines.append('// distributed under the License is distributed on an "AS IS" BASIS,')
    lines.append("// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.")
    lines.append("// See the License for the specific language governing permissions and")
    lines.append("// limitations under the License.")
    lines.append("")
    lines.append(
        "// Generated by scripts/gen_form_table.py from "
        "docs/phase5/illegit-forms.json."
    )
    lines.append("// Do not edit by hand.")
    lines.append('#include "eternitype/form_legality.h"')
    lines.append("")
    lines.append("namespace eternitype {")
    lines.append("namespace {")
    lines.append("")

    lines.append("constexpr LicenceView kLicences[] = {")
    for surface, verdict in table["licences"]:
        lines.append(
            "    {%s, %s}," % (_cpp_string(surface), VERDICT_CPP[verdict])
        )
    lines.append("};")
    lines.append("")

    lines.append("constexpr HostClassView kHostClasses[] = {")
    for pos, conj_type, conj_form, split_te in table["host_classes"]:
        type_expr = ANY if conj_type == ANY else "%du" % conj_type
        lines.append(
            "    {%du, %s, %du, %s},"
            % (pos, type_expr, conj_form, "true" if split_te else "false")
        )
    lines.append("};")
    lines.append("")

    lines.append("constexpr HostRowView kHostRows[] = {")
    for verdict, start, count in table["host_rows"]:
        lines.append(
            "    {%s, &kHostClasses[%d], %du},"
            % (VERDICT_CPP[verdict], start, count)
        )
    lines.append("};")
    lines.append("")

    lines.append("constexpr HostAttachmentView kHostAttachments[] = {")
    for record_id, host_row in table["attachments"]:
        lines.append("    {%du, %du}," % (record_id, host_row))
    lines.append("};")
    lines.append("")

    lines.append("constexpr FormRecordView kRecords[] = {")
    for record_id, verdict, start, count in table["records"]:
        licence_expr = "nullptr" if count == 0 else "&kLicences[%d]" % start
        lines.append(
            "    {%du, %s, %s, %du},"
            % (record_id, VERDICT_CPP[verdict], licence_expr, count)
        )
    lines.append("};")
    lines.append("")
    lines.append("}  // namespace")
    lines.append("")
    lines.append("FormTableView generatedFormTable() {")
    lines.append("  return FormTableView{")
    lines.append("      kRecords, sizeof(kRecords) / sizeof(kRecords[0]),")
    lines.append("      kHostRows, sizeof(kHostRows) / sizeof(kHostRows[0]),")
    lines.append("      kHostAttachments,")
    lines.append("      sizeof(kHostAttachments) / sizeof(kHostAttachments[0])};")
    lines.append("}")
    lines.append("")
    lines.append("}  // namespace eternitype")
    lines.append("")
    return "\n".join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--input",
        default=str(ROOT / "docs/phase5/illegit-forms.json"),
        help="closed illegit table JSON (default: docs/phase5/illegit-forms.json)",
    )
    parser.add_argument(
        "--output",
        default=str(ROOT / "src/dictionary/form_table_data.cpp"),
        help="generated C++ source (default: src/dictionary/form_table_data.cpp)",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="verify the committed output is byte-identical; exit 1 on drift",
    )
    args = parser.parse_args(argv)

    data, non_host_records, host_rows = _load_and_validate(Path(args.input))
    table = _build(data, non_host_records, host_rows)
    rendered = _render(table).encode("utf-8")
    output_path = Path(args.output)

    if args.check:
        if not output_path.exists():
            sys.stdout.write("missing generated file: %s\n" % output_path)
            return 1
        actual = output_path.read_bytes()
        if actual == rendered:
            return 0
        expected_text = rendered.decode("utf-8").splitlines(True)
        actual_text = actual.decode("utf-8").splitlines(True)
        sys.stdout.writelines(
            difflib.unified_diff(
                expected_text,
                actual_text,
                fromfile="generated (expected)",
                tofile=str(output_path),
            )
        )
        return 1

    output_path.parent.mkdir(parents=True, exist_ok=True)
    tmp_path = output_path.with_name(output_path.name + ".tmp")
    tmp_path.write_bytes(rendered)
    os.replace(tmp_path, output_path)

    sys.stdout.write("records: %d\n" % len(table["records"]))
    sys.stdout.write("host_rows: %d\n" % len(table["host_rows"]))
    sys.stdout.write("host_attachments: %d\n" % len(table["attachments"]))
    sys.stdout.write("licences: %d\n" % len(table["licences"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
