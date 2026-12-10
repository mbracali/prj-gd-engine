
## L-S5 / L-S3 status (stopped: ballooning)

- **L-S5, how a snapshot is played** (native `LightShow_PlaySnapshot`):
  - It needs the light show to be active. It reads `name`, `save` and
    `usesnapshotpositions` (the last two as `true` / other) and looks
    the snapshot up in `venuesnapshots`.
  - With `save`, it stores the name as `previous_snapshot`.
  - It then applies each listed light entry through
    `ApplySnapshotToLight`: `light_setparams` on `lightchecksum`, or on
    a `housingchecksum` `pm_setparams` (position morph, when the object
    has one) plus `lightvolume_setparams`.
- **L-S5, still `UNKNOWN`**:
  - the blend curve, which is inside the light / position-morph
    components' parameter morph and was not decoded;
  - what "positions" changes beyond choosing the position-morph path;
  - what a disabled blend does.
- **L-S5, the performance change**: there is no script call that sets
  `performance` other than the start (`medium`). The change is made in
  native code, which I did not find. `UNKNOWN`.
- **L-S3**: not decoded this round. `UNKNOWN`, still needs the lab.
