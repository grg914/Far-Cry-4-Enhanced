"""Static checks for the private direct DLAA build configuration.

The private proxy is compiled only on the owner's machine (MSVC + private SDK),
so hosted CI cannot build it. These checks catch configuration regressions
that CI would otherwise miss, such as the missing C++17 requirement that broke
the first private build of ddaf848 (MSVC C7525 on inline variables).
"""
import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


class DirectDlaaBuildConfig(unittest.TestCase):
    def test_runtime_propagates_cxx17(self):
        text = (ROOT / "native-runtime" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertRegex(text, r"target_compile_features\(FC4DirectRuntime PUBLIC cxx_std_(17|20)\)")

    def test_private_proxy_requires_cxx17(self):
        text = (ROOT / "private-ngx" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertRegex(text, r"target_compile_features\(FC4DirectDlaaProxy PRIVATE cxx_std_(17|20)\)")

    def test_every_private_target_states_a_standard(self):
        # private-ngx sets no global CMAKE_CXX_STANDARD: each target it defines
        # must request C++17 itself or link FC4DirectRuntime / fc4_ngx_frame.
        text = (ROOT / "private-ngx" / "CMakeLists.txt").read_text(encoding="utf-8")
        if re.search(r"set\(CMAKE_CXX_STANDARD", text):
            return
        for target in re.findall(r"add_(?:library|executable)\((\w+)", text):
            with self.subTest(target=target):
                own = re.search(rf"target_compile_features\({target} \w+ cxx_std_", text)
                via = re.search(rf"target_link_libraries\({target} [^)]*(FC4DirectRuntime|fc4_ngx_frame)", text)
                self.assertTrue(own or via, f"{target} does not request C++17")


if __name__ == "__main__":
    unittest.main()
