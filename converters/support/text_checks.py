"""Common Windows deployment cases for the five .new text converters."""
from functools import partial
from pathlib import Path
import runpy
from unittest.mock import patch

REPO = Path(__file__).resolve().parents[2]
file_checks = runpy.run_path(str(Path(__file__).with_name("tape_convert_checks.py")))


class TextChecks(ConverterTest):
    file_args = ()
    sample = b"A"
    converted = b"A"

    def convert(self, data, expected, *args):
        source = self.make("sample.txt", data)
        result = self.run_tool(*args, source)
        self.verify(source, data)
        self.verify(source.with_suffix(".new"), expected)
        self.assertIn(b"Processing file ", result.stdout)
        return result

    def test_paths_and_batch(self):
        with patch.object(self, "run_tool", partial(self.run_tool, *self.file_args)):
            file_checks["paths"](self, self.sample, self.converted, ".new")

    def test_input_and_output_failures(self):
        with patch.object(self, "run_tool", partial(self.run_tool, *self.file_args)):
            file_checks["failures"](self, self.sample, ".new")

    def test_output_names_and_order(self):
        first = self.make("same.one", self.sample)
        second = self.make("same.two", b"")
        hidden = self.make(".hidden", self.sample)
        self.run_tool(*self.file_args, first, second, hidden)
        self.verify(self.work / "same.new", b"")
        self.verify(self.work / ".new", self.converted)
        self.verify(first, self.sample)
        self.verify(second, b"")
        self.verify(hidden, self.sample)
