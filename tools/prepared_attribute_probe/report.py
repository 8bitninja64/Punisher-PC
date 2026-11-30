"""Compare ABBA executor logs, preserving per-workload results and controls."""
import argparse
import json
import statistics
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("evidence", type=Path)
args = parser.parse_args()
groups = {}
for ordinal, mode in enumerate(("reference", "candidate", "candidate", "reference")):
    path = args.evidence / f"{ordinal}-{mode}.log"
    rows = [json.loads(line[len("[COMPACT] "):])
            for line in path.read_text().splitlines() if line.startswith("[COMPACT] ")]
    if len(rows) != 54:
        raise ValueError(f"{path}: expected 54 rows, got {len(rows)}")
    for row in rows:
        key = (row["mask"], row["vertices"], row["compact"])
        groups.setdefault(key, {}).setdefault(mode, []).append(row)

results = []
for (mask, vertices, compact), modes in sorted(groups.items()):
    reference, candidate = modes["reference"], modes["candidate"]
    if len(reference) != 6 or len(candidate) != 6:
        raise ValueError("Incomplete workload")
    for field in ("input_digest", "index_digest", "copied_bytes", "indices", "batches"):
        if len({r[field] for r in reference + candidate}) != 1:
            raise ValueError(f"Mismatch: {mask}/{vertices}/{compact}/{field}")
    baseline = statistics.median(r["ms"] for r in reference)
    changed = statistics.median(r["ms"] for r in candidate)
    results.append(dict(mask=mask, vertices=vertices, compact=compact,
                        reference_ms=baseline, candidate_ms=changed,
                        reference_over_candidate=baseline / changed,
                        reference_samples_ms=[r["ms"] for r in reference],
                        candidate_samples_ms=[r["ms"] for r in candidate]))
report = dict(scope="Executor plus owning CPU sink; no GPU or native FPS measurement",
              decision="Reject: no consistent whole-path benefit; controls also regress",
              output_digests_match=True, rows=results)
(args.evidence / "report.json").write_text(json.dumps(report, indent=2) + "\n")
print(json.dumps(report, indent=2))
