from plan_validator import validate
ok = validate({"actions": [{"op":"create_object","id":503,"x":0,"y":0,"scale":1,"rotation":0}]})
assert len(ok["accepted"]) == 1
assert not ok["rejected"]
unsafe = validate({"actions":[{"op":"create_object","id":1,"x":0,"y":0,"scale":1,"rotation":0}]})
assert len(unsafe["rejected"]) == 1
not_ready=validate({"actions":[{"op":"set_object_color","target":"selected","channel":1,"r":0,"g":0,"b":0}]})
assert len(not_ready["planned_only"]) == 1
print("Plan validator tests: OK")
