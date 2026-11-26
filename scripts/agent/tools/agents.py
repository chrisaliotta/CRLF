"""Tools that start other agents and direct them.

The editor does the starting: an agent here is another conversation in the
user's Agent panel, running one of the project's `agents` entries, which the
user sees, can answer, and can end. The editor asks the user before one is
started and holds the rules: an agent reaches only the ones it started, an
agent that was started by another starts none, and a scope given to one
lies inside this session's own. How the work is divided is decided here, by
the model. Only CRLF answers these methods, and they are offered only with
--orchestrator.
"""

import json
import time

from . import ToolError, full_path, integer, schema, string

LIST_LIMIT = 3000
# The end of an agent's answer is given, as for a command's output.
REPLY_LIMIT = 12000
START_LIMIT = 600
DEFAULT_WAIT = 600
POLL_SECONDS = 1.0
# What the editor calls an agent whose turn is over.
IDLE = ("ready", "ended")

AGENT_ID = string("The id spawn_agent returned")


def register(registry, context):
    if not (registry.crlf_client and context.orchestrator):
        return
    registry.define(
        "spawn_agent", "Start another agent on a task and return its id at once. It is a separate conversation: "
                       "it knows only what the task says, so say what to do, where, and what to report back. "
                       "The user is asked first. Follow it with wait_agent.",
        schema({"agent": string("The name of one of the project's agents. A name that is not one is answered "
                                "with the names that are"),
                "task": string("The whole task, as the agent's first message"),
                "name": string("A short label for the agent, such as tests or parser"),
                "scope": string("A folder, relative to the project, to hold the agent to: it is refused files "
                                "outside it. Leave it out for an agent that needs the whole project")},
               ["agent", "task"]),
        "other", spawn_agent, lambda a: "Start the agent %s" % (a.get("name") or a.get("agent", "")), START_LIMIT)
    registry.define(
        "wait_agent", "Wait until an agent you started has finished its turn, and return how the turn ended and "
                      "what the agent answered. An agent that is waiting for the user's answer is still in its "
                      "turn.",
        schema({"id": AGENT_ID,
                "timeout_seconds": integer("The longest to wait. The default is %d" % DEFAULT_WAIT)}, ["id"]),
        "other", wait_agent, lambda a: "Wait for agent " + str(a.get("id", "")), REPLY_LIMIT + 200)
    registry.define(
        "send_agent", "Send an agent you started another message, such as a correction or the next part of its "
                      "work. Follow it with wait_agent.",
        schema({"id": AGENT_ID, "text": string("The message")}, ["id", "text"]),
        "other", send_agent, lambda a: "Message agent " + str(a.get("id", "")), START_LIMIT)
    registry.define(
        "list_agents", "The agents you started: each one's id, name, scope, and whether it is starting, working, "
                       "waiting for the user, ready, or ended.",
        schema({}), "read", list_agents, lambda a: "List the agents", LIST_LIMIT)
    registry.define(
        "stop_agent", "End an agent you started. Its conversation stays in the user's panel.",
        schema({"id": AGENT_ID}, ["id"]),
        "other", stop_agent, lambda a: "End agent " + str(a.get("id", "")), START_LIMIT)


def _agents(context):
    return context.request("_crlf/agent/list", {})["agents"]


def spawn_agent(context, arguments):
    params = {"agent": arguments["agent"], "task": arguments["task"]}
    if arguments.get("name"):
        params["name"] = arguments["name"]
    if arguments.get("scope"):
        params["scope"] = full_path(context, arguments["scope"])
    agent = context.request("_crlf/agent/spawn", params)["agentId"]
    return "Started the agent with the id %s. wait_agent returns its answer." % agent, [], []


def wait_agent(context, arguments):
    """The editor's wait answers only when the turn ends, which a cancelled
    turn here could not interrupt. So the agent's status is read until its
    turn is over, the timeout passes, or this turn is cancelled, and the
    wait is asked for once it will answer at once."""
    agent = str(arguments["id"])
    timeout = int(arguments.get("timeout_seconds") or DEFAULT_WAIT)
    deadline = time.monotonic() + timeout
    while True:
        listed = [entry for entry in _agents(context) if entry["agentId"] == agent]
        # The id comes from the model.
        if not listed:
            raise ToolError("You have not started an agent with the id %s." % agent)
        if listed[0]["status"] in IDLE:
            break
        if time.monotonic() >= deadline:
            return ("The agent is still %s after %d seconds. Wait again, or end it with stop_agent."
                    % (listed[0]["status"], timeout)), [], []
        if context.cancel.wait(POLL_SECONDS):
            raise ToolError("The wait was cancelled. The agent is still running.")
    result = context.request("_crlf/agent/wait", {"agentId": agent})
    reply = result.get("reply", "")
    cut = " The start of its answer was cut." if len(reply) > REPLY_LIMIT else ""
    return "The agent's turn ended: %s.%s\n\n%s" % (result.get("stopReason") or "no turn yet", cut,
                                                 reply[-REPLY_LIMIT:] or "(It answered nothing.)"), [], []


def send_agent(context, arguments):
    context.request("_crlf/agent/send", {"agentId": str(arguments["id"]), "text": arguments["text"]})
    return "Sent. wait_agent returns its answer.", [], []


def list_agents(context, arguments):
    return json.dumps(_agents(context), indent=1, ensure_ascii=False), [], []


def stop_agent(context, arguments):
    context.request("_crlf/agent/stop", {"agentId": str(arguments["id"])})
    return "Ended agent %s." % arguments["id"], [], []
