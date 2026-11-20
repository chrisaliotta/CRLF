"""A completion script that answers by rote, for tests/CompletionSessionTests.cpp.

It speaks the line protocol in docs/autocomplete.md: one JSON object in, one
out. An open is answered with a ready state. A definition is answered by the
line it was asked on:

    line 1   line 3, column 5 of the file that was asked about
    line 2   line 10, column 7 of a file the editor never named
    other    no path
"""

import json
import os
import sys


def reply(payload):
    print(json.dumps(payload), flush=True)


for line in sys.stdin:
    request = json.loads(line)
    kind = request["kind"]
    if kind == "open":
        reply({"kind": "state", "path": request["path"], "state": "ready", "server": "fake", "message": "ready",
               "triggers": ["."]})
    elif kind == "definition":
        answer = {"kind": "definition", "id": request["id"], "revision": request["revision"]}
        if request["line"] == 1:
            answer.update(path=request["path"], line=3, column=5)
        elif request["line"] == 2:
            answer.update(path=os.path.join(os.path.dirname(request["path"]), "other.h"), line=10, column=7)
        reply(answer)
