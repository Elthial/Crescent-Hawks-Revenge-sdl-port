# Tactical effect timing on modern hosts

REVENGE.EXE 1.00 advances projectiles and map-edge attacks on each pass through the display loop (2007:042A, 17DE and 1AE3). A hit calls ApplyWeaponDamage and consumes the same random stream as the next attack. The timer only gates movement and combat updates in 1A1F:0613. Different DOS CPU speeds can therefore produce different combat outcomes.

In DOSBox-X with the normal core, maximum cycles and the two-tick delay, a Jenner moving to (24,57) fired an SRM-4 on step 54. It hit before movement on step 55. The reference trace recorded 34 loop passes for that interval. SDL sometimes had only five, leaving the missile in flight through the next move.

## Host compatibility decision

Allow 16 intermediate effect steps per BIOS tick, based on the roughly 32 to 40 loop passes observed over two ticks. This is a host compatibility choice. DOS varies with CPU speed. An idle frame can show one such step. If the deadline arrives first, process the remaining active projectiles and edge attacks in order before moving units, checking for a battle-ending hit after each step. Skip drawing intermediate projectile positions during catch-up. Keep the original advancing-frame effect pass. Zero delay therefore continues to use one pass per combat step.

The countdown and random generator are unchanged. Additional menu repaints do not advance either damage queue. Editing the overview viewport pauses these updates. At battle end the original disarmed projectile queue still drains with the clock stopped. Queue compaction copies only live successors to avoid a read beyond the last record at capacity.

The pilot data at DS:1D4C contains 59 four-byte records. The initial table supplies identity, experience, gunnery and availability before the first assignment. Campaign saves can subsequently change availability and live unit data. Loading an existing save does not rewrite skills already stored on a unit.

## Reproduction

Use the first four lance cards and the fastest setting. At battle entry order the Jenner to (24,57), (32,50) or (35,40) and issue no further orders. The first two runs ended with result 3 after 79 steps. The third reached stage index 3 at phase 3 after 95, 173 and 42 steps. With no order at default or fastest speed the reference ended on step 76. Counts assume a move supplied at the first input frame. Manual input timing, other DOS cycle settings and campaigns beyond the opening three missions can differ.
