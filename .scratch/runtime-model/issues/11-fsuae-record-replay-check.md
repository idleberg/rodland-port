Type: task
Status: open
Blocked by: 

## Question

Does FS-UAE 3.2.35's `record = <file>` option give identical runs? Boot Rodland with a record file and press F12+D once to enter the debugger. Then replay it twice, piping `f`/`S` commands through stdin, and diff the two RAM dumps. Record: whether the F12+D press replays from the record file by itself, whether the dumps match, and the exact command line that worked. This is HITL: a human presses the keys, and the agent writes the checklist and does the diffing.
