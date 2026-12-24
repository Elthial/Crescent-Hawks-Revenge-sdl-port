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

On one continuous winning route, both SDL builds matched DOSBox-X across
26 victories and 9,630 combat steps. The final saves were byte-identical.
Manual play and alternate routes still need separate checks.

## Remaining validation

### DOSBox-X parity checklist

- [ ] **Opening timing.** Trace lance selection, scene presentation and
  tactical setup at the same emulator settings. Explain or fix the gap to
  first combat (144 SDL ticks versus 151 DOS ticks). Recheck the 22-tick
  battle transitions after any change.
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
