#pragma once
// PD.EXE's data the flow reads and writes (docs/dreams-flow.md), the jingles and effects by their numbers in its lists
// (which mean the same on every table), shared by the steps of the flow.
#include "core/Types.h"

namespace encore::dreams::flow {

constexpr u16 kState = 0x8f5f, kDrained = 0x8f94, kLevel = 0x7c4b, kKeys = 0x9b91;
constexpr u16 kSoundRequest = 0x8769, kJingleRequest = 0x876a;
constexpr u16 kLeftPicture = 0x9c04, kRightPicture = 0x9c0c, kPlungerX = 0x7cac, kPlungerY = 0x7cae;
constexpr u16 kBallX = 0x9c26, kBallY = 0x9c29, kSpriteX = 0x7c4c;
constexpr u16 kTiltState = 9;  ///< the state too many nudges leave (pd:11ea)
constexpr u16 kExtraBall = 0x8f6e, kBonusHeld = 0x8f6f, kMultiplier = 0x8f71;
constexpr u16 kLastPlayer = 0x64df, kBallsInGame = 0x64fd, kBallsLeft = 0x9be0, kBallIndex = 0x9be1;

constexpr u8 kPlayJingle = 0, kPlungerJingle = 1, kStartJingle = 2, kNewGameJingle = 3, kGameOverJingle = 5,
             kQuietJingle = 6, kLostJingle = 7, kWarnJingle = 9;
constexpr u8 kDemoTune = 0;
constexpr u8 kFlipperEffect = 3, kLostEffect = 4, kNewBallEffect = 5, kLaunchEffect = 7;

}  // namespace encore::dreams::flow
