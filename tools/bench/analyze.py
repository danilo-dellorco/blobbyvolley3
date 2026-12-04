"""Analysis of match logs (format bv3-matchlog, engine/src/MatchLog.h).

    python -I tools/bench/analyze.py <folder or .jsonl files> [--json out.json]

Works on the logs of blobby-matchbench (tools/bench/run_bench.ps1) and on the
logs of the game (match history: "share data", or adb pull of
/sdcard/Android/data/it.sixpain.blobby3/files/history). Prints:
- results, point reasons per side, rally lengths
- serve / receive: aces (points the receiver never touched), by serve power
  and by where the serve came down
- powers: uses by reason, power shots fired / kept (why), shield saves and
  what came after, powers that ran out unused
- anomalies (lines "ANOMALY" written by the bench) and suspicious patterns
  (streaks of points lost the same way)
"""
import json
import sys
from collections import Counter, defaultdict
from pathlib import Path


def load(path):
    header, events, end = None, [], None
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            o = json.loads(line)
            if o.get("type") == "match":
                header = o
            elif o.get("type") == "end":
                end = o
            else:
                events.append(o)
    return header, events, end


def rallies(events):
    """events split by serve; each rally: list of events up to its point"""
    cur, out = [], []
    for e in events:
        if e["ev"] == "serve" and cur:
            out.append(cur)
            cur = []
        cur.append(e)
    if cur:
        out.append(cur)
    return out


def side_name(h, s):
    for p in h["players"]:
        if p["side"] == s:
            return p["name"] or p.get("script") or s
    return s


def main(argv):
    out_json = None
    if "--json" in argv:
        i = argv.index("--json")
        out_json = argv[i + 1]
        argv = argv[:i] + argv[i + 2:]
    files = []
    for a in argv:
        p = Path(a)
        files += sorted(p.glob("*.jsonl")) if p.is_dir() else [p]
    if not files:
        print("no logs")
        return 1

    S = {"matches": 0, "wins": Counter(), "points_lost": defaultdict(Counter), "aces": Counter(), "serves": Counter(),
         "ace_by_power": defaultdict(lambda: [0, 0]), "ace_by_depth": defaultdict(lambda: [0, 0]),
         "power_use": defaultdict(Counter), "power_fx": defaultdict(Counter), "kept_why": Counter(),
         "shield": Counter(), "power_shot": Counter(), "anomalies": [], "streaks": [], "rally_touches": [],
         "receive_fail_examples": []}
    for path in files:
        h, events, end = load(path)
        if not h:
            continue
        S["matches"] += 1
        if end and end.get("winner") in ("L", "R"):
            S["wins"][side_name(h, end["winner"])] += 1
        streak_side, streak_reason, streak = None, None, 0
        for r in rallies(events):
            serve = next((e for e in r if e["ev"] == "serve_hit"), None)
            server = (serve or next((e for e in r if e["ev"] == "serve"), {})).get("side")
            receiver = {"L": "R", "R": "L"}.get(server)
            point = next((e for e in r if e["ev"] == "point"), None)
            touches_recv = sum(1 for e in r if e["ev"] == "touch" and e.get("side") == receiver)
            for e in r:
                if e["ev"] == "note" and "ANOMALY" in e.get("text", ""):
                    S["anomalies"].append(f"{path.name} t={e['t']}: {e['text']}")
                if e["ev"] == "power_use":
                    S["power_use"][f"{side_name(h, e['side'])}:{e['power']}"][e.get("reason", "human")] += 1
                if e["ev"] == "power_fx":
                    S["power_fx"][e["power"]][e["what"]] += 1
                    if e["power"] == "power" and e["what"] == "kept":
                        S["kept_why"][e.get("detail", "?")] += 1
                if e["ev"] == "power_end" and e["why"] == "time":
                    S["power_fx"][e["power"]]["ran out unused"] += 1
            # the power shot: did the shooter win the rally?
            for e in r:
                if e["ev"] == "power_fx" and e["power"] == "power" and e["what"] == "fired" and point:
                    S["power_shot"]["fired"] += 1
                    if point["lost_by"] != e["side"]:
                        S["power_shot"]["rally won by the shooter"] += 1
            # the shield: what came after a save
            for e in r:
                if e["ev"] == "power_fx" and e["power"] == "shield" and e["what"] == "saved" and point:
                    S["shield"]["saves"] += 1
                    if point["lost_by"] == e["side"]:
                        S["shield"]["rally lost anyway"] += 1
                        S["shield"]["lost anyway: " + point["reason"]] += 1
            for e in r:
                if e["ev"] == "power_use" and e["power"] == "shield":
                    S["shield"]["used: " + e.get("reason", "human")] += 1
            if not point:
                continue
            S["rally_touches"].append(point["rally_touches"])
            lost = side_name(h, point["lost_by"])
            reason = point["reason"] + (" (own half)" if point.get("half") == {"L": "left", "R": "right"}[point["lost_by"]] else "")
            S["points_lost"][lost][reason] += 1
            if serve and server:
                S["serves"][side_name(h, server)] += 1
                ace = point["lost_by"] == receiver and touches_recv == 0 and point["reason"] == "ball down"
                pw = round(serve["power"] * 10) / 10
                S["ace_by_power"][f"{side_name(h, server)} power {pw:.1f}"][1] += 1
                land = point["ball"][0]
                depth = abs(land - 400)
                bucket = "deep (>300 from net)" if depth > 300 else "mid (150-300)" if depth > 150 else "short (<150)"
                S["ace_by_depth"][f"{side_name(h, server)} {bucket}"][1] += 1
                if ace:
                    S["aces"][side_name(h, server)] += 1
                    S["ace_by_power"][f"{side_name(h, server)} power {pw:.1f}"][0] += 1
                    S["ace_by_depth"][f"{side_name(h, server)} {bucket}"][0] += 1
                if point["lost_by"] == receiver and touches_recv <= 1 and len(S["receive_fail_examples"]) < 12:
                    walls = sum(1 for e in r if e["ev"] == "wall")
                    S["receive_fail_examples"].append(
                        f"{path.name} t={serve['t']}: {side_name(h, server)} serve power {serve['power']:.2f} {serve['type']}"
                        f"{' jump' if serve.get('jump') else ''} v={serve['vel']}, receiver touches {touches_recv},"
                        f" walls {walls}, down at x {point['ball'][0]:.0f}")
            # streaks of points lost the same way
            key = (point["lost_by"], point["reason"])
            if key == (streak_side, streak_reason):
                streak += 1
            else:
                if streak >= 4:
                    S["streaks"].append(f"{path.name}: {side_name(h, streak_side)} lost {streak} in a row: {streak_reason}")
                streak_side, streak_reason, streak = key[0], key[1], 1
        if streak >= 4:
            S["streaks"].append(f"{path.name}: {side_name(h, streak_side)} lost {streak} in a row: {streak_reason}")

    p = print
    p(f"\n=== {S['matches']} matches")
    p("wins: " + ", ".join(f"{k} {v}" for k, v in S["wins"].items()))
    if S["rally_touches"]:
        t = S["rally_touches"]
        p(f"rallies: {len(t)}, touches per rally avg {sum(t) / len(t):.1f}, max {max(t)}")
    p("\npoints lost, by reason:")
    for side, c in S["points_lost"].items():
        p(f"  {side}: " + ", ".join(f"{k} {v}" for k, v in c.most_common()))
    p("\nserve / receive (ace = receiver never touched the ball):")
    for side, n in S["serves"].items():
        p(f"  {side}: {S['aces'][side]} aces of {n} serves ({100 * S['aces'][side] / max(1, n):.0f} %)")
    for k, (a, n) in sorted(S["ace_by_power"].items()):
        p(f"    {k}: {a}/{n} aces")
    for k, (a, n) in sorted(S["ace_by_depth"].items()):
        p(f"    {k}: {a}/{n} aces")
    if S["receive_fail_examples"]:
        p("  receptions lost (<= 1 touch), examples:")
        for x in S["receive_fail_examples"]:
            p("    " + x)
    if S["power_use"]:
        p("\npowers used (side:power: reasons):")
        for k, c in sorted(S["power_use"].items()):
            p(f"  {k}: " + ", ".join(f"{r} {v}" for r, v in c.most_common()))
        p("power effects:")
        for k, c in sorted(S["power_fx"].items()):
            p(f"  {k}: " + ", ".join(f"{r} {v}" for r, v in c.most_common()))
        if S["kept_why"]:
            p("  power shot kept armed because: " + ", ".join(f"{r} {v}" for r, v in S["kept_why"].most_common()))
        if S["power_shot"]:
            p("  power shot: " + ", ".join(f"{r} {v}" for r, v in S["power_shot"].items()))
        if S["shield"]:
            p("  shield: " + ", ".join(f"{r} {v}" for r, v in S["shield"].most_common()))
    if S["streaks"]:
        p("\nstreaks (4+ points lost the same way):")
        for x in S["streaks"]:
            p("  " + x)
    p(f"\nanomalies: {len(S['anomalies'])}")
    for x in S["anomalies"][:30]:
        p("  " + x)
    if out_json:
        with open(out_json, "w", encoding="utf-8") as f:
            json.dump(S, f, indent=1, default=lambda o: dict(o) if isinstance(o, (Counter, defaultdict)) else str(o))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
