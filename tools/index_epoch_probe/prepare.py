"""Compare per-draw clearing with epoch-tagged index bookkeeping, offline."""
import argparse
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser()
parser.add_argument("output", type=Path)
args = parser.parse_args()
out = args.output
out.mkdir(parents=True, exist_ok=True)
sdk = ROOT / "external/xboxrecomp"
original = (sdk / "src/kernel/nv2a_pb_exec.c").read_text(encoding="utf-8")
start = original.index("static int try_program_backend(void) {")
end = original.index("\nstatic void raster_batch_program", start)
body = original[start:end]
changes = {
    "    uint32_t cache_index[4096],cache_slot[4096],vertices=0,used_inputs=0;":
    """    static uint32_t cache_index[4096],cache_slot[4096],cache_epoch[4096],epoch;
    uint32_t vertices=0,used_inputs=0;""",
    "    memset(cache_slot,0xFF,sizeof cache_slot);":
    """    /* This executor already has single-worker static input/stream storage.
     * Tags retain index bookkeeping only, never guest inputs across draws. */
    if(++epoch==0){memset(cache_epoch,0,sizeof cache_epoch);epoch=1;}
#ifdef INDEX_EPOCH_WRAP_TEST
    /* Test-only: exercise the exact production wrap branch every 255 draws. */
    if(epoch==255)epoch=UINT32_MAX;
#endif""",
    "if(cache_slot[hash]!=UINT32_MAX && cache_index[hash]==index)":
    "if(cache_epoch[hash]==epoch && cache_index[hash]==index)",
    "        cache_index[hash]=index;cache_slot[hash]=vertices;stream[i]=vertices++;":
    "        cache_epoch[hash]=epoch;cache_index[hash]=index;cache_slot[hash]=vertices;stream[i]=vertices++;",
}
for before, after in changes.items():
    if body.count(before) != 1:
        raise ValueError("Unexpected executor source: " + before)
    body = body.replace(before, after)
candidate = original[:start] + body + original[end:]
fixture = (ROOT / "tests/test_compact_inputs.c").read_text(encoding="utf-8")
# Cross-binary digest covers actual populated output lanes and indices for every
# paired case, including large batches/hash collisions. Existing full snapshots
# still validate all state within each binary.
fixture = fixture.replace("static void compare(unsigned prim", "static uint64_t hash_bytes(const void *,size_t);\nstatic uint64_t corpus_digest;\nstatic void compare(unsigned prim")
fixture = fixture.replace("    checked_bytes+=sizeof reference;", """    corpus_digest=(corpus_digest*1099511628211ull)^hash_bytes(reference.inputs,reference.vertices*256);
    corpus_digest=(corpus_digest*1099511628211ull)^hash_bytes(reference.indices,reference.count*4);
    checked_bytes+=sizeof reference;""")
fixture = fixture.replace("    return s_fail?1:0;\n}", "    printf(\"corpus digest: %016llX\\n\",(unsigned long long)corpus_digest);\n    return s_fail?1:0;\n}")
files = {"reference.c": original, "candidate.c": candidate, "fixture.c": fixture}
for name, content in files.items():
    (out / name).write_text(content, encoding="utf-8")
(out / "LICENSE.xboxrecomp").write_bytes((sdk / "LICENSE").read_bytes())
(out / "receipt.json").write_text(json.dumps({"files": {
    name: hashlib.sha256((out / name).read_bytes()).hexdigest() for name in files
}, "hash_scope": "Exact written file bytes (encoding explicit, including platform newlines)",
    "scope": "Copied program executor; only index deduplication validity changes. No guest-data cache."}, indent=2), encoding="utf-8")
