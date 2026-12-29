// --load-save CARD:SLOT for the hosts: boot into a memory-card save without menu input.
#pragma once

#include <cstdint>
#include <string>

class PS2Runtime;

namespace halogen::load_save {

// "DIR:N" with N in 0-3.
bool parse(const std::string &arg, std::string &card, int &slot);
void install(PS2Runtime &runtime, int slot);
// Once per host frame: logs the loading flags after the pick and "play mode" once they stay clear.
void poll(const uint8_t *rdram, PS2Runtime *rt);
// Fresh temp copy of the card (the game writes to it), file times kept; "" on failure.
std::string copyCard(const std::string &card);
// Delete a copyCard() folder (anything else is refused).
void removeCard(const std::string &copy);

} // namespace halogen::load_save
