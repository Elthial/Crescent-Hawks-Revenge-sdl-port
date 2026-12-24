# Campaign acceptance record

This document separates the repeatable automated smoke path from broader manual
play testing. Neither is a claim that the complete campaign is verified.

## Automated smoke path

Established on 2026-09-29, the smoke path runs the SDL executable against a
private original-game installation. `REVENGE_SMOKE_INPUT` supplies delayed raw
keyboard values at the SDL input boundary; it does not bypass menus or call
game procedures directly.

| Check | Result |
| --- | --- |
| Title resources render before input | Pass |
| Main-menu keyboard navigation | Pass |
| New Game dispatches campaign stage 0 | Pass |
| Original save container can be loaded | Pass |
| Loaded campaign stage dispatches | Pass |
| Tactical resources, units and first frame initialize | Pass |
| Tactical interaction loop is entered | Pass |
| Confirmed title/options shutdown returns zero | Pass |

The original raw keys used by this harness include Enter `002B`, Escape
`006E`, Right `0066`, Down `0062` and Up `0060`. The harness is optional and is
inactive unless `REVENGE_SMOKE_INPUT` is set.

## Manual acceptance

Manual play testing has completed campaign missions 1 through 6. This covers
substantially more than the scripted tactical-entry smoke test, including
campaign transitions, lance assignment, tactical movement and targeting,
combat, mission completion, debriefing and continued save/campaign state.

The last behavior-changing acceptance baseline is commit `59f8cdab`. Later
commits through the documentation cleanup are preservation accounting,
repository organization and annotation readability work.

## Scripted comparison with DOSBox-X

See the [campaign discrepancy TODO](CAMPAIGN_TODO.md) for the assembly
references and remaining checks. On the 55-order route, DOSBox-X and the
instrumented Release SDL build matched at 9,735 checkpoints through 26 wins
and entry to stage 21. The 25,024-byte saves were identical. With 32 idle
passes per advance, all 9,630 combat steps matched, including the recovery
counters and active projectile fields. These runs bypassed presentation
waits and supplied choices and orders directly.

The DOS shell environment changes the segment word read as a targeting mask
at DS:3D78. To reproduce a specific layout, set `REVENGE_DOS_LOAD_SEGMENT`
to the hexadecimal **EXE load segment** before starting SDL. This changes
relocated image bytes read as data. Host pointer resolution stays at its
canonical addresses. An unset or invalid value uses 0822h.

| DOSBox-X shell environment size | Load segment | DS | 55 orders |
| --- | --- | --- | --- |
| 720 (reference default) | 0822 | 3A8C | Win S at step 430 |
| 176 | 0800 | 3A6A | Lose K at step 867 |
| 4272 | 0900 | 3B6A | Lose K at step 867 |

At 0800h both systems also won K at 949 and lost L at 245 on the
58-order route. Taking the other choice in B lost C at 3,890.

## Remaining validation

### DOSBox-X parity checklist

- [ ] **Opening timing.** At 100,000 cycles DOSBox-X took 148 ticks
  versus 144 in SDL. Both battle 2 and 3 exits took 22 ticks. Check
  continuous real-time play separately from the fixed-pass comparison.
- [ ] **Keyboard and mouse.** Play through menus, lance selection, movement,
  targeting and order cancellation with each input method. Compare selected
  units, issued orders and resulting game state against DOSBox-X.
- [ ] **Visuals.** Compare frames at matching points in the opening, tactical
  map, combat effects and debriefing. Check palettes, text, cursor placement
  and animation timing. Record the first differing frame for each issue.
- [ ] **Optional audio refinement.** Investigate effect 0Fh's fifth burst
  (+0.327 dB), 08h's waveform and filtering (0.940 spectral overlap), and
  03h's duration (10.17 ms difference). After changes, compare fresh 48 kHz
  PCM captures of all 16 effects against DOSBox-X without normalizing gain.

### Broader coverage

- [ ] Finish the manual campaign beyond mission 6 and exercise alternate branches.
- [ ] Exercise more save/load points across campaign stages.
- [ ] Retest uncommon adapters and configuration combinations where practical.

For each defect, record the campaign stage, save state, input mode and trace
output needed to reproduce it.

Original saves and assets used for acceptance remain private and are not part
of the repository.
