"""Login gating, integrity checks, native lib encryption, ProGuard keep rules, and CI wiring."""
import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
APP = REPO / 'android/app'
JAVA = APP / 'src/main/java'
NX = JAVA / 'dev/nxnative/android'
PEANUTS = JAVA / 'dev/peanuts'
ONDEVICE = APP / 'src/ondevice/java/dev/nxnative/android'


def read(p):
    return p.read_text(encoding='utf-8')


class ManifestAndGate(unittest.TestCase):
    def test_manifest_entries(self):
        m = read(APP / 'src/main/AndroidManifest.xml')
        login = re.search(r'<activity[^>]*android:name="\.LoginActivity".*?</activity>', m, re.DOTALL)
        self.assertIsNotNone(login, 'LoginActivity must be declared in AndroidManifest.xml')
        self.assertIn('android:exported="true"', login.group(0))
        self.assertIn('android.intent.action.MAIN', login.group(0))
        self.assertIn('android.intent.category.LAUNCHER', login.group(0))
        self.assertIn('android:windowSoftInputMode="adjustResize"', login.group(0))
        self.assertIn('@style/Theme.Banana', login.group(0))

        main = re.search(r'<activity[^>]*android:name="\.MainActivity"[^>]*(?:/>|>.*?</activity>)', m, re.DOTALL)
        self.assertIsNotNone(main)
        self.assertIn('android:exported="false"', main.group(0))
        self.assertNotIn('android.intent.action.MAIN', main.group(0))

        bridge = re.search(r'<provider[^>]*android:name="\.AuthBridgeProvider"[^>]*/>', m)
        self.assertIsNotNone(bridge)
        self.assertIn('android:exported="false"', bridge.group(0))
        self.assertIn('${applicationId}.authbridge', bridge.group(0))

    def test_all_interactive_entrypoints_gated(self):
        main = read(NX / 'MainActivity.java')
        for hook in ('void onCreate(', 'void onNewIntent(', 'void onResume(', 'void launch('):
            i = main.index(hook)
            self.assertIn('Auth.requireGate(', main[i:i + 250], f'MainActivity {hook} must enforce Auth.requireGate')

        for p in (NX / 'FrontendLaunch.java', NX / 'GameActivity.java', NX / 'ReadinessActivity.java', NX / 'SelftestActivity.java'):
            s = read(p)
            i = s.index('void onCreate(')
            self.assertIn('Auth.requireGate(', s[i:i + 350], f'{p.name} onCreate must enforce Auth.requireGate')

        wp = read(PEANUTS / 'users/WhoPlaysActivity.java')
        i = wp.index('void onCreate(')
        self.assertIn('Auth.requireGate(', wp[i:i + 250], 'WhoPlaysActivity must enforce Auth.requireGate')

        rs = read(PEANUTS / 'build/RuntimeShaders.java')
        self.assertLess(rs.index('AuthBridgeProvider.ensureBackgroundSession('), rs.index('ShaderCapture.intent('),
                        'RuntimeShaders.capture must verify background session before ShaderCapture')

    def test_logout_surfaces_and_ui_rules(self):
        for p in (NX / 'LoginActivity.java', PEANUTS / 'users/UsersPage.java', PEANUTS / 'ui/AboutPage.java'):
            s = read(p)
            for bad in ('·', '•', '–', '—', ' - '):
                for lit in re.findall(r'"([^"\\]*(?:\\.[^"\\]*)*)"', s):
                    self.assertNotIn(bad, lit, f'{p.name} contains forbidden separator {bad!r} in {lit!r}')
        self.assertIn('Auth.performLogout(', read(PEANUTS / 'users/UsersPage.java'))
        self.assertIn('Auth.performLogout(', read(PEANUTS / 'ui/AboutPage.java'))


class NativeProtectionAndBridge(unittest.TestCase):
    def test_native_loader_and_hook_dir(self):
        nat = read(NX / 'Native.java')
        self.assertIn('Integrity.problem(ctx)', nat)
        self.assertIn('Auth.isVerified(ctx)', nat)
        self.assertIn('LibKey.encrypted(ctx)', nat)
        self.assertIn('DM_VK_HOOKDIR', nat)
        self.assertIn('LibKey.hookDir(ctx)', nat)
        self.assertLess(nat.index('System.load(hostSo.getPath())'), nat.index('System.load(launchSo.getPath())'),
                        'host library must be loaded before launch shim')
        self.assertIn('LibKey.forget()', nat)

        self.assertIn('DM_VK_HOOKDIR', read(NX / 'GpuDriver.java'))
        self.assertIn('LibKey.hookDir(', read(NX / 'GpuDriver.java'))
        self.assertIn('DM_VK_HOOKDIR', read(NX / 'SelftestActivity.java'))
        self.assertIn('LibKey.hookDir(', read(NX / 'SelftestActivity.java'))

    def test_pack_service_ue_host_decryption(self):
        ps = read(ONDEVICE / 'PackService.java')
        self.assertIn('AuthBridgeProvider.ensureBackgroundSession(this)', ps)
        self.assertIn('AuthBridgeProvider.fetchKey(this)', ps)
        self.assertIn('LibKey.decryptFile(this, ueHostLib)', ps)
        self.assertIn('PackEngine.setenv("DM_UE_HOST_LIB", ueHostLib)', ps)

    def test_bridge_provider_checks_uid_and_integrity(self):
        bp = read(NX / 'AuthBridgeProvider.java')
        self.assertIn('Binder.getCallingUid() != Process.myUid()', bp)
        self.assertIn('Integrity.problem(c) != null', bp)


class BuildProguardAndCi(unittest.TestCase):
    def test_proguard_keeps_jni_and_reflection_targets(self):
        pg = read(APP / 'proguard-rules.pro')
        for token in (
            'native <methods>',
            'dev.nxnative.android.BuildConfig',
            'dev.nxnative.android.Native',
            'dev.nxnative.android.PackEngine',
            'dev.nxnative.android.PackNative',
            'dev.peanuts.Bridge',
            'dev.peanuts.importer.Native',
            'io.github.davdxpx.mistel.mncf.**',
            'dev.nxnative.android.GameSettings',
            'dev.nxnative.android.MainActivity',
            'dev.nxnative.android.AuthBridgeProvider',
            'dev.nxnative.android.LoginActivity',
        ):
            self.assertIn(token, pg, f'proguard-rules.pro missing {token}')

    def test_gradle_hardening_and_selective_encryption(self):
        g = read(APP / 'build.gradle')
        self.assertIn('peanutsHardened', g)
        self.assertIn('minifyEnabled peanutsHardened', g)
        self.assertIn('debuggable !peanutsHardened', g)
        self.assertIn('finalizeDsl', g)
        self.assertIn('EXPECTED_CERT_SHA256', g)
        self.assertIn('NX_INTEGRITY_ENFORCE', g)
        self.assertIn('encryptReleaseLibs', g)
        self.assertIn("'**/libnxhost*.so', '**/libnxlaunch*.so'", g)
        for plain_lib in ('libnximport', 'libnxadreno', 'libhook_impl', 'libmain_hook'):
            self.assertNotIn(f'**/{plain_lib}*.so', g)

    def test_workflow_release_and_fallback(self):
        wf = read(REPO / '.github/workflows/build-apk.yml')
        self.assertIn('ANDROID_LIB_KEY', wf)
        self.assertIn('ANDROID_RELEASE_KEYSTORE_B64', wf)
        self.assertIn('证书/saierda.keystore', wf)
        self.assertIn('7fba918f7aae18055d04ed6f09a38ccac0171cac5af99aa0146bb6e2049115cf', wf)
        self.assertIn('apksigner', wf)
        self.assertIn('EXPECTED_CERT_SHA256', wf)
        self.assertIn('assets/nxlibs/libnxhost.so.bin', wf)
        self.assertIn('证书/saierda.keystore', read(APP / 'build.gradle'))
        self.assertTrue((REPO / '证书/saierda.keystore').is_file())


if __name__ == '__main__':
    unittest.main()
