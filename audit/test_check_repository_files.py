import unittest
from check_repository_files import LIMIT,violations


class RepositoryFilesTests(unittest.TestCase):
    def test_size_and_corpus(self):
        def entry(path,size,kind="blob"):
            return f"100644 {kind} {'a'*40} {size}\t{path}".encode()+b"\0"
        tree=b"".join((entry("docs/ok.md",LIMIT),entry("docs/huge.md",LIMIT+1),
            entry("local/FC4-Corpus-Summary.json",100),entry("fc4-corpus-other.JSON",10),
            entry("name with space.txt",42),entry("dependency","-","commit")))
        self.assertEqual(violations(tree),[("docs/huge.md",LIMIT+1),
            ("local/FC4-Corpus-Summary.json",100),("fc4-corpus-other.JSON",10)])
