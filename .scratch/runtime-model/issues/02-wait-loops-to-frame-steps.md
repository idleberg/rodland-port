Type: grilling
Status: open
Blocked by: 01

## Question

How does the port turn the original's wait loops into per-frame steps on a fixed 50 Hz tick? Options include splitting each routine at its wait points into a state machine, an explicit step function per game state, or something else. The choice has to keep the RAM state comparable with the original at frame boundaries (ADR 0003, 0005), and it defines what "frame N" means in an input log.
