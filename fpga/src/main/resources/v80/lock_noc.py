"""Transfer AMR's implemented static routes into its BD-scoped NoC solution."""
import argparse
import json
from pathlib import Path


def read(path):
    return json.loads(path.read_text())


def key(path):
    return path["From"], path["To"], path["Port"], path["Phase"]


def seed(implemented, bd):
    endpoints = {p[k] for p in bd["Paths"] for k in ("From", "To")}
    relative = {}
    for path in implemented["Paths"]:
        for end in (path["From"], path["To"]):
            if end not in relative:
                matches = [name for name in endpoints if "/" + name + "/" in "/" + end + "/"]
                if len(matches) != 1:
                    raise ValueError(f"ambiguous AMR NoC endpoint {end}: {matches}")
                relative[end] = matches[0]
    routes = {(relative[p["From"]], relative[p["To"]], p["Port"], p["Phase"]): p
              for p in implemented["Paths"]}
    if len(routes) != len(implemented["Paths"]) or set(routes) != {key(p) for p in bd["Paths"]}:
        raise ValueError("initial DCP and BD NoC paths differ")
    for path in bd["Paths"]:
        placed = routes[key(path)]
        if any(path[k] != placed[k] for k in ("ReadTC", "WriteTC", "ReadBW", "WriteBW")):
            raise ValueError(f"incompatible AMR traffic contract at {key(path)}")
        by_type = {net["CommType"]: net for net in placed["Nets"]}
        types = [net["CommType"] for net in path["Nets"]]
        if len(by_type) != len(types) or set(types) != set(by_type):
            raise ValueError(f"AMR transaction classes differ at {key(path)}")
        # The routed report and the BD can list reads and writes in
        # opposite orders. Vivado imports the BD's ordered net array.
        path.update(Nets=[by_type[t] for t in types], PathLocked=True, FromLocked=True, ToLocked=True)
    bd["Components"] = implemented["Components"]
    return bd


def check_static(initial, updated):
    def routes(solution):
        names = {item["Name"]: item["DesignName"] for item in solution["LogicalInstances"]}
        indexed = {}
        for path in solution["Paths"]:
            key = (names[path["From"]], names[path["To"]], path["Port"], path["Phase"])
            if key in indexed:
                raise ValueError(f"duplicate NoC route {key}")
            indexed[key] = (path["InitialBoot"], {net["CommType"]: net for net in path["Nets"]})
        return indexed

    old, new = routes(initial), routes(updated)
    for key, route in old.items():
        if new.get(key) != route:
            raise ValueError(f"implemented AMR route changed at {key}")
    if any(boot for key, (boot, _) in new.items() if key not in old):
        raise ValueError("application added a boot-time NoC route")
    def ids(solution):
        return {(c["Name"], c.get("PortIndex")): c["DestId"] for c in solution["Components"]
                if c.get("TrafficLInst")}
    old_ids, new_ids = ids(initial), ids(updated)
    used = set()
    for path in initial["Paths"]:
        for net in path["Nets"]:
            for end in (net["PhyInstanceStart"], net["PhyInstanceEnd"]):
                port = (end, None)
                if port not in old_ids:
                    port = (end, int(path["Port"].removeprefix("PORT")))
                used.add(port)
    for port in used:
        if port not in old_ids or new_ids.get(port) != old_ids[port]:
            raise ValueError(f"AMR destination ID changed at {port}")
    print(f"Verified {len(old)} AMR routes and {len(used)} active destination IDs")


if __name__ == "__main__":
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("routed", type=Path)
    args.add_argument("solution", type=Path)
    args.add_argument("output", nargs="?", type=Path, help="write a BD seed, or omit to check a solution")
    files = args.parse_args()
    if files.output:
        files.output.write_text(json.dumps(seed(read(files.routed), read(files.solution))))
    else:
        check_static(read(files.routed), read(files.solution))
