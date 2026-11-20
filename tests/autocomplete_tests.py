"""Confirms how the completion script answers a definition request.

Ctrl+click in the editor asks scripts/autocomplete.py where a name is
defined, and the script asks the language server. The editor opens whatever
path comes back, so the reply has to be a path the editor can open and a
position counted the way the editor counts, whichever of its three answer
shapes the server chose. A request the script cannot answer must still get
a reply, with no path, because that is what tells the editor to look the
name up itself. No real language server is started: tests/fake_language_server.py
plays one. See docs/autocomplete.md and
docs/decisions/0021-definitions-come-from-the-completion-script.md.

    python tests/autocomplete_tests.py
"""

import os
import queue
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "scripts"))

import autocomplete  # noqa: E402

FAKE_SERVER = os.path.join(HERE, "fake_language_server.py")


class DefinitionTests(unittest.TestCase):
    def setUp(self):
        # What the script would write to the editor, one object per line.
        self.replies = queue.Queue()
        patcher = mock.patch.object(autocomplete, "reply", self.replies.put)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.path = os.path.join(self.folder.name, "main.cpp")
        route = autocomplete.Route(
            "fake", [sys.executable, FAKE_SERVER], self.folder.name, "cpp", "fake server", None, "fake server not found"
        )
        self.worker = autocomplete.Worker(route)
        self.addCleanup(self.stop_server)

    def stop_server(self):
        if self.worker.server:
            self.worker.server.proc.kill()
            self.worker.server.proc.wait()

    def ask(self, line, column=1):
        """Sends one definition request and returns its reply. State lines are skipped."""
        self.worker.put(
            {
                "kind": "definition",
                "id": 7,
                "revision": 3,
                "path": self.path,
                "line": line,
                "column": column,
                "text": "int a;\nint b;\nint c;\n",
                "language": "cpp",
            }
        )
        while True:
            reply = self.replies.get(timeout=30)
            if reply.get("kind") == "definition":
                return reply

    def test_a_location_becomes_a_path_and_a_position_counted_from_one(self):
        # The server counts lines and characters from zero and names files
        # by URI. The editor counts from one and opens paths.
        reply = self.ask(1)
        self.assertEqual(os.path.normcase(os.path.normpath(reply["path"])), os.path.normcase(self.path))
        self.assertEqual((reply["line"], reply["column"]), (3, 5))
        # The editor matches the reply to its request by these.
        self.assertEqual((reply["id"], reply["revision"]), (7, 3))

    def test_the_first_link_is_used_and_its_drive_is_decoded(self):
        # Some servers answer with links, several of them, and percent-encode
        # the colon after a drive letter. The editor is given one path it
        # can open, at the name inside the target, not at the start of it.
        reply = self.ask(2)
        self.assertEqual(reply["path"], "c:/lib/other.h")
        self.assertEqual((reply["line"], reply["column"]), (10, 7))

    def test_no_definition_is_a_reply_with_no_path(self):
        # The editor falls back to its own lookup when the reply has no
        # path. Silence would leave the click doing nothing.
        reply = self.ask(3)
        self.assertNotIn("path", reply)
        self.assertEqual(reply["id"], 7)

    def test_a_file_no_server_answers_for_still_gets_a_reply(self):
        # main() answers this way for an unsupported extension and for a
        # server that is not installed.
        autocomplete.answer_empty({"kind": "definition", "id": 9, "revision": 1, "path": self.path})
        reply = self.replies.get(timeout=5)
        self.assertEqual(reply, {"id": 9, "revision": 1, "kind": "definition"})


if __name__ == "__main__":
    unittest.main()
