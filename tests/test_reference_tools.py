import importlib.util
from pathlib import Path
import unittest

path = Path(__file__).resolve().parents[1] / 'scripts/audit_reference_tools.py'
spec = importlib.util.spec_from_file_location('audit_reference_tools', path)
audit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audit)


class ReferenceTools(unittest.TestCase):
    def test_order_and_eliminated_arguments(self):
        rows = audit.parse_symbols('D3D8LTCG__FUN__unknown__Allocate(psh minimum, eax requested) = 0x00001234\n')
        mappings = [dict(name='Allocate', address='0x1234', arguments=['stack', 'eax']),
                    dict(name='Swapped', address='0x1234', arguments=['eax', 'stack']),
                    dict(name='Eliminated', address='0x1234', arguments=['unused', 'stack', 'eax'])]
        self.assertEqual([r['status'] for r in audit.compare_abi(rows, mappings)], ['agree', 'conflict', 'agree'])

    def test_ambiguous_candidates_are_not_accepted(self):
        rows = audit.parse_symbols('LIB__FUN__unknown__First(eax value) = 0x00001234\n'
                                   'LIB__FUN__unknown__Second(psh value) = 0x00001234\n')
        report = audit.compare_abi(rows, [dict(name='First', address='0x1234', arguments=['eax'])])
        self.assertEqual(report[0]['status'], 'ambiguous')

    def test_variables_do_not_prove_abi(self):
        rows = audit.parse_symbols('LIB__VAR__Global = 0x00001234\n')
        self.assertEqual(audit.compare_abi(rows, [dict(name='Function', address='0x1234', arguments=[])])[0]['status'], 'absent')

    def test_malformed_output_fails(self):
        for text in ('warning: no match', 'LIB__FUN__unknown__Broken = 0x00001234'):
            with self.assertRaises(ValueError):
                audit.parse_symbols(text)


if __name__ == '__main__':
    unittest.main()
