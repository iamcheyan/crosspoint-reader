"""SD firmware update should auto-select the conventional root image safely."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "src/activities/settings/SdFirmwareUpdateActivity.cpp").read_text()


class SdFirmwareUpdateAutoSelect(unittest.TestCase):
    def test_root_update_bin_bypasses_picker_but_keeps_confirmation(self):
        enter = SOURCE.split("void SdFirmwareUpdateActivity::onEnter()", 1)[1].split("\n}", 1)[0]
        self.assertIn('Storage.open("/update.bin")', enter)
        self.assertIn("!candidate.isDirectory()", enter)
        self.assertIn('firmwarePath = "/update.bin"', enter)
        self.assertIn("beginValidation()", enter)
        self.assertIn("launchPicker()", enter)
        self.assertIn("promptConfirmation()", SOURCE)

    def test_manual_picker_still_uses_selected_file(self):
        result = SOURCE.split("void SdFirmwareUpdateActivity::onPickerResult", 1)[1].split("\n}", 1)[0]
        self.assertIn("firmwarePath = path->path", result)
        self.assertIn("beginValidation()", result)


if __name__ == "__main__":
    unittest.main()
