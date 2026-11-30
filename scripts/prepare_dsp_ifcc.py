"""Prepare a reviewed C-interpreter correction without modifying the pinned donor."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PIN = 'aa54c34cae1c09410d74c69a44210a9867fe2d16'
NEEDLE = '''static void emu_pm_2(dsp_core_t* dsp)
{
    uint32_t dummy;
'''
REPLACEMENT = NEEDLE + '''    /* DSP56300 Family Manual, Rev. 5, pp. 13-74/75. These encodings
     * occupy reserved register-move fields. Test the incoming CCR before
     * the ALU operation; IFcc preserves it, IFcc.U retains the ALU flags. */
    if ((dsp->cur_inst & 0xffe000) == 0x202000) {
        uint32_t sr = dsp->registers[DSP_REG_SR];
        if (emu_calc_cc(dsp, (dsp->cur_inst >> 8) & 15)) {
            opcodes_alu[dsp->cur_inst & BITMASK(8)](dsp);
            if (!(dsp->cur_inst & 0x1000))
                dsp->registers[DSP_REG_SR] =
                    (dsp->registers[DSP_REG_SR] & ~0xffu) | (sr & 0xffu);
        }
        return;
    }
'''


def write_changed(path, data):
    if not path.exists() or path.read_bytes() != data:
        path.write_bytes(data)


def prepare(output):
    donor = ROOT/'external/xemu-reference'
    if subprocess.check_output(['git','-C',str(donor),'rev-parse','HEAD'], text=True).strip() != PIN:
        raise ValueError('Wrong DSP donor revision')
    subprocess.run(['git','-C',str(donor),'diff','--exit-code','HEAD','--','hw/xbox/mcpx/apu/dsp'], check=True)
    source = donor/'hw/xbox/mcpx/apu/dsp/interp'
    emu = (source/'dsp_emu.c.inc').read_text(encoding='utf-8')
    cpu = (source/'dsp_cpu.c').read_text(encoding='utf-8')
    if emu.count(NEEDLE) != 1 or cpu.count('#include "dsp_emu.c.inc"') != 1:
        raise ValueError('Unexpected interpreter patch context')
    output = output.resolve()
    if not any(output.is_relative_to(ROOT/name) for name in ('build','private')):
        raise ValueError('Generated correction must stay in project build/private output')
    output.mkdir(parents=True, exist_ok=True)
    write_changed(output/'punisher_dsp_emu.c.inc', emu.replace(NEEDLE,REPLACEMENT).encode())
    write_changed(output/'dsp_cpu.c', cpu.replace('#include "dsp_emu.c.inc"','#include "punisher_dsp_emu.c.inc"').encode())
    report = dict(donor_commit=PIN, donor_modified=False,
                  manual='https://www.nxp.com/docs/en/reference-manual/DSP56300FM.pdf',pages='13-74, 13-75',
                  source_sha256={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in (source/'dsp_cpu.c',source/'dsp_emu.c.inc')},
                  output_sha256={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in (output/'dsp_cpu.c',output/'punisher_dsp_emu.c.inc')})
    write_changed(output/'ifcc_receipt.json',(json.dumps(report,indent=2)+'\n').encode())
    return output/'dsp_cpu.c'


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    print(prepare(parser.parse_args().output))
