"""Per-game overridable virtual touch controls and DRAGON BALL: Sparking! ZERO skill shortcut buttons."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
JAVA = ROOT / 'android/app/src/main/java'
UP = JAVA / 'dev/nxnative/android'
UI = JAVA / 'dev/peanuts/ui'


class TouchControlsOverrideTests(unittest.TestCase):
    def setUp(self):
        self.tc = (UP / 'TouchControls.java').read_text(encoding='utf-8')

    def test_sparking_zero_four_independent_skill_buttons(self):
        self.assertIn('SPARKING_ZERO_ID = "010035F022078000"', self.tc)
        self.assertIn('STANDARD_GROUPS = 6, SKILL_GROUPS = 4, GROUPS = STANDARD_GROUPS + SKILL_GROUPS', self.tc)
        for idx, mask, label in (
            (6, 'UP | B', '技能2'),
            (7, 'ZL | X', '必杀1'),
            (8, 'ZL | UP | X', '必杀2'),
            (9, 'ZL | DOWN | X', '终极技'),
        ):
            self.assertIn(f'add(BUTTON, {mask}, 0, SHAPE_ROUND, {idx},', self.tc)
            self.assertIn(f'"{label}"', self.tc)
        # Total controls (15 standard + 4 skill = 19) must remain within NXT_MAX (24) in input_map.h
        h = (ROOT / 'dm/host/android/input_map.h').read_text(encoding='utf-8')
        m = re.search(r'#define\s+NXT_MAX\s+(\d+)', h)
        self.assertIsNotNone(m)
        nxt_max = int(m.group(1))
        self.assertIn(f'MAX = {nxt_max}', self.tc)
        self.assertLessEqual(19, nxt_max)

    def test_per_game_override_keys_and_revert_hooks(self):
        for token in (
            'void setGame(String id)',
            'static boolean isCustom(Context c, String titleId)',
            'static void revertToGlobal(Context c, String titleId)',
            'static void resetGame(Context c, String titleId)',
            'static void resetGlobalLayout(Context c)',
            'static int mode(Context c, String titleId)',
            'static boolean toggleButton(Context c, String titleId)',
            'static String gameLabel(Context c, String titleId)',
            'static void gameDialog(Activity a, Game g, Runnable again)',
        ):
            self.assertIn(token, self.tc)

    def test_wiring_across_activities_and_settings(self):
        ga = (UP / 'GameActivity.java').read_text(encoding='utf-8')
        self.assertIn('controls.setGame(id);', ga)
        self.assertIn('controls.setMode(TouchControls.mode(this, id));', ga)

        gs = (UP / 'GameSettings.java').read_text(encoding='utf-8')
        self.assertIn('TouchControls.gameDialog(a, g, again)', gs)
        self.assertIn('TouchControls.gameLabel(a, id)', gs)

        prefs = (UP / 'Prefs.java').read_text(encoding='utf-8')
        self.assertIn('TouchControls.resetGame(c, titleId);', prefs)

        areas = (UI / 'GameAreas.java').read_text(encoding='utf-8')
        help_src = (UI / 'GameHelp.java').read_text(encoding='utf-8')
        self.assertIn('"屏幕虚拟按键", "touch-controls"', areas)
        self.assertIn('m.put("屏幕虚拟按键",', help_src)
        self.assertTrue((ROOT / 'android/app/src/peanuts/res/drawable/pi_touch_controls.xml').is_file())


if __name__ == '__main__':
    unittest.main()
