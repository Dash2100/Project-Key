# /// script
# dependencies = ["lxml>=6.1"]
# ///
"""Offline regression checks for corpus downloads and dictionary parsing."""
import io
import runpy
import unittest
from pathlib import Path
from urllib.request import Request

from lxml import etree

from https_download import _Redirect, download

entries = runpy.run_path(str(Path(__file__).parent / "bigram-trainer/jmnedict.py"))["entries"]


class SecurityTests(unittest.TestCase):
    def test_schemes(self):
        for url in ("http://example.org", "file:///tmp/test", "data:,test", "https://user@example.org"):
            with self.assertRaises(ValueError):
                download(url)

    def test_redirect(self):
        request = Request("https://example.org/", headers={"Authorization": "test"})
        handler = _Redirect()
        with self.assertRaises(ValueError):
            handler.redirect_request(request, None, 302, "", {}, "http://example.org/")
        target = handler.redirect_request(request, None, 302, "", {}, "https://example.net/")
        self.assertFalse(target.has_header("Authorization"))

    def test_dictionary_entities(self):
        def parse(declaration):
            xml = (f'<!DOCTYPE JMnedict [<!ENTITY name {declaration}>]>'
                   '<JMnedict><entry><r_ele><reb>カナ</reb></r_ele>'
                   '<trans><name_type>&name;</name_type></trans></entry></JMnedict>')
            return list(entries(io.BytesIO(xml.encode())))

        self.assertEqual(parse('"person"'), [("かな", "カナ", ["person"])])
        with self.assertRaises(etree.XMLSyntaxError):
            parse('SYSTEM "file:///nonexistent-project-key-test"')


if __name__ == "__main__":
    unittest.main()
