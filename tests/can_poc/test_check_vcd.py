
import io
import tempfile
import unittest

from contextlib import redirect_stdout
from pathlib import Path

from check_vcd import verify_vcd


HEADER = """$version CAN PoC test $end
$timescale 62500ps $end
$scope module logic $end
$var wire 1 ! CAN_A_TX $end
$var wire 1 $ CAN_B_TX $end
$var wire 1 % CAN_BUS $end
$upscope $end
$enddefinitions $end
$dumpvars
x!
x$
x%
$end
"""


VALID_VCD = HEADER + """#1
1!
1$
1%
#2
0!
0%
#3
1!
1%
#4
0$
0%
#5
1$
1%
"""


class TestVCDChecker(unittest.TestCase):

    def run_checker(self, content):

        with tempfile.TemporaryDirectory() as directory:

            path = Path(directory) / "test.vcd"

            path.write_text(content, encoding="utf-8")

            output = io.StringIO()

            with redirect_stdout(output):
                passed = verify_vcd(path)

            return passed, output.getvalue()

    def test_valid_recording(self):

        passed, output = self.run_checker(VALID_VCD)

        self.assertTrue(passed)
        self.assertIn("Wired-AND violations: 0", output)
        self.assertIn("Backward timestamps: 0", output)

    def test_corrupted_bus(self):

        corrupted = VALID_VCD.replace(
            "#2\n0!\n0%",
            "#2\n0!\n1%",
            1
        )

        passed, output = self.run_checker(corrupted)

        self.assertFalse(passed)
        self.assertIn("Wired-AND violations: 1", output)

    def test_backward_timestamp(self):

        corrupted = VALID_VCD.replace(
            "#4\n",
            "#2\n",
            1
        )

        passed, output = self.run_checker(corrupted)

        self.assertFalse(passed)
        self.assertIn("Backward timestamps: 1", output)

    def test_repeated_timestamp(self):

        repeated = VALID_VCD.replace(
            "#2\n0!\n0%",
            "#2\n0!\n#2\n0%",
            1
        )

        passed, output = self.run_checker(repeated)

        self.assertTrue(passed)
        self.assertIn("Repeated timestamps: 1", output)
        self.assertIn("Wired-AND violations: 0", output)

    def test_unknown_state_after_initialization(self):

        corrupted = VALID_VCD.replace(
            "#2\n0!\n0%",
            "#2\nx!\n0%",
            1
        )

        passed, output = self.run_checker(corrupted)

        self.assertFalse(passed)
        self.assertIn(
            "Unknown states after initialization: 1",
            output
        )

    def test_delayed_initialization(self):

        delayed = HEADER + """#1
1!
1%
#2
0!
0%
#3
1!
1%
#4
0$
0%
#5
1$
1%
#6
0!
0%
#7
1!
1%
#8
0!
0$
0%
#9
1$
#10
1!
1%
"""

        passed, output = self.run_checker(delayed)

        self.assertTrue(passed)

        self.assertIn(
            "First fully initialized timestamp: 4",
            output
        )

        self.assertIn(
            "Before initialization: 2",
            output
        )

        self.assertIn(
            "At initialization: 1",
            output
        )

        self.assertIn(
            "Verified after initialization: 5",
            output
        )

        self.assertIn(
            "Transition timestamps checked: 6",
            output
        )


if __name__ == "__main__":

    unittest.main(verbosity=2)
