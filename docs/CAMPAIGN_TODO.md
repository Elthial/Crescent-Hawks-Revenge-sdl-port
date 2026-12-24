# Campaign discrepancy TODO

The reference is REVENGE.EXE 1.00 in DOSBox-X. See the
[comparison setup and load segments](CAMPAIGN_SMOKE_TEST.md#scripted-comparison-with-dosbox-x).
The results below use scripted orders and 32 idle passes per combat advance
except where normal timing is specified.

## Fixed and replayed

- [x] **Target selection changed with the DOS load address.** At 2D1B:096D
  experience 41h reads a relocated segment word at DS:3D78. Use the MZ
  fixups for raw data reads while keeping host pointers stable. On the
  same 55 orders both versions win S at DS 3A8Ch and lose K at step 867
  at DS 3A6Ah and 3B6Ah.
- [x] **Recovery left a weapon unavailable.** At 2D1B:00CA-00F1 the
  subtraction stores a byte before testing its sign. In E step 611,
  unit 3, weapon 15, 130 minus 2 becomes 80h and clears to zero.
  All 552 counters matched on every advance of both main routes.
  The alternate route now wins K at 949 and loses L at 245.
- [x] **Old unit cards survived into O.** At 2507:2E8F-2F07 mode 1
  clears +07 even on late rosters. Keep the surviving units and pilots.
  This removes the stale owner that could crash a replacement in Q.
  All 13 assignments matched at every checkpoint of the winning route.
- [x] **Empty pilot cards crashed before Q.** At 2507:5F91 the signed FFh
  pilot ID aliases the exit button at DS:1D48. Resolve the four fields
  with bounded lookups. All 11 vacant cards in Q, R and S matched the
  DOS primary buffer over the 66 by 90 pixel area of each card.
- [x] **Focus stayed on the exchanged unit.** At 2507:4079 read +08 from
  the assignment. Enter, Enter, Right, Enter, Escape in Q now reaches
  battle with the same roster and 8,619 matching checkpoints.

## Still open

- [ ] **Opening and between-battle timing.** With normal tactical waits
  at 100,000 cycles the opening took 148 DOS ticks and 144 SDL ticks.
  Setup before battles 2 and 3 took 13 and 14 DOS ticks versus 12 and
  11 in SDL. Combat took 190, 346 and 84 ticks on both systems.
  The last two exits each took 22 ticks. Check timing across hosts
  before changing any waits. DOS opening time varied from 145 ticks at
  200,000 cycles to 173 at 12,000.
- [ ] **30,000-cycle DOS probe.** Two normal-core runs timed out
  before the first checkpoint. Isolate startup and the probe itself
  before attributing the timeout to game behavior.
- [ ] **Real-time combat effects.** Check a continuous real-time campaign
  and measure idle passes between advances. The fixed-pass replay controls
  this input and cannot establish equivalence at every emulated CPU speed.

Manual controls, broader visual and audio checks, save reloads and other
branches remain in the [acceptance checklist](CAMPAIGN_SMOKE_TEST.md#remaining-validation).
These checks still need coverage.
