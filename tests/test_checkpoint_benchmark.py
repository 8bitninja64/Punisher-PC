"""Benchmark evidence must reject stale/partial captures and invalid timing."""
import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest
from unittest import mock
import contextlib
import io
import json
import os
import sys
from argparse import Namespace

spec=importlib.util.spec_from_file_location('bench',Path(__file__).resolve().parents[1]/'scripts/benchmark_checkpoint.py')
bench=importlib.util.module_from_spec(spec)
spec.loader.exec_module(bench)


class BenchmarkEvidence(unittest.TestCase):
    def test_normal_engine_selects_all_accepted_paths(self):
        args = Namespace(gp_jit=Path('verified.dll'), image_policy=2)
        bench.select_normal_engine(args)
        for name in ('compact_inputs', 'protection_leases', 'register_spans',
                     'indexed_fixed', 'fixed_index_epochs', 'indexed_programs', 'pfb_service'):
            self.assertTrue(getattr(args, name), name)
        self.assertEqual(args.gp_jit, Path('verified.dll'))

    def test_normal_engine_rejects_overrides_before_asset_access(self):
        for option in ('--packed-inputs', '--geometry-cache', '--hrtf-optimized',
                       '--disable-identity-tail', '--ack-poll-reference', '--gp-dsp',
                       '--resource-batching', '--range-copy'):
            with self.subTest(option=option), mock.patch.object(sys, 'argv',
                    ['benchmark', '--normal-engine', option]), mock.patch.object(bench, 'digest') as digest:
                with self.assertRaisesRegex(ValueError, 'excludes experimental/reference'):
                    bench.main()
                digest.assert_not_called()

    def test_normal_engine_missing_audio_fails_before_asset_access(self):
        with mock.patch.object(sys, 'path', [str(bench.ROOT/'scripts'), *sys.path]):
            import gp_backend
            with mock.patch.object(gp_backend, 'default_gp_backend', side_effect=FileNotFoundError('not staged')), \
                 mock.patch.object(sys, 'argv', ['benchmark', '--normal-engine']), \
                 mock.patch.object(bench, 'digest') as digest:
                with self.assertRaisesRegex(FileNotFoundError, 'not staged'):
                    bench.main()
                digest.assert_not_called()

    def test_indexed_programs_reject_stale_receipt_before_save_copy(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);fixture=root/'section2_fixture';fixture.mkdir()
            (root/'extracted').mkdir();xbe=root/'extracted/default.xbe';xbe.write_bytes(b'test')
            (fixture/'save').write_bytes(b'unchanged');fixture.with_suffix('.json').write_text(json.dumps(bench.inventory(fixture)))
            (root/'test_evidence').mkdir()
            with mock.patch.object(bench,'PRIVATE',root),mock.patch.object(bench,'FIXTURE',fixture), \
                 mock.patch.object(bench,'EXPECTED_XBE',bench.digest(xbe)), \
                 mock.patch.object(sys,'path',[str(bench.ROOT/'scripts'),*sys.path]), \
                 mock.patch.object(sys,'argv',['benchmark','--name','programs','--executable',sys.executable,'--indexed-programs']):
                with self.assertRaisesRegex(ValueError,'Indexed programs require matching'):
                    bench.main()
            self.assertFalse((root/'test_evidence/programs').exists())

    def test_pfb_service_rejects_stale_receipt_before_save_copy(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);fixture=root/'section2_fixture';fixture.mkdir()
            (root/'extracted').mkdir();xbe=root/'extracted/default.xbe';xbe.write_bytes(b'test')
            (fixture/'save').write_bytes(b'unchanged');fixture.with_suffix('.json').write_text(json.dumps(bench.inventory(fixture)))
            (root/'test_evidence').mkdir()
            with mock.patch.object(bench,'PRIVATE',root),mock.patch.object(bench,'FIXTURE',fixture), \
                 mock.patch.object(bench,'EXPECTED_XBE',bench.digest(xbe)), \
                 mock.patch.object(sys,'path',[str(bench.ROOT/'scripts'),*sys.path]), \
                 mock.patch.object(sys,'argv',['benchmark','--name','programs','--executable',sys.executable,'--pfb-service']):
                with self.assertRaisesRegex(ValueError,'PFB service requires matching'):
                    bench.main()
            self.assertFalse((root/'test_evidence/programs').exists())

    def test_fixed_index_epochs_require_indexed_renderer(self):
        with mock.patch.object(sys,'argv',['benchmark','--name','epoch','--fixed-index-epochs']):
            with self.assertRaisesRegex(ValueError,'require --indexed-fixed'):
                bench.main()

    def test_fixed_index_epochs_reject_stale_receipt_before_save_copy(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);fixture=root/'section2_fixture';fixture.mkdir()
            (root/'extracted').mkdir();xbe=root/'extracted/default.xbe';xbe.write_bytes(b'test')
            (fixture/'save').write_bytes(b'unchanged')
            fixture.with_suffix('.json').write_text(json.dumps(bench.inventory(fixture)))
            (root/'test_evidence').mkdir()
            with mock.patch.object(bench,'PRIVATE',root),mock.patch.object(bench,'FIXTURE',fixture), \
                 mock.patch.object(bench,'EXPECTED_XBE',bench.digest(xbe)), \
                 mock.patch.object(sys,'path',[str(bench.ROOT/'scripts'),*sys.path]), \
                 mock.patch('fixed_batches.indexed_fixed_capability',return_value=True), \
                 mock.patch.object(sys,'argv',['benchmark','--name','epoch','--executable',sys.executable,'--indexed-fixed','--fixed-index-epochs']):
                with self.assertRaisesRegex(ValueError,'Fixed index epochs require a matching'):
                    bench.main()
            self.assertFalse((root/'test_evidence/epoch').exists())

    def test_register_span_capability_requires_exact_reviewed_patch(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);patch=root/'patches/xboxrecomp/last-register-spans.patch'
            patch.parent.mkdir(parents=True);patch.write_bytes(b'reviewed patch')
            receipt={'framework_patch_hashes':{patch.name:bench.digest(patch)}}
            self.assertTrue(bench.register_span_capability(receipt,root))
            self.assertFalse(bench.register_span_capability({},root))
            patch.write_bytes(b'changed patch')
            self.assertFalse(bench.register_span_capability(receipt,root))


    def test_register_span_audit_requires_consistent_mode_and_counters(self):
        def row(p,w,mode=1):return f'[REGISTER SPANS] enabled={mode} declared_packets={p} declared_words={w}'
        valid=row(2,32)+'\n'+row(4,64)
        self.assertEqual(bench.register_span_volume(valid,True)[-1]['declared_words'],64)
        for bad in ('',row(1,1),row(1,129),row(2,32)+'\n'+row(1,16),row(1,16,0),row(1,16)+' garbage'):
            with self.assertRaises(ValueError):bench.register_span_volume(bad,True)
        self.assertEqual(bench.register_span_volume(row(0,0,0),False)[0]['declared_packets'],0)

    @unittest.skipUnless(os.name == 'nt', 'Windows crash fixture')
    def test_failed_child_keeps_dump_and_exact_build(self):
        exe=bench.ROOT/'build/native/RelWithDebInfo/test_crash_dump.exe'
        if not exe.exists(): self.skipTest('Build the synthetic crash fixture first')
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder); fixture=root/'section2_fixture'; fixture.mkdir()
            (root/'extracted').mkdir(); xbe=root/'extracted/default.xbe'
            xbe.write_bytes(b'synthetic binary identity fixture')
            (fixture/'save').write_bytes(b'synthetic checkpoint fixture')
            fixture.with_suffix('.json').write_text(json.dumps(bench.inventory(fixture)))
            (root/'test_evidence').mkdir()
            with mock.patch.object(bench,'PRIVATE',root), mock.patch.object(bench,'FIXTURE',fixture), \
                 mock.patch.object(bench,'EXPECTED_XBE',bench.digest(xbe)), \
                 mock.patch.object(sys,'path',[str(bench.ROOT/'scripts'),*sys.path]), \
                 mock.patch.object(sys,'argv',['benchmark','--name','failure','--executable',str(exe)]), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(bench.main(),1)
            out=root/'test_evidence/failure'
            report=json.loads((out/'report.json').read_text())
            self.assertEqual(report['exit_code'],0xc0000005)
            self.assertFalse(report['measurement_complete'])
            self.assertTrue(report['fixture_unchanged'])
            self.assertTrue(report['failed_build']['executable_matches_launch'])
            self.assertEqual(bench.digest(out/'failed_build'/exe.name),bench.digest(exe))
            self.assertGreater((out/'crash.dmp').stat().st_size,0)

    def test_active_workload_is_bounded_and_requires_every_fired_step(self):
        commands=bench.active_workload_commands()
        self.assertEqual(len(commands),24)
        self.assertTrue(all(c.endswith(':40') for c in commands if not c.startswith('rt:')))
        self.assertEqual(sum(not c.startswith('rt:') for c in commands),16)
        self.assertEqual(sum(c.startswith('rt:') for c in commands),8)
        self.assertEqual(sum(int(c.split(':')[1])+200 for c in commands),16000)
        text='\n'.join(f'PAD: t={100+i} ms step {11+i} test' for i in range(24))
        self.assertTrue(bench.active_workload_delivery(text,11,24))
        self.assertFalse(bench.active_workload_delivery(text.replace('step 22 ','step 99 '),11,24))
        self.assertFalse(bench.active_workload_delivery('PAD: live scheduled',11,24))

    def test_capture_waits_for_late_controller_delivery(self):
        # A process-time screenshot at 105 s used to precede commands scheduled
        # from a USB clock that began several seconds after launch.
        self.assertFalse(bench.capture_ready(105,True,None))
        self.assertFalse(bench.capture_ready(105,True,108))
        self.assertFalse(bench.capture_ready(109.9,True,108))
        self.assertTrue(bench.capture_ready(110,True,108))
        self.assertFalse(bench.capture_ready(89,False,80))
        self.assertTrue(bench.capture_ready(90,False,80))

    def test_sustained_sequence_stays_inside_live_pad_capacity(self):
        commands=bench.active_workload_commands(7)
        self.assertEqual(len(commands),168)
        self.assertLess(len(commands)+11,256)
        self.assertEqual(sum(int(c.split(':')[1])+200 for c in commands),112000)
        text='\n'.join(f'PAD: t={i} ms step {11+i} test' for i in range(168))
        self.assertTrue(bench.active_workload_delivery(text,11,168))
        self.assertFalse(bench.active_workload_delivery(text.rsplit('\n',1)[0],11,168))
        for repeats in (0,8):
            with self.assertRaises(ValueError): bench.active_workload_commands(repeats)

    def test_vertex_record_bounds_and_termination(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'vertex.bin'
            data=bytearray(5648)
            struct.pack_into('<4I',data,0,0x56534332,135,0,1)
            struct.pack_into('<I',data,16+135*16+12,1)
            path.write_bytes(data)
            self.assertTrue(bench.valid_vertex_record(path))
            for offset,value in ((0,0),(4,136),(8,1),(12,2),(16+135*16+12,0)):
                changed=bytearray(data)
                struct.pack_into('<I',changed,offset,value)
                path.write_bytes(changed)
                self.assertFalse(bench.valid_vertex_record(path))
            path.write_bytes(data[:-1])
            self.assertFalse(bench.valid_vertex_record(path))

    def test_fresh_complete_capture_only(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'scene.bmp'
            path.write_bytes(b'BM'+struct.pack('<I',18)+bytes(8))
            self.assertFalse(bench.complete_capture(path,0))
            path.write_bytes(path.read_bytes()+bytes(4))
            self.assertTrue(bench.complete_capture(path,0))
            self.assertFalse(bench.complete_capture(path,path.stat().st_mtime_ns+1))
            path.unlink()
            self.assertFalse(bench.complete_capture(path,0))

    def test_aggregate_intervals_and_reject_bad_data(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'frames.csv'
            path.write_text('frame_ms,process_cpu_ms\n10,2\n20,3\n30,4\n')
            result=bench.summarize(path)
            self.assertEqual(result['median_ms'],20)
            self.assertEqual(result['p95_ms'],29)
            self.assertEqual(result['fps'],50)
            self.assertEqual(result['totals']['process_cpu_ms'],9)
            for bad in ('nan','0','-1','inf'):
                path.write_text('frame_ms\n'+bad+'\n')
                with self.assertRaises(ValueError): bench.summarize(path)

    def test_partial_and_watchdog_never_count_as_acceptance(self):
        with tempfile.TemporaryDirectory() as folder:
            out=Path(folder)
            (out/'frames.csv').write_text('frame_ms,process_cpu_ms\n10,2\n20,3\n')
            for code in (0,97):
                report=dict(exit_code=code,fixture_unchanged=True)
                bench.summarize_measurement(out,report,'[BENCH PARTIAL] wall deadline\n[BENCH] completed 2 ',2)
                self.assertFalse(report['measurement_complete'])
                self.assertNotIn('metrics',report)
                self.assertEqual(report['partial_metrics']['frames'],2)
            report=dict(exit_code=3,fixture_unchanged=True)
            bench.summarize_measurement(out,report,'[WATCHDOG] no exit after 160s',2)
            self.assertFalse(report['measurement_complete'])
            self.assertEqual(report['fault_lines'],['[WATCHDOG] no exit after 160s'])

    def test_duration_rejects_unverified_binary_before_copying_saves(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);fixture=root/'section2_fixture';fixture.mkdir()
            (root/'extracted').mkdir();xbe=root/'extracted/default.xbe';xbe.write_bytes(b'test')
            (fixture/'save').write_bytes(b'unchanged')
            fixture.with_suffix('.json').write_text(json.dumps(bench.inventory(fixture)))
            (root/'test_evidence').mkdir()
            with mock.patch.object(bench,'PRIVATE',root),mock.patch.object(bench,'FIXTURE',fixture), \
                 mock.patch.object(bench,'EXPECTED_XBE',bench.digest(xbe)), \
                 mock.patch.object(sys,'argv',['benchmark','--name','duration','--executable',sys.executable,'--min-measure-ms','120000']):
                with self.assertRaisesRegex(ValueError,'Minimum duration requires'):
                    bench.main()
            self.assertFalse((root/'test_evidence/duration').exists())
            self.assertEqual((fixture/'save').read_bytes(),b'unchanged')

    def test_indexed_fixed_rejects_unverified_binary_before_copying_saves(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);fixture=root/'section2_fixture';fixture.mkdir()
            (root/'extracted').mkdir();xbe=root/'extracted/default.xbe';xbe.write_bytes(b'test')
            (fixture/'save').write_bytes(b'unchanged')
            fixture.with_suffix('.json').write_text(json.dumps(bench.inventory(fixture)))
            (root/'test_evidence').mkdir()
            with mock.patch.object(bench,'PRIVATE',root),mock.patch.object(bench,'FIXTURE',fixture), \
                 mock.patch.object(bench,'EXPECTED_XBE',bench.digest(xbe)), \
                 mock.patch.object(sys,'path',[str(bench.ROOT/'scripts'),*sys.path]), \
                 mock.patch.object(sys,'argv',['benchmark','--name','indexed','--executable',sys.executable,'--indexed-fixed']):
                with self.assertRaisesRegex(ValueError,'Indexed fixed states require'):
                    bench.main()
            self.assertFalse((root/'test_evidence/indexed').exists())
            self.assertEqual((fixture/'save').read_bytes(),b'unchanged')

    def test_duration_mode_requires_actual_count_elapsed_and_runtime_ack(self):
        with tempfile.TemporaryDirectory() as folder:
            out=Path(folder)
            (out/'frames.csv').write_text('frame_ms\n10\n10\n10\n')
            text='[BENCH] minimum measurement ms=25\n[BENCH] completed 3 flip intervals; controlled exit\n'
            for minimum, requested, log, expected in [(25,2,text,True),(31,2,text.replace('ms=25','ms=31'),False),
                (25,4,text,False),(25,2,text.replace('ms=25','ms=24'),False),
                (25,2,text.replace('completed 3','completed 2'),False),(0,2,text,False)]:
                report=dict(exit_code=0,fixture_unchanged=True)
                bench.summarize_measurement(out,report,log,requested,minimum)
                self.assertEqual(report['measurement_complete'],expected)

    def test_fixture_change_detected(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            (root/'save').write_bytes(b'baseline')
            expected=bench.inventory(root)
            (root/'save').write_bytes(b'changed')
            self.assertNotEqual(expected,bench.inventory(root))


if __name__=='__main__': unittest.main()
