"""Offline validator for masuAI action plans. Does NOT execute actions in GD.

Any action not explicitly supported by the installed engine remains plan-only.
This file is a development reference for future native Geode action adapters.
"""
from __future__ import annotations
import json, math, sys

OPS = {
    "create_object": {"id", "x", "y", "scale", "rotation"},
    "set_object_color": {"target", "channel", "r", "g", "b"},
    "move_object": {"target", "dx", "dy"},
    "rotate_object": {"target", "degrees"},
    "scale_object": {"target", "scale"},
    "delete_object": {"target"},
    "create_trigger": {"id", "x", "y", "settings"},
    "set_group": {"target", "group_id"},
    "camera_effect": {"effect", "duration", "settings"},
    "shader_effect": {"effect", "duration", "settings"},
}
# Intentionally narrow. Listing an operation here does NOT mean Geode implements it.
IMPLEMENTED = {"create_object"}
SAFE_DECORATION_IDS = {503, 504, 505}

def validate(plan: dict, max_actions: int = 30) -> dict:
    if not isinstance(plan, dict) or not isinstance(plan.get("actions"), list):
        raise ValueError("actions must be a JSON array")
    accepted, planned_only, rejected = [], [], []
    for index, action in enumerate(plan["actions"][:max_actions]):
        if not isinstance(action, dict):
            rejected.append({"index": index, "reason": "not an object"}); continue
        op = action.get("op")
        if op not in OPS:
            rejected.append({"index": index, "reason": "unknown operation"}); continue
        missing = OPS[op] - action.keys()
        if missing:
            rejected.append({"index": index, "reason": f"missing: {sorted(missing)}"}); continue
        if op == "create_object":
            if type(action["id"]) is not int or action["id"] not in SAFE_DECORATION_IDS:
                rejected.append({"index": index, "reason": "object ID is not in verified safe palette"}); continue
            vals = [action[k] for k in ("x", "y", "scale", "rotation")]
            if any(type(v) not in (int, float) or not math.isfinite(v) for v in vals):
                rejected.append({"index": index, "reason": "invalid numeric value"}); continue
            if not (0.25 <= action["scale"] <= 1.25):
                rejected.append({"index": index, "reason": "scale out of range"}); continue
            accepted.append(action)
        else:
            planned_only.append({"index": index, "op": op, "reason": "native Geode adapter not implemented"})
    if len(plan["actions"]) > max_actions:
        rejected.append({"index": max_actions, "reason": "action count limit exceeded"})
    return {"accepted": accepted, "planned_only": planned_only, "rejected": rejected}

if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: python tools/plan_validator.py PLAN.json")
    print(json.dumps(validate(json.load(open(sys.argv[1],encoding="utf-8"))),ensure_ascii=False,indent=2))
