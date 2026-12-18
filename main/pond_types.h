// Koi pond state. Kept in its own header so tank.h can put it in the shared
// creature union before pond.h (the renderer) is included.
#pragma once

static const int POND_MAX_KOI = 3, POND_MAX_PELLET = 8, POND_MAX_RIPPLE = 14, POND_PADS = 10;

// z = how deep the fish sits (0 at the surface, 1 near the floor): drives size, haze, shadow offset
// burst = a short surge after snatching a pellet, which flares the tail and fins
// mouth = how far the jaws are open (0 shut .. 1 wide), eatT = how long it has been lipping a crumb,
// pauseT = the hover after a gulp, veer = a signed swerve away after losing a crumb to a rival
struct PondKoi { float x, y, h, v, tx, ty, tail, dashT, z, zt, turn; float hv; float burst;
                 float mouth, eatT, pauseT, veer; uint8_t kind; };
// owner = the koi nearest this pellet (255 = none): the others close in from the flank
struct PondPellet { bool on; float x, y, r; float vy; float w; uint8_t owner; };
// a = strength of the ring (feeding splashes are stronger than a tail beat)
struct PondRipple { bool on; float x, y, t; float a; };
// bloom: 0 closed bud .. 1 fully open; bloomT counts through the pad's own cycle
struct PondPad { float x, y, r; float bloom, bloomT, period; uint8_t flower; };

struct PondState {
  PondKoi koi[POND_MAX_KOI];
  PondPellet pel[POND_MAX_PELLET];
  PondRipple rip[POND_MAX_RIPPLE];
  PondPad pad[POND_PADS];
  uint8_t nKoi;
  float t;
  float windT;                 // next ambient wind ripple
};
