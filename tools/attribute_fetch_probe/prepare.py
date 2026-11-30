"""Extract the accepted attribute decoder and a narrowly scoped candidate."""
from pathlib import Path
import argparse
import difflib
import hashlib
import json
import re

ROOT = Path(__file__).resolve().parents[2]


def function(source, signature):
    start = re.search(re.escape(signature)+r'[^;{]*\{\n', source).start()
    return source[start:source.index('\n}\n', start)+3]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    sdk = ROOT/'external/xboxrecomp'
    source = (sdk/'src/kernel/nv2a_pb_exec.c').read_text()
    reference = function(source, 'static int fetch_attr(')
    getter = '    const uint8_t *mem = (const uint8_t *)xbox_GetMemoryOffset();\n'
    loop = '''        for (i = 0; i < a->size && i < 4; i++)
            out[i] = ((const float *)p)[i];'''
    unrolled = '''        out[0] = ((const float *)p)[0];
        if (a->size > 1) out[1] = ((const float *)p)[1];
        if (a->size > 2) out[2] = ((const float *)p)[2];
        if (a->size > 3) out[3] = ((const float *)p)[3];'''
    if reference.count(getter) != 1 or reference.count(loop) != 1 or reference.count('p = mem + at;') != 1:
        raise ValueError('Review changed reference decoder')
    candidate = reference.replace(getter, '').replace('p = mem + at;', 'p = (const uint8_t *)xbox_GetMemoryOffset() + at;').replace(loop, unrolled)
    typedef = re.search(r'typedef struct \{[^{}]+\} VertexAttr;', source).group()
    constants = '\n'.join(re.findall(r'^#define XBOX_CONTIG_(?:BASE|SIZE)\s+[^\r\n]+', (sdk/'src/kernel/kernel.h').read_text(), re.M))
    if len(constants.splitlines()) != 2:
        raise ValueError('Review changed memory bounds')
    generated = '/* Generated extracts from xboxrecomp (MIT), see LICENSE.xboxrecomp. */\n'+constants+'\n'+typedef+'\n'
    generated += function(source, 'static int guest_span_ok(')
    generated += function(source, 'static uint32_t attr_elem_bytes(')
    generated += reference.replace('static int fetch_attr(', 'static __declspec(noinline) int reference_fetch(')
    generated += candidate.replace('static int fetch_attr(', 'static __declspec(noinline) int candidate_fetch(')
    args.output.mkdir(parents=True, exist_ok=True)
    (args.output/'functions.h').write_text(generated)
    (args.output/'LICENSE.xboxrecomp').write_bytes((sdk/'LICENSE').read_bytes())
    changed = source.replace(reference, candidate)
    patch = ''.join(difflib.unified_diff(source.splitlines(True), changed.splitlines(True), fromfile='a/src/kernel/nv2a_pb_exec.c', tofile='b/src/kernel/nv2a_pb_exec.c'))
    (args.output/'candidate.patch').write_text(patch)
    receipt = dict(reference_sha256=hashlib.sha256(reference.encode()).hexdigest(), candidate_sha256=hashlib.sha256(candidate.encode()).hexdigest(),
                   generated_sha256=hashlib.sha256(generated.encode()).hexdigest(), source_sha256=hashlib.sha256(source.encode()).hexdigest(),
                   change='Defer pure memory-base getter until a valid non-inline read; unroll float lanes without extra reads.')
    (args.output/'receipt.json').write_text(json.dumps(receipt, indent=2)+'\n')


if __name__ == '__main__':
    main()
