#pragma once
// The rules of the pause and the question that every game has the same, in one place: what Escape does, what an answer to the question means, and what the
// display says while the game waits. Each game keeps its own state and does its own part (stopping the music, ending the game); it asks these what to do, so that
// the three do not drift apart. (Pinball Fantasies' engine is a port checked byte for byte against the original's, and it has the question itself: its TableGame gives it the keys that make it ask, and says the same.)
#include <string>
#include <string_view>

#include "core/Keys.h"
#include "core/PadMap.h"
#include "engine/game/PauseOptions.h"

namespace encore::pauseflow {

/// The players a key asks for: Enter one, F1 to F8 and 1 to 8 that many, any other key none.
inline int playersAsked(Key key) {
  if (key == Key::Enter) return 1;
  if (key >= Key::F1 && key <= Key::F8) return static_cast<int>(key) - static_cast<int>(Key::F1) + 1;
  if (key >= Key::Digit1 && key <= Key::Digit8) return static_cast<int>(key) - static_cast<int>(Key::Digit1) + 1;
  return 0;
}

/// What Escape does: in play it pauses the game and asks; paused with no question it asks; with the question a second Escape is no.
enum class Escape { PauseAndAsk, Ask, No };
inline Escape escape(bool paused, bool asking) { return !paused ? Escape::PauseAndAsk : asking ? Escape::No : Escape::Ask; }

/// What a key says to the question: Y or Enter yes, N or P no (the game goes on), and the rest nothing.
enum class Answer { None, Yes, No };
inline Answer answer(Key key) {
  if (key == Key::Y || key == Key::Enter) return Answer::Yes;
  if (key == Key::N || key == Key::P) return Answer::No;
  return Answer::None;
}

/// The question, as the buttons in use say it.
inline std::string question(PadStyle buttons) {
  if (buttons == PadStyle::Keys) return "REALLY QUIT? Y OR N";
  const PadNames& n = padNames(buttons);
  return "REALLY QUIT? " + std::string(n.south) + " OR " + std::string(n.east);
}

/// What the display says while paused, or of what was just changed, or nothing (the game's own): the question; what was said, for `saidFrames`; the pause's words
/// in turn (or only the state, when the menu says what the buttons do).
inline std::string line(bool paused, bool asking, std::string_view said, int saidFrames, bool menuShown, int pauseFrames, PadStyle buttons) {
  if (paused) {
    if (asking) return question(buttons);
    if (saidFrames > 0) return std::string(said);
    if (menuShown) return "GAME PAUSED";
    const int phase = pauseFrames % 360;
    return phase < 120 ? "GAME PAUSED" : phase < 240 ? unpauseText(buttons) : padOptionsText(buttons);
  }
  return saidFrames > 0 ? std::string(said) : std::string();
}

}  // namespace encore::pauseflow
