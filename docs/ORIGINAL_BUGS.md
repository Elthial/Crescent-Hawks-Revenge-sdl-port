# Original bugs and compatibility behavior

The supported DOS executable is the behavioral reference. A quirk demonstrated
by assembly or the original runtime is preserved by default, even when it is
undesirable by modern standards.

A change to original behavior is acceptable only when required for host safety,
interoperability or access to a modern platform boundary. Such a change must:

- be the smallest practical intervention;
- remain in `src/SDL` or `src/Support` whenever possible;
- identify the original procedure/address and observed behavior;
- carry a regression test or reproducible acceptance case; and
- be documented as an SDL/host compatibility decision rather than presented as
  original behavior.

Convenience, stylistic preference and speculative design improvement are not
sufficient reasons to fix an original game bug in the preservation branch.

## Host bounds and original aliases

- At 0800:2C30 the VGA copy wraps both offsets at 64 KiB. The indexed
  framebuffer includes offscreen bytes, with only 320 by 200 pixels visible.
  The decoded EGA backing also uses one byte per pixel. The modal dialog
  at 0D73:4611 reserves enough space for this representation.
- At 2007:1531 and 158C the initial FFFFh index writes to DS:B573. Preserve
  the high byte write through the final impact record. Ignore other invalid
  host row indices. At 2208:18A1 and 2224 skip invalid formation lookups.
  The DOS data has ten modes, three follower slots and four facing bands.
  The final six bytes formerly included in the table belong to SaveDirectory.
