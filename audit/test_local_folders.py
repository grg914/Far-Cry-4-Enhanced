"""Single local work folder (%LOCALAPPDATA%\\FarCry4Enhanced) and its cleanup script."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NGX = ROOT / 'private-ngx'


def read(name):
    return (NGX / name).read_text(encoding='utf-8')


class LocalFolders(unittest.TestCase):
    def test_scripts_use_single_work_folder(self):
        paths = read('fc4_paths.ps1')
        self.assertIn("[Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData)", paths)
        self.assertIn("Join-Path $local 'FarCry4Enhanced'", paths)
        mods = read('fc4e_mods.ps1')
        self.assertIn("[Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData)", mods)
        self.assertIn("Join-Path $local 'FarCry4Enhanced'", mods)
        build = read('build_private_proxy.ps1')
        self.assertIn(". (Join-Path $PSScriptRoot 'fc4_paths.ps1')", build)
        self.assertIn('$work = Ensure-Directory (Get-FC4WorkRoot)', build)
        self.assertIn("$build = Join-Path $builds ('build-'", build)
        self.assertNotIn("'FC4NgxProxy'", build)
        # Old builds are pruned only after the new one succeeded.
        self.assertLess(build.index("'--target','FC4DirectDlaaChecks'"), build.index('Remove-OldBuilds $builds $build'))
        self.assertIn("'SendToRecycleBin'", build)
        run = read('run_direct_dlaa.ps1')
        self.assertIn("(Join-Path (Get-FC4WorkRoot) 'builds'), (Get-FC4LegacyBuildRoot)", run)
        self.assertIn('if (-not (Test-FC4NgxSdkRoot $sdk)) { $sdk = Resolve-FC4NgxSdkRoot', run)
        corpus = (ROOT / 'audit/run_shader_corpus.ps1').read_text(encoding='utf-8')
        self.assertIn("'FarCry4Enhanced\\corpus\\'", corpus)
        for text in (paths, build, run, read('clean_local_folders.ps1')):
            self.assertTrue(text.isascii())  # Windows PowerShell 5.1 reads BOM-less files as ANSI

    def test_private_presentation_preflight(self):
        graph = read("CMakeLists.txt")
        self.assertIn('COMMAND "$<TARGET_FILE:warp_direct_dlaa_test>" native', graph)
        self.assertNotIn('COMMAND "$<TARGET_FILE:warp_dx12_present_test>"', graph)
        self.assertIn('--no-tests=error -R "^native_warp_(dx12_present|directcomposition)$"', graph)
        self.assertIn('warp_dx12_present_test warp_dcomp_test', graph)
        self.assertIn("optional API preflight may skip", read("build_private_proxy.ps1"))
        self.assertIn('native_warp_dx12_present native_warp_directcomposition PROPERTIES SKIP_RETURN_CODE 77',
                      (ROOT / "native-runtime/CMakeLists.txt").read_text(encoding="utf-8"))

    def test_runtime_inventory_is_not_an_sdk_replacement(self):
        build = read('build_private_proxy.ps1')
        run = read('run_direct_dlaa.ps1')
        self.assertIn("$runtimeDirectory=Join-Path $NgxSdkRoot 'lib\\Windows_x86_64\\rel'", build)
        self.assertIn("Copy-FC4LocalRuntimeInventory $NeuralRuntimeDir $runtimeDirectory", build)
        self.assertLess(build.index('Copy-FC4LocalRuntimeInventory $NeuralRuntimeDir'), build.index('$directReceipt = [ordered]'))
        self.assertIn("local_runtime_execution_qualified", build)
        self.assertIn("$NeuralRuntimeDir=$runtime", run)
        self.assertNotIn("Join-Path $Build 'runtime-source'", run)
        self.assertIn("New-FC4RuntimePair $warpRuntime", run)
        self.assertNotIn('FC4_ENHANCED_NGX_RUNTIME = $NeuralRuntimeDir', run)

    def test_cleanup_touches_only_project_folders(self):
        clean = read('clean_local_folders.ps1')
        names = set(re.findall(r"Top-Dir '([^']+)'", clean))
        self.assertEqual(names, {'FC4NgxProbe', 'FC4NgxProxy', 'FC4Corpus', 'DBG'})
        known = clean.split('$known = [ordered]@{', 1)[1].split('}', 1)[0]
        self.assertEqual(set(re.findall(r"'(FC4\w+)'\s*=", known)),
                         {'FC4NgxProxy', 'FC4NgxProbe', 'FC4CrashCapture', 'FC4DebugSymbols', 'FC4NgxReports', 'FC4Corpus'})
        self.assertIn("$prototypeRe = '^FC4-?(Prototype|Offline|Test)-[0-9a-f]'", clean)
        self.assertIn("-Filter 'FarCry4*.dmp'", clean)
        # On the Desktop only the old probe build folder, never the DLSS stash.
        self.assertIn("(Join-Path $desktop 'FC4NgxProbe')", clean)
        self.assertNotIn('GAME', clean)
        self.assertIn("$allowed = (Under $r.Path $local) -or ($desktopProbe -and $r.Path -eq $desktopProbe.FullName)", clean)
        # A different nvngx DLL is kept, never recycled.
        self.assertIn("'ngx-dll-extra'", clean)
        for other in ('Battle.net', 'Epic', 'NVIDIA', 'Packages', 'Temp', 'Ubisoft'):
            self.assertNotIn(other + "'", clean)
        # DBG (WinDbg cache) only on request.
        self.assertIn('if ($AvecCacheWinDbg) {', clean)

    def test_cleanup_order_keeps_sdk(self):
        clean = read('clean_local_folders.ps1')
        apply = clean.split('# ------------------------------------------------------------ apply', 1)[1]
        self.assertLess(clean.index('if ($Apercu) {'), clean.index("Read-Host 'Appliquer ce plan ? [o/N]'"))
        self.assertLess(clean.index("Read-Host 'Appliquer ce plan ? [o/N]'"), clean.index('# ------------------------------------------------------------ apply'))
        moves = apply.index('[IO.Directory]::Move(')
        check = apply.index('if (-not (Test-FC4NgxSdkRoot $sdkFinal))')
        recycle = apply.index("[Microsoft.VisualBasic.FileIO.FileSystem]::DeleteDirectory($r.Path, 'OnlyErrorDialogs', 'SendToRecycleBin')")
        self.assertLess(moves, check)
        self.assertLess(check, recycle)
        self.assertIn('Securite : $k serait retire avec', clean)
        self.assertIn("FC4NgxProbe et FC4NgxProxy sont gardes par securite.", clean)


if __name__ == '__main__':
    unittest.main()
