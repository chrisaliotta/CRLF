"""A language server that answers by rote, for tests/autocomplete_tests.py.

It speaks the framing and the few requests scripts/autocomplete.py sends.
A definition is answered by the line it was asked on, so a test picks the
shape of the answer by where it asks:

    line 1   one Location, in the file that was asked about
    line 2   a list of LocationLinks, the first in C:/lib/other.h, with the
             drive's colon percent-encoded as some servers send it
    other    null
"""

import json
import sys


def read_message():
    length = None
    while True:
        line = sys.stdin.buffer.readline()
        if not line:
            return None
        if line in (b"\r\n", b"\n"):
            break
        key, _, value = line.decode("ascii").partition(":")
        if key.strip().lower() == "content-length":
            length = int(value.strip())
    return json.loads(sys.stdin.buffer.read(length).decode("utf-8"))


def send(message):
    body = json.dumps(message).encode("utf-8")
    sys.stdout.buffer.write(("Content-Length: %d\r\n\r\n" % len(body)).encode("ascii") + body)
    sys.stdout.buffer.flush()


def span(line, character):
    return {"start": {"line": line, "character": character}, "end": {"line": line, "character": character + 3}}


def definition(params):
    line = params["position"]["line"] + 1
    if line == 1:
        return {"uri": params["textDocument"]["uri"], "range": span(2, 4)}
    if line == 2:
        return [
            {"targetUri": "file:///c%3A/lib/other.h", "targetRange": span(9, 0), "targetSelectionRange": span(9, 6)},
            {"targetUri": "file:///c%3A/lib/second.h", "targetRange": span(0, 0), "targetSelectionRange": span(0, 0)},
        ]
    return None


def main():
    while True:
        message = read_message()
        if message is None:
            return
        if "id" not in message:
            continue
        method = message.get("method")
        if method == "initialize":
            result = {"capabilities": {"completionProvider": {"triggerCharacters": ["."]}}}
        elif method == "textDocument/definition":
            result = definition(message["params"])
        else:
            result = []
        send({"jsonrpc": "2.0", "id": message["id"], "result": result})


if __name__ == "__main__":
    main()
