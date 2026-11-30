import json
import unittest
from unittest.mock import Mock

from observation_io import publish_json, read_json, sharing_retry


class ObservationIOTests(unittest.TestCase):
    def setUp(self):
        self.clock = 0

    def sleep(self, seconds):
        self.clock += seconds

    def options(self):
        return dict(timeout=.03, now=lambda: self.clock, sleep=self.sleep)

    def test_transient_denial_then_complete_sample(self):
        path = Mock()
        path.read_text.side_effect = [PermissionError(13, 'sharing'), '{"frame":17}']
        self.assertEqual(read_json(path, **self.options()), {'frame': 17})
        self.assertEqual(path.read_text.call_count, 2)

    def test_persistent_denial_is_bounded_and_propagated(self):
        error = PermissionError(13, 'persistent denial')
        operation = Mock(side_effect=error)
        with self.assertRaises(PermissionError) as caught:
            sharing_retry(operation, **self.options())
        self.assertIs(caught.exception, error)
        self.assertAlmostEqual(self.clock, .03)
        self.assertLessEqual(operation.call_count, 5)

    def test_corrupt_sample_is_not_retried(self):
        path = Mock()
        path.read_text.return_value = '{broken'
        with self.assertRaises(json.JSONDecodeError):
            read_json(path, **self.options())
        path.read_text.assert_called_once()

    def test_missing_file_is_not_retried(self):
        path = Mock()
        path.read_text.side_effect = FileNotFoundError('missing')
        with self.assertRaises(FileNotFoundError):
            read_json(path, **self.options())
        path.read_text.assert_called_once()

    def test_publish_retries_only_replace(self):
        path = Mock()
        path.suffix = '.json'
        temporary = path.with_suffix.return_value
        temporary.replace.side_effect = [PermissionError(13, 'sharing'), None]
        publish_json(path, {'frame': 18}, **self.options())
        temporary.write_text.assert_called_once()
        self.assertEqual(temporary.replace.call_count, 2)

    def test_nonfinite_sample_never_published(self):
        path = Mock()
        path.suffix = '.json'
        with self.assertRaises(ValueError):
            publish_json(path, {'value': float('nan')}, **self.options())
        path.with_suffix.return_value.replace.assert_not_called()


if __name__ == '__main__':
    unittest.main()
