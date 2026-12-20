#pragma once
// Dual boot with Life Tiles: the knob starts in Life Tiles' app chooser
// (factory app); ARCANA runs from the OTA slots for one boot at a time.
// Without a Life Tiles factory app (ARCANA's own partition table) nothing changes.
namespace mtg::dualboot {
// When Life Tiles is installed: records the slot ARCANA runs from (so the
// chooser starts this version, also after an update) and makes the next boot
// start the chooser again. ARCANA itself runs on unchanged.
void bootOnce();
}
