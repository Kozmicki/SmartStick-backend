#include "audio/VoiceButton.h"

#include <cassert>
#include <cstdint>
#include <iostream>

int main() {
  using smartstick::audio::VoiceButton;
  using smartstick::audio::validVoicePins;
  VoiceButton button;
  assert(!button.update(false, 0));
  assert(!button.update(false, 50));
  assert(!button.update(true, 60));
  assert(!button.update(false, 70));
  assert(!button.update(true, 80));
  assert(!button.update(true, 129));
  assert(button.update(true, 130));
  assert(!button.update(true, 1000));
  assert(!button.update(false, 1010));
  assert(!button.update(false, 1060));
  assert(!button.update(true, 1070));
  assert(button.update(true, 1120));

  VoiceButton heldAtStart;
  assert(!heldAtStart.update(true, 0));
  assert(!heldAtStart.update(true, 100));
  assert(!heldAtStart.update(false, 110));
  assert(!heldAtStart.update(false, 160));
  assert(!heldAtStart.update(true, 170));
  assert(heldAtStart.update(true, 220));

  VoiceButton wrapping;
  assert(!wrapping.update(false, UINT32_MAX - 100));
  assert(!wrapping.update(false, UINT32_MAX - 50));
  assert(!wrapping.update(true, UINT32_MAX - 20));
  assert(wrapping.update(true, 29));

  assert(validVoicePins(18, 19, 34, 23, -1, -1));
  assert(!validVoicePins(-1, 19, 34, 23, -1, -1));
  assert(!validVoicePins(18, 18, 34, 23, -1, -1));
  assert(!validVoicePins(18, 19, 34, 34, -1, -1));
  assert(!validVoicePins(18, 19, 34, 23, 23, -1));
  assert(!validVoicePins(18, 19, 34, 23, 34, -1));
  assert(!validVoicePins(18, 19, 34, 0, -1, -1));
  assert(!validVoicePins(18, 19, 6, 23, -1, -1));
  std::cout << "Testovi tipke i sigurnosti GPIO konfiguracije su prošli.\n";
}
