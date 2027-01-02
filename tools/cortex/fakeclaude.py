#!/usr/bin/env python3
"""fakeclaude : un faux serveur de l'API Messages d'Anthropic, pour essayer Claude Code avec la mémoire (Cortex) sans
aucun vrai fournisseur ni aucune vraie clé (docs/etude/SECOND-CERVEAU.md §14.4).

    python3 -I tools/cortex/fakeclaude.py [--port 8098] [--host 127.0.0.1] [--log FICHIER] [--query MOTS]

Claude Code s'y branche par ANTHROPIC_BASE_URL=http://HOST:PORT et ANTHROPIC_API_KEY=n-importe-quoi (sous QEMU, la
machine invitée joint le PC en 10.0.2.2 : --host 0.0.0.0).

Le scénario, quand le premier message de l'utilisateur contient « cortex-essai » :
  0. si les outils MCP sont différés (Claude Code récent : ToolSearch), le modèle les charge par ToolSearch ;
  1. il appelle memory_search (query = --query) ;
  2. avec son résultat, il appelle memory_propose (une note « Essai de Cortex » qui cite le premier résultat) ;
  3. avec la réponse de la proposition, il conclut par un texte.
Quand il contient « c'est une consolidation » (la consigne « Consolider » de Cortex), même chemin, mais la proposition
est une fusion (« Consolidation : … », qui cite la note trouvée) et le texte final fait la liste de ce qui est proposé.
Quand le dernier message de l'utilisateur est la demande de clôture de l'app de Cortex (« La séance se termine »),
il répond par le bloc JSON de deux notes à garder (une sûre, une avec doute). Toute autre requête (titre de la
séance, vérifications) reçoit un court texte. count_tokens : un nombre fixe.

Il répond aussi sur /v1/chat/completions (compatible OpenAI : l'agent intégré de Cortex, étape 9), le même scénario :
la requête est traduite (messages, tool_calls, rôle tool), la réponse rendue en chat.completion(.chunk) ; outils
cortex_memory_*. --key : la clé attendue (Authorization: Bearer) ; le journal dit seulement si elle était la bonne.

Le journal (--log, une ligne JSON par requête) dit pour chaque requête : le chemin, le modèle, les outils memory_*
offerts, si le briefing de Cortex (« Mémoire de l'utilisateur (Cortex) ») est dans le contexte, et le texte des
résultats d'outils, et lesquels des textes --find (répétable) y sont. Il n'écrit jamais les en-têtes d'authentification. Bibliothèque standard seule.
"""
import argparse
import http.server
import json
import sys
import threading

A = None
LOCK = threading.Lock()
BRIEF_MARK = "Mémoire de l'utilisateur (Cortex)"


def texts(content):
    """Tout le texte d'un contenu de message (chaîne ou blocs, résultats d'outils compris)."""
    if isinstance(content, str):
        return [content]
    out = []
    for b in content or []:
        if not isinstance(b, dict):
            continue
        if b.get("type") == "text":
            out.append(b.get("text", ""))
        elif b.get("type") == "tool_result":
            out.extend(texts(b.get("content")))
    return out


def tool_results(msg):
    """Les résultats d'outils d'un message : [(tool_use_id, texte, erreur)]."""
    res = []
    if isinstance(msg.get("content"), list):
        for b in msg["content"]:
            if isinstance(b, dict) and b.get("type") == "tool_result":
                res.append((b.get("tool_use_id", ""), "\n".join(texts(b.get("content"))), bool(b.get("is_error"))))
    return res


def tool_uses(messages):
    """L'outil appelé par chaque tool_use_id des réponses précédentes."""
    names = {}
    for m in messages:
        if m.get("role") == "assistant" and isinstance(m.get("content"), list):
            for b in m["content"]:
                if isinstance(b, dict) and b.get("type") == "tool_use":
                    names[b.get("id")] = b.get("name")
    return names


def scripted(messages):
    """--script : ce que dit le scénario de la dernière demande (la première clé qu'elle contient), un pas par résultat
    d'outil rendu depuis : un texte, ou [outil, entrée]. {last} : le dernier résultat ; None : aucun scénario."""
    start, ask = 0, ""
    for i, m in enumerate(messages):
        if m.get("role") == "user" and not tool_results(m):
            start, ask = i, "\n".join(texts(m.get("content")))
    steps = next((v for k, v in A.script.items() if k in ask), None)
    if steps is None:
        return None
    done = [r for m in messages[start + 1:] for r in tool_results(m)]
    if len(done) >= len(steps):
        return ("text", "fini")
    step = steps[len(done)]
    last = done[-1][1] if done else ""
    fill = lambda x: x.replace("{last}", last) if isinstance(x, str) else x
    if isinstance(step, str):
        return ("text", fill(step))
    return ("tool", step[0], {k: fill(v) for k, v in step[1].items()})


def decide(body):
    """La réponse du faux modèle : ("text", texte) ou ("tool", nom, entrée)."""
    if A.script:
        return scripted(body.get("messages") or []) or ("text", "ok")
    tools = [t.get("name", "") for t in body.get("tools") or []]
    messages = body.get("messages") or []
    first = "\n".join(texts(messages[0].get("content"))) if messages else ""
    # les noms des outils : mcp__cortex__memory_search (Claude Code), cortex_memory_search (claude-acp, Vibe)
    search, propose = "mcp__cortex__memory_search", "mcp__cortex__memory_propose"
    if "cortex_memory_search" in tools:
        search, propose = "cortex_memory_search", "cortex_memory_propose"
    last = messages[-1] if messages else {}
    if last.get("role") == "user" and not tool_results(last) and "La séance se termine" in "\n".join(texts(last.get("content"))):
        notes = [
            {"title": "Essai de clôture de Cortex", "type": "decision", "body": "La clôture propose les notes à garder.",
             "projects": ["essai"], "tags": ["cortex"], "sure": True},
            {"title": "Une note douteuse", "type": "note", "body": "Peut-être utile.", "tags": ["essai"], "sure": False},
        ]
        return ("text", "Voici ce qui vaut d'être gardé :\n```json\n" + json.dumps(notes, ensure_ascii=False) + "\n```")
    consolidate = "c'est une consolidation" in first
    if "cortex-essai" not in first and not consolidate:
        return ("text", "ok")
    results = tool_results(messages[-1])
    called, text, err = "", "", False
    if results:
        tid, text, err = results[-1]
        called = tool_uses(messages).get(tid, "")
    # les outils MCP différés (Claude Code récent) : les charger par ToolSearch, comme un vrai modèle
    if search not in tools:
        if "ToolSearch" in tools and called != "ToolSearch" and search in json.dumps(messages, ensure_ascii=False):
            return ("tool", "ToolSearch", {"query": f"select:{search},{propose}", "max_results": 5})
        return ("text", "les outils de la mémoire ne sont pas offerts")
    if not results or called == "ToolSearch":
        return ("tool", search, {"query": A.query})
    if called == search:
        note = ""
        try:
            hits = json.loads(text)
            note = hits[0]["note"] if hits else ""
        except (ValueError, KeyError, TypeError, IndexError):
            pass
        if consolidate:
            return ("tool", propose, {
                "title": "Consolidation : fusion des notes d'essai",
                "body": f"Fusion proposée par la consolidation : garde le meilleur de {note or 'rien'}.",
                "domains": ["essai"], "tags": ["cortex"]})
        return ("tool", propose, {
            "title": "Essai de Cortex",
            "body": f"L'agent a cherché « {A.query} » dans la mémoire et trouvé {note or 'rien'}.",
            "domains": ["essai"], "tags": ["cortex"]})
    if consolidate:
        return ("text", "Proposé : 1 fusion (Consolidation : fusion des notes d'essai). Laissé : le reste, à jour.")
    return ("text", f"fini : {text.strip()[:200]}" + (" (erreur)" if err else ""))


def sse(handler, events):
    handler.send_response(200)
    handler.send_header("Content-Type", "text/event-stream")
    handler.send_header("Cache-Control", "no-cache")
    handler.send_header("Connection", "close")
    handler.end_headers()
    for name, data in events:
        handler.wfile.write(f"event: {name}\ndata: {json.dumps(data)}\n\n".encode())
    handler.wfile.flush()


def message(model, n, answer):
    if answer[0] == "tool":
        block = {"type": "tool_use", "id": f"toolu_essai_{n}", "name": answer[1], "input": answer[2]}
        stop = "tool_use"
    else:
        block = {"type": "text", "text": answer[1]}
        stop = "end_turn"
    return {"id": f"msg_essai_{n}", "type": "message", "role": "assistant", "model": model, "content": [block],
            "stop_reason": stop, "stop_sequence": None, "usage": {"input_tokens": 50, "output_tokens": 20}}


def stream_events(msg):
    head = dict(msg, content=[], stop_reason=None)
    ev = [("message_start", {"type": "message_start", "message": head})]
    b = msg["content"][0]
    if b["type"] == "tool_use":
        ev.append(("content_block_start", {"type": "content_block_start", "index": 0,
                                           "content_block": {"type": "tool_use", "id": b["id"], "name": b["name"], "input": {}}}))
        ev.append(("content_block_delta", {"type": "content_block_delta", "index": 0,
                                           "delta": {"type": "input_json_delta", "partial_json": json.dumps(b["input"])}}))
    else:
        ev.append(("content_block_start", {"type": "content_block_start", "index": 0, "content_block": {"type": "text", "text": ""}}))
        ev.append(("content_block_delta", {"type": "content_block_delta", "index": 0, "delta": {"type": "text_delta", "text": b["text"]}}))
    ev.append(("content_block_stop", {"type": "content_block_stop", "index": 0}))
    ev.append(("message_delta", {"type": "message_delta", "delta": {"stop_reason": msg["stop_reason"], "stop_sequence": None},
                                 "usage": {"output_tokens": 20}}))
    ev.append(("message_stop", {"type": "message_stop"}))
    return ev


def from_openai(body):
    """Une requête chat/completions dans la forme de /v1/messages (ce que lit decide)."""
    system, msgs = [], []
    for m in body.get("messages") or []:
        role, content = m.get("role"), m.get("content")
        if role == "system":
            system.append(content if isinstance(content, str) else json.dumps(content, ensure_ascii=False))
        elif role == "tool":
            block = {"type": "tool_result", "tool_use_id": m.get("tool_call_id", ""), "content": content or ""}
            if msgs and msgs[-1]["role"] == "user" and isinstance(msgs[-1]["content"], list) and tool_results(msgs[-1]):
                msgs[-1]["content"].append(block)
            else:
                msgs.append({"role": "user", "content": [block]})
        elif role == "assistant":
            blocks = [{"type": "text", "text": content}] if content else []
            for c in m.get("tool_calls") or []:
                f = c.get("function") or {}
                try:
                    args = json.loads(f.get("arguments") or "{}")
                except ValueError:
                    args = {"_illisible": f.get("arguments")}
                blocks.append({"type": "tool_use", "id": c.get("id"), "name": f.get("name"), "input": args})
            msgs.append({"role": "assistant", "content": blocks})
        else:
            msgs.append({"role": "user", "content": content if isinstance(content, str) else json.dumps(content, ensure_ascii=False)})
    tools = [{"name": (t.get("function") or {}).get("name", "")} for t in body.get("tools") or []]
    return {"model": body.get("model"), "system": "\n".join(system), "messages": msgs, "tools": tools, "stream": body.get("stream")}


def openai_reply(handler, model, n, answer, stream):
    usage = {"prompt_tokens": 50, "completion_tokens": 20, "total_tokens": 70}
    if answer[0] == "tool":
        call = {"id": f"call_essai_{n}", "type": "function",
                "function": {"name": answer[1], "arguments": json.dumps(answer[2], ensure_ascii=False)}}
        message, finish = {"role": "assistant", "content": None, "tool_calls": [call]}, "tool_calls"
    else:
        message, finish = {"role": "assistant", "content": answer[1]}, "stop"
    if not stream:
        return handler.reply(200, {"id": f"chatcmpl-essai-{n}", "object": "chat.completion", "model": model,
                                   "choices": [{"index": 0, "message": message, "finish_reason": finish}], "usage": usage})
    handler.send_response(200)
    handler.send_header("Content-Type", "text/event-stream")
    handler.send_header("Cache-Control", "no-cache")
    handler.send_header("Connection", "close")
    handler.end_headers()

    def chunk(delta, fin=None, extra=None):
        c = {"id": f"chatcmpl-essai-{n}", "object": "chat.completion.chunk", "model": model,
             "choices": [{"index": 0, "delta": delta, "finish_reason": fin}] if delta is not None else []}
        c.update(extra or {})
        handler.wfile.write(b"data: " + json.dumps(c, ensure_ascii=False).encode() + b"\n\n")

    chunk({"role": "assistant", "content": ""})
    if answer[0] == "tool":
        # (les arguments en morceaux, comme le font les vraies API)
        a = message["tool_calls"][0]["function"]["arguments"]
        chunk({"tool_calls": [{"index": 0, "id": f"call_essai_{n}", "type": "function", "function": {"name": answer[1], "arguments": ""}}]})
        step = max(1, len(a) // 3)
        for i in range(0, len(a), step):
            chunk({"tool_calls": [{"index": 0, "function": {"arguments": a[i:i + step]}}]})
    else:
        chunk({"reasoning_content": "je réfléchis"})
        for i in range(0, len(answer[1]), 40):
            chunk({"content": answer[1][i:i + 40]})
    chunk({}, finish)
    chunk(None, extra={"usage": usage})
    handler.wfile.write(b"data: [DONE]\n\n")
    handler.wfile.flush()
    handler.close_connection = True


COUNT = [0]


class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def reply(self, code, obj):
        data = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        self.log({"path": self.path, "method": "GET"})
        self.reply(200, {"data": [], "has_more": False})

    def do_HEAD(self):
        self.send_response(200)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def do_POST(self):
        n = int(self.headers.get("Content-Length") or 0)
        raw = self.rfile.read(n)
        try:
            body = json.loads(raw or b"{}")
        except ValueError:
            body = {}
        path = self.path.split("?")[0]
        if path.endswith("/count_tokens"):
            self.log({"path": path})
            return self.reply(200, {"input_tokens": 1000})
        oai = path.endswith("/chat/completions")
        key_ok = None
        if oai:
            key_ok = not A.key or self.headers.get("Authorization", "") == f"Bearer {A.key}"
            if not key_ok:
                self.log({"path": path, "key_ok": False})
                return self.reply(401, {"error": {"message": "Incorrect API key provided", "type": "invalid_request_error"}})
            body = from_openai(body)
        if not path.endswith("/v1/messages") and not oai:
            self.log({"path": path, "method": "POST"})
            return self.reply(404, {"type": "error", "error": {"type": "not_found_error", "message": path}})
        with LOCK:
            COUNT[0] += 1
            k = COUNT[0]
        everything = json.dumps(body, ensure_ascii=False)
        answer = decide(body)
        messages = body.get("messages") or []
        self.log({
            "n": k, "path": path, "model": body.get("model"), "stream": bool(body.get("stream")),
            "memory_tools": sorted(t.get("name", "") for t in body.get("tools") or [] if "memory_" in t.get("name", "")),
            "system_brief": BRIEF_MARK in json.dumps(body.get("system"), ensure_ascii=False),
            "tools": [t.get("name", "") for t in body.get("tools") or []], "deferred": sorted(t.get("name", "") for t in body.get("tools") or [] if t.get("defer_loading")),
            "mentions_cortex": "mcp__cortex" in everything,
            "brief": BRIEF_MARK in everything,
            "found": [s for s in A.find if s in everything],
            "results": [r[1][:400] for r in tool_results(messages[-1])] if messages else [],
            "answer": answer[1] if answer[0] == "tool" else "texte",
            **({"key_ok": key_ok} if oai else {}),
        })
        if oai:
            return openai_reply(self, body.get("model") or "fake", k, answer, bool(body.get("stream")))
        msg = message(body.get("model", "fake"), k, answer)
        if body.get("stream"):
            sse(self, stream_events(msg))
        else:
            self.reply(200, msg)

    def log(self, entry):
        if A.log:
            with LOCK, open(A.log, "a", encoding="utf-8") as f:
                f.write(json.dumps(entry, ensure_ascii=False) + "\n")


def main():
    global A
    p = argparse.ArgumentParser()
    p.add_argument("--port", type=int, default=8098)
    p.add_argument("--host", default="127.0.0.1")
    p.add_argument("--log")
    p.add_argument("--query", default="accusés")
    p.add_argument("--find", action="append", default=[], help="un texte dont le journal dit s'il est dans la requête")
    p.add_argument("--key", default="", help="chat/completions : la clé attendue (Bearer)")
    p.add_argument("--script", help="un fichier JSON {mots de la demande: [pas…]} ; un pas : un texte, ou [outil, entrée] "
                   "(teamtest.py, escapetest.py)")
    A = p.parse_args()
    if A.script:
        with open(A.script, encoding="utf-8") as f:
            A.script = json.load(f)
    srv = http.server.ThreadingHTTPServer((A.host, A.port), H)
    print(f"fakeclaude : http://{A.host}:{A.port}", file=sys.stderr, flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
