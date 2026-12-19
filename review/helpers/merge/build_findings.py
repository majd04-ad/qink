#!/usr/bin/env python3
"""Builds review/FINDINGS.md and review/findings.json from the verified area files.

Main session only. Inputs, all under review/:
  areas/NN-name.md          area files; only those whose status line says VERIFIED are merged
                            (pass --drafts to include DRAFT ones too, for a preview)
  helpers/merge/meta.json   per finding: fix_group, depends_on, duplicate_of, drop, severity, area, title
  helpers/merge/parts/*.md  the hand-written sections: header.md, resume.md (while in progress),
                            summary.md, fix-order.md, format-freeze.md, design-notes.md, not-covered.md
Outputs: FINDINGS.md, findings.json, and a report on stdout (counts, problems found while parsing).
"""
import json
import re
import sys
from pathlib import Path

REVIEW = Path(__file__).resolve().parents[2]
AREAS = [
    "Saving and loading",
    "Untrusted input",
    "Threads",
    "Document model and undo",
    "Canvas and drawing",
    "Tools",
    "Input",
    "UI",
    "Build, CI and packaging",
    "Tests",
    "Manual and docs",
    "Across areas",
]
# what reviewers wrote as the area name -> the canonical name
AREA_ALIASES = {
    "saving, loading and data loss": "Saving and loading",
    "saving and loading": "Saving and loading",
    "untrusted input": "Untrusted input",
    "threads": "Threads",
    "document model and undo": "Document model and undo",
    "model and undo": "Document model and undo",
    "canvas and drawing": "Canvas and drawing",
    "canvas": "Canvas and drawing",
    "tools": "Tools",
    "input": "Input",
    "ui": "UI",
    "build, ci and packaging": "Build, CI and packaging",
    "build": "Build, CI and packaging",
    "tests": "Tests",
    "manual and docs": "Manual and docs",
    "docs": "Manual and docs",
    "across areas": "Across areas",
    "static analysis": None,  # must be given an area in meta.json
}
SEVERITIES = ["critical", "high", "medium", "low"]
STATUSES = ["proven (ASan)", "proven (test)", "proven (fuzzer)", "proven (crafted file)", "unproven"]
FIELDS = ["Where", "Status", "What is wrong", "How it fails", "Evidence", "Why it happens", "Suggested fix",
          "Test to add", "Related", "Format impact", "Verification"]
HEADING = re.compile(r"^### (F-\d{3,}) · (\w+) · (.+?) · (.+?)\s*$")


def parse_area_file(path, problems):
    text = path.read_text()
    status = re.search(r"^(?:[-*] )?(?:\*\*)?Status(?:\*\*)?:\s*(.+)$", text, re.M)
    verified = bool(status and status.group(1).strip().upper().startswith("VERIFIED"))
    findings = []
    lines = text.split("\n")
    i = 0
    section = ""
    while i < len(lines):
        line = lines[i]
        if line.startswith("## "):
            section = line[3:].strip().lower()
        m = HEADING.match(line)
        if line.startswith("### F-") and not m:
            problems.append(f"{path.name}: heading not in the format: {line}")
        if m and not section.startswith("dropped"):
            j = i + 1
            while j < len(lines) and not lines[j].startswith("### ") and not lines[j].startswith("## "):
                j += 1
            body = "\n".join(lines[i + 1:j]).strip("\n")
            findings.append({"id": m.group(1), "severity": m.group(2).lower(), "area_raw": m.group(3).strip(),
                             "title": m.group(4).strip(), "body": body, "file": path.name})
            i = j
            continue
        i += 1
    return verified, findings, text


def fields_of(body):
    out = {}
    cur = None
    for line in body.split("\n"):
        m = re.match(r"^- \*\*(.+?)\*\*:\s?(.*)$", line)
        if m and m.group(1) in FIELDS:
            cur = m.group(1)
            out[cur] = m.group(2)
        elif cur is not None:
            out[cur] += "\n" + line
    return {k: v.strip() for k, v in out.items()}


def main():
    drafts = "--drafts" in sys.argv
    problems = []
    meta = json.loads((REVIEW / "helpers/merge/meta.json").read_text())
    parts = REVIEW / "helpers/merge/parts"
    all_findings = {}
    merged_files, draft_files = [], []
    area_texts = {}
    for path in sorted((REVIEW / "areas").glob("*.md")):
        verified, findings, text = parse_area_file(path, problems)
        (merged_files if verified else draft_files).append(path.name)
        if not verified and not drafts:
            continue
        area_texts[path.name] = text
        for f in findings:
            if f["id"] in all_findings:
                problems.append(f"{f['id']} appears twice: {all_findings[f['id']]['file']} and {f['file']}")
                continue
            all_findings[f["id"]] = f

    kept, left_out = [], []
    for fid, why in sorted(meta.get("_unused", {}).items()):
        left_out.append((fid, "no finding", why))
    for fid, f in sorted(all_findings.items()):
        m = meta.get(fid, {})
        if m.get("drop"):
            left_out.append((fid, f["title"], f"dropped by the main session: {m['drop']}"))
            continue
        if m.get("duplicate_of"):
            left_out.append((fid, f["title"], f"same as {m['duplicate_of']}, merged into it"))
            continue
        f["severity"] = m.get("severity", f["severity"])
        f["title"] = m.get("title", f["title"])
        area = m.get("area") or AREA_ALIASES.get(f["area_raw"].lower())
        if area not in AREAS:
            problems.append(f"{fid}: unknown area '{f['area_raw']}' ({f['file']}); give one in meta.json")
            area = "Across areas"
        f["area"] = area
        if f["severity"] not in SEVERITIES:
            problems.append(f"{fid}: unknown severity '{f['severity']}'")
            f["severity"] = "low"
        f["fields"] = fields_of(f["body"])
        for name in FIELDS[:-1]:
            if name not in f["fields"]:
                problems.append(f"{fid}: no '{name}' line ({f['file']})")
        f["fix_group"] = m.get("fix_group", "")
        f["depends_on"] = m.get("depends_on", [])
        f["merged"] = sorted(k for k, v in meta.items() if v.get("duplicate_of") == fid and k in all_findings)
        if not f["fix_group"]:
            problems.append(f"{fid}: no fix group yet")
        kept.append(f)

    kept.sort(key=lambda f: (SEVERITIES.index(f["severity"]), AREAS.index(f["area"]), f["id"]))
    counts = {s: sum(1 for f in kept if f["severity"] == s) for s in SEVERITIES}

    # findings.json
    records = []
    for f in kept:
        fl = f["fields"]
        where = [w for w in re.findall(r"`([^`]+)`", fl.get("Where", "")) if re.search(r"[/.]", w)]
        status = next((s for s in STATUSES if fl.get("Status", "").lower().startswith(s.lower())), None)
        if status is None:
            problems.append(f"{f['id']}: status not one of the five: '{fl.get('Status', '')[:60]}'")
            status = "unproven"
        ev = re.search(r"`(review/evidence/[^`]+)`", fl.get("Evidence", ""))
        evidence = ev.group(1) if ev else ""
        if status != "unproven":
            folder = REVIEW / "evidence" / f["id"]
            if not folder.is_dir() or not any(folder.iterdir()):
                problems.append(f"{f['id']}: status '{status}' but no evidence folder")
            elif not (folder / "README.md").exists():
                problems.append(f"{f['id']}: evidence folder has no README.md")
            if not evidence:
                evidence = f"review/evidence/{f['id']}/"
        rel_text = fl.get("Related", "")
        related = sorted(set(re.findall(r"F-\d{3,}", rel_text)) - {f["id"]})
        related += sorted(set("ADR " + n for n in re.findall(r"ADR[s]?\s+(\d{4})", rel_text)))
        related += sorted(set(re.sub(r"\s+", " ", c).strip() for c in re.findall(r"CLAUDE\.md(?: (?:section|§)\s*[\d.]+)?", rel_text)))
        for extra in f["merged"]:
            if extra not in related:
                related.append(extra)
        impact = fl.get("Format impact", "").strip().lower().startswith("yes")
        records.append({"id": f["id"], "severity": f["severity"], "area": f["area"], "title": f["title"],
                        "where": where, "status": status, "evidence": evidence, "fix_group": f["fix_group"],
                        "depends_on": f["depends_on"], "related": related, "format_impact": impact})
    (REVIEW / "findings.json").write_text(json.dumps(records, indent=2, ensure_ascii=False) + "\n")

    # FINDINGS.md
    def part(name, default="_Not written yet._"):
        p = parts / name
        return p.read_text().strip("\n") if p.exists() else default

    def collected(section, intro):
        # the named "## section" of every merged area file, under one sub-heading per file
        res = []
        for name, text in area_texts.items():
            m = re.search(r"^## " + re.escape(section) + r"\s*\n(.*?)(?=^## |\Z)", text, re.M | re.S)
            body = m.group(1).strip("\n") if m else ""
            if not body or re.fullmatch(r"\s*(_?none\.?_?|-|n/a|nothing\.?)\s*", body, re.I):
                continue
            body = re.sub(r"^(#{3,})", r"#\1", body, flags=re.M)   # keep sub-headings below ours
            res += [f"#### From `review/areas/{name}`", "", body, ""]
        return ([f"### {intro}", ""] + res) if res else []

    out = [part("header.md"), ""]
    if (parts / "resume.md").exists():
        out += [part("resume.md"), ""]
    table = "| Severity | Findings |\n|---|---|\n" + "".join(f"| {s} | {counts[s]} |\n" for s in SEVERITIES)
    table += f"| **all** | **{len(kept)}** |"
    out += ["## Summary", "", table, "", part("summary.md"), ""]
    out += ["## Fix order", "", part("fix-order.md"), ""]
    out += ["## Findings", ""]
    if not kept:
        out += ["_None merged yet._", ""]
    last = None
    for f in kept:
        key = (f["severity"], f["area"])
        if key != last:
            if last is None or last[0] != f["severity"]:
                out += [f"<!-- ===== {f['severity']} ===== -->", ""]
            last = key
        out += [f"### {f['id']} · {f['severity']} · {f['area']} · {f['title']}", "", f["body"].strip("\n")]
        extra = []
        if f["fix_group"]:
            dep = f" (after {', '.join(f['depends_on'])})" if f["depends_on"] else ""
            extra.append(f"- **Fix group**: {f['fix_group']}{dep}")
        if f["merged"]:
            extra.append(f"- **Merged here**: {', '.join(f['merged'])} (the same defect found by another area; see `review/areas/`)")
        out += extra + [""]
    if left_out:
        out += ["### IDs not in the list above", "",
                "IDs are never reused. These were given out and are not findings of their own:", ""]
        out += [f"- {fid} · {title} · {why}" for fid, title, why in left_out] + [""]
    out += ["## Format freeze", "", part("format-freeze.md"), ""]
    out += ["## Design notes", "", part("design-notes.md", ""), ""]
    out += collected("Design notes", "What each area wrote, word for word")
    out += ["## Not covered", "", part("not-covered.md", ""), ""]
    out += collected("Not covered", "What each area left out, word for word")
    (REVIEW / "FINDINGS.md").write_text("\n".join(out))

    print(f"merged area files: {', '.join(merged_files) or 'none'}")
    print(f"draft area files (not merged{' (included: --drafts)' if drafts else ''}): {', '.join(draft_files) or 'none'}")
    print("counts:", counts, "total", len(kept), "| left out:", len(left_out))
    if problems:
        print(f"\n{len(problems)} problems:")
        for p in problems:
            print("  -", p)


if __name__ == "__main__":
    main()
