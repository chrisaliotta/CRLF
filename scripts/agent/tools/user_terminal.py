"""Tools that work in the terminals the user has open in the editor.

These are the user's own shells, not the ones run_terminal_cmd starts: the
user sees every keystroke and can type between two of them. The editor only
lists the terminals, reads one, and types into one, asking the user first.
Deciding when a command has finished printing is done here, by reading the
terminal until its text stops changing. Only CRLF answers these methods.
"""

import json
import time

from . import boolean, integer, schema, string

# The end of the terminal is the part that matters.
TERMINAL_LIMIT = 8000
LIST_LIMIT = 2000
DEFAULT_WAIT = 30
POLL_SECONDS = 0.25
# A terminal whose text has not changed for this long has printed what it was going to.
SETTLE_SECONDS = 1.0

TERMINAL = string("A terminal's id from list_terminals. The default is the terminal the user last used")


def register(registry, context):
    if not registry.crlf_client:
        return
    registry.define(
        "list_terminals", "The terminals the user has open: each one's id and name, and which one they last used.",
        schema({}), "read", list_terminals, lambda a: "List the terminals", LIST_LIMIT)
    registry.define(
        "read_terminal", "The end of the text in one of the user's terminals: scrollback and screen.",
        schema({"terminal": TERMINAL}), "read", read_terminal, lambda a: "Read the terminal", TERMINAL_LIMIT)
    registry.define(
        "send_terminal", "Type into one of the user's terminals, as if they had typed it, and return what the "
                         "terminal printed afterwards. The user is asked first and sees it happen. Use it when "
                         "the user wants a command run in the shell they are working in; use run_terminal_cmd for "
                         "your own commands. It returns once the terminal has been quiet for a second, so read a "
                         "long command's later output with read_terminal.",
        schema({"text": string("What to type: usually one command line"),
                "enter": boolean("Press Enter after the text. The default is true; false leaves the text at the "
                                 "prompt for the user to run"),
                "terminal": TERMINAL,
                "wait_seconds": integer("The longest to wait for the terminal to go quiet. The default is %d"
                                        % DEFAULT_WAIT)}, ["text"]),
        "execute", send_terminal, lambda a: "Type %s into the terminal" % a.get("text", ""), TERMINAL_LIMIT + 200)


def _target(arguments):
    """The params that name the terminal. The id is the editor's to check."""
    return {"terminal": str(arguments["terminal"])} if arguments.get("terminal") else {}


def _read(context, target):
    return context.request("_crlf/terminal/read", target)["text"]


def list_terminals(context, arguments):
    terminals = context.request("_crlf/terminal/list", {})["terminals"]
    return json.dumps(terminals, indent=1, ensure_ascii=False), [], []


def read_terminal(context, arguments):
    return _read(context, _target(arguments))[-TERMINAL_LIMIT:], [], []


def _settle(context, target, before, wait):
    """Reads the terminal until its text has changed from `before` and then
    stayed the same for SETTLE_SECONDS, or until `wait` seconds have passed
    or the turn is cancelled. Returns the text, and whether it settled."""
    deadline = time.monotonic() + wait
    text, changed = before, time.monotonic()
    while time.monotonic() < deadline and not context.cancel.wait(POLL_SECONDS):
        latest = _read(context, target)
        if latest != text:
            text, changed = latest, time.monotonic()
        elif text != before and time.monotonic() - changed >= SETTLE_SECONDS:
            return text, True
    return text, False


def _appeared(before, after):
    """What `after` has that `before` did not, from the start of the line
    where they part, so the prompt the text was typed at comes with it."""
    same = 0
    while same < min(len(before), len(after)) and before[same] == after[same]:
        same += 1
    return after[after.rfind("\n", 0, same) + 1:]


def send_terminal(context, arguments):
    target = _target(arguments)
    before = _read(context, target)
    text = arguments["text"] + ("\r" if arguments.get("enter", True) else "")
    context.request("_crlf/terminal/send", dict(target, text=text))
    wait = int(arguments.get("wait_seconds") or DEFAULT_WAIT)
    after, settled = _settle(context, target, before, wait)
    head = "" if settled else ("The terminal had not gone quiet after %d seconds. read_terminal shows what "
                               "follows.\n" % wait)
    return head + _appeared(before, after)[-TERMINAL_LIMIT:], [], []
