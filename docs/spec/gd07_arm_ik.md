# gd07 arm IK (card 14)

- Solver: one two-bone chain per limb, upper arm -> forearm -> palm, aimed at a hand target bone. Every member's arm chain uses the same numbers; there is no pole vector (evidence: research/card14/ikparams.txt line 39 on, disc anim-tree data).
- Elbow bend: the forearm turns only about one fixed hinge axis, (0, 0, -1), given in the forearm bone's own local frame. The knees use (0, 0, 1) in the knee bone's frame (same file).
- Elbow angle limits: cosine of the hinge angle clamped to [-0.97, 0.97], which keeps the elbow between 14.07 deg and 165.93 deg. Knees: [-0.99, 0.97], 14.07 deg to 171.89 deg (same file).
- Defaults when a field is missing: strength 1.0, max cosine -1.0, min cosine 1.0, stretch 0.0 (research/card14/asm.txt lines 60-140, constants 1.0, 0.0 and -1.0 read from the executable).
- Gains: the shoulder gain and the elbow gain both equal the chain strength (1.0). The end-bone gain fields hold 0.0 (asm.txt lines 200-260).
- Stretch: the arm chains of guitarist, bassist, singer and drummer have stretch 1.0. The leg chains have none, so 0.0. What stretch does in the solve: UNKNOWN (see below).
- Targets: guitar and bass arms aim at the guitar hand bones and can switch to the slave hand bones. The singer's and drummer's arms aim at the slave hand bones (ikparams.txt).
- Target switch: a new target with a blend time T seconds cross-fades from the old target at a rate of 1/T per second. With T = 0 it switches at once. The scripts use T = 0.3 s or 0. Clock: game seconds (anim-tree update).
- Strength is set per chain by script, either 1 or 0 (arms on or off). A chain is skipped only when both of its gain values are 0.
- Twist helpers (not part of the IK): the wrist twist bone takes 0.5 of the palm's twist. The mid bicep twist bone takes 0.5 and the top bicep twist bone 1.0 of the upper arm's twist. The thigh twist bones take 1.0. No forearm twist bone is listed (ikparams.txt).
- UNKNOWN: which way the elbow turns about the hinge, and what stretch does. Both are inside the vector-math solve, which Ghidra could not decompile (no pcode).
- UNKNOWN, what I tried: I found the setup by its data keys and dumped 700 instructions of the solve. Mapping it needs a VMX128 pass, which this card's 30 minutes did not allow.
