import importlib.util
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("repository_docs", str(ROOT / "scripts/check-repository-docs.py"))
DOCS = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(DOCS)


class RepositoryDocsTest(unittest.TestCase):
    def test_local_links_check_paths_anchors_and_reference_definitions(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            target = root / "技术 规格.md"
            target.write_text("# 重复 标题\n## 重复 标题\n", encoding="utf-8")
            source = root / "README.md"
            source.write_text(
                "[ok](<技术 规格.md#重复-标题-1>)\n"
                "[remote](https://example.com/missing)\n"
                "[bad heading](<技术 规格.md#missing>)\n"
                "[missing path](no.md)\n"
                "[reference]: <技术 规格.md#missing-reference>\n",
                encoding="utf-8",
            )
            self.assertEqual(list(DOCS.check_links(root, [source, target])), [
                "README.md:3: missing heading anchor: 技术 规格.md#missing",
                "README.md:4: missing target: no.md",
                "README.md:5: missing heading anchor: 技术 规格.md#missing-reference",
            ])

    def test_code_and_comments_do_not_expose_links_or_anchors(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            source = root / "README.md"
            source.write_text(
                "# C++11\n"
                "---\n"
                "~~~sh\n"
                "# Hidden\n"
                "[bad](missing.md)\n"
                "~~~\n"
                "<!-- [bad](missing.md) -->\n"
                "[standard](#c11)\n"
                "[not a heading](#hidden)\n",
                encoding="utf-8",
            )
            self.assertEqual(list(DOCS.check_links(root, [source])), [
                "README.md:9: missing heading anchor: #hidden",
            ])


if __name__ == "__main__":
    unittest.main()
